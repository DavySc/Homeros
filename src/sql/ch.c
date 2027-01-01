/* ClickHouse's HTTP interface (its docs, "HTTP interface"; the server's
   src/Server/HTTPHandler.cpp was the second reference, 26.10 the server
   tried).  Statements go one by one, as the server takes one a request. */
#include "ch.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/rand.h>
#include "match.h"
#include "run.h"
#include "uni.h"

enum { PH_HEAD, PH_SIZE, PH_DATA, PH_LAST };   /* the answer's part that comes next: its header, a chunk's size, its bytes, the last line */

/* The server holds an answer back until its end or BUFFER bytes, so what a
   statement took (X-ClickHouse-Summary, in the header) is whole for all
   but long answers */
#define BUFFER "1048576"

static int dead(Ch *c, const char *why)
{
	if (why) snprintf(c->l.net.err, sizeof c->l.net.err, "%s", why);
	c->state = CH_DEAD;
	return -1;
}

/* w in s[0, n), NULL none */
static char *find(const char *s, size_t n, const char *w)
{
	size_t k = strlen(w);
	for (const char *p = s, *z = s + n; (size_t)(z - p) >= k && (p = memchr(p, *w, (size_t)(z - p) - k + 1)); p++) if (!memcmp(p, w, k)) return (char *)p;
	return NULL;
}

/* bytes to and from l, the TLS handshake first; -1 gone */
static int io(ChLink *l, int readable)
{
	if (net_flush(&l->net)) return -1;
	if (!readable) return 0;
	if (net_read(&l->net, &l->in)) return -1;
	if (!l->req.n) return 0;
	int r = net_shake(&l->net, l->in.s, l->in.n, &l->net.snd);
	l->in.n = 0;
	if (r > 0) l->net.tls = 1, r = -net_send(&l->net, l->req.s, l->req.n), l->req.n = 0;
	return r < 0 || net_flush(&l->net) ? -1 : 0;
}

/* statement s[0, n) after pre on l, args its own part of the address;
   on a connection of its own when l has none */
static int post(Ch *c, ChLink *l, const char *args, const char *pre, const char *s, size_t n)
{
	Str *q = &l->req;
	int new = l->net.fd < 0, tls = !c->trust || c->port == 8443, six = !!strchr(c->host, ':');
	q->n = 0;
	if (new && (l->in.n = 0, net_open(&l->net, c->host, c->port, c->trust))) return -1;
	if (str_addf(q, "POST /?buffer_size=" BUFFER "&%s HTTP/1.1\r\nHost: %s%s%s\r\nX-ClickHouse-User: %s\r\n", args, six ? "[" : "", c->host, six ? "]" : "", c->user)
	    || (*c->pass && str_addf(q, "X-ClickHouse-Key: %s\r\n", c->pass))
	    || str_addf(q, "Content-Length: %zu\r\n\r\n%s", strlen(pre) + n, pre) || str_add(q, s, n)) return -1;
	if (new && tls) return net_shake(&l->net, NULL, 0, &l->net.snd) ? -1 : 0;   /* the first bytes; the request once it is done (io) */
	int r = net_send(&l->net, q->s, q->n);
	q->n = 0;
	return r || net_flush(&l->net) ? -1 : 0;
}

/* past the token of ClickHouse's Lexer.cpp at i: a string or a name in
   quotes (a doubled quote reads as two of them), a heredoc, a comment, else
   a byte */
static size_t token(const char *s, size_t n, size_t i)
{
	char q = s[i], d = i + 1 < n ? s[i + 1] : 0;
	size_t j = i + 1;
	if (q == '\'' || q == '"' || q == '`') {
		for (; j < n && s[j] != q; j++) j += s[j] == '\\';
		return j < n ? j + 1 : n;
	}
	if ((q == '-' && d == '-') || (q == '/' && d == '/') || (q == '#' && (d == ' ' || d == '!'))) {
		while (j < n && s[j] != '\n') j++;
		return j;
	}
	if (sql_part(q) && q != '$') {
		while (j < n && sql_part(s[j])) j++;
		return j;
	}
	if (q == '/' && d == '*') return sql_skip(s, n, i, 1);
	if (q != '$') return j;
	while (j < n && sql_part(s[j]) && s[j] != '$') j++;
	size_t k = j + 1 - i;   /* $tag$ */
	if (j >= n || s[j] != '$') return i + 1;
	for (size_t z = j + 1; z + k <= n; z++) if (!memcmp(s + z, s + i, k)) return z + k;
	return i + 1;
}

/* the next statement of c->sql: [c->from, *z), c->next after it; 0 when none is left */
static int split(Ch *c, size_t *z)
{
	const char *s = c->sql.s;
	size_t n = c->sql.n, i = c->next, j;
	for (; i < n; i = j)
		if (isspace((unsigned char)s[i]) || s[i] == ';') j = i + 1;
		else if (!strchr("-/#", s[i]) || (j = token(s, n, i)) == i + 1) break;
	c->from = i;
	while (i < n && s[i] != ';') i = token(s, n, i);
	return *z = c->next = i, c->from < n;
}

/* The next statement, or the run's end (CH_READY, no connection).  A plan
   comes as text; what is no SELECT has none (the server's word, 80), so it
   is passed over for an estimate and runs as it is under SPC L */
static int next(Ch *c)
{
	static const char *const reads[] = { "SELECT", "WITH", "FROM", NULL };
	size_t z = c->next;
	char args[192];
	const char *pre = "";
	int more = c->pipe, reading = 1;
	while (!c->pipe && c->state != CH_CANCEL && (more = split(c, &z)) && c->plan && !(reading = c->sql.s[c->from] == '(' || sql_any(c->sql.s, c->sql.n, c->from, reads)) && c->plan == 1) ;
	if (c->pipe) c->pipe = 0, pre = "EXPLAIN PIPELINE ";
	else if (!more) {
		net_close(&c->l.net), net_close(&c->kill.net);
		const char *none = c->state != CH_BUSY ? NULL : c->brief && c->rows == c->had ? "nothing here has that name\n" : c->plan == 1 && c->nq == c->was ? "no SELECT here to explain\n" : NULL;
		c->state = CH_READY, c->quiet = c->again = 0;
		return none ? str_addz(&c->out, none) : 0;
	} else if (c->plan == 1) c->pipe = 1, pre = "EXPLAIN indexes = 1 ";
	else if (c->plan && reading) pre = "EXPLAIN ANALYZE ";
	if (c->l.net.fd < 0) c->at = 0;
	c->phase = PH_HEAD, c->pre = (int)strlen(pre);
	/* after the first, a session the server has no more is an error (372), not a new empty one in the default database */
	c->nq++;
	snprintf(args, sizeof args, "session_id=%s&session_timeout=3600%s&query_id=%s-%u&default_format=%s", c->id, c->nq > 1 ? "&session_check=1" : "", c->id, c->nq, *pre ? "TSVRaw" : "TabSeparatedWithNames");
	return post(c, &c->l, args, pre, c->sql.s + c->from, z - c->from);
}

/* sql run: its statements split here */
static int run(Ch *c, const char *sql)
{
	c->sql.n = c->next = 0, c->pipe = 0;
	return str_addz(&c->sql, sql) || next(c) ? -1 : 0;
}

int ch_query(Ch *c, const char *sql)
{
	if (c->state != CH_READY) return -1;
	c->state = CH_BUSY, c->had = c->rows, c->was = c->nq;
	return run(c, sql);
}

/* KILL QUERY on a second connection: the server then ends the statement
   with an error (394).  One that finds nothing came before the statement
   was listed, so it is sent again until it finds it or the answer has
   ended (ChCancel.tla), each time after sql.c's pause: one that reaches
   another server than the statement never finds it; a user may always stop
   their own */
static int stop(Ch *c)
{
	char q[128];
	snprintf(q, sizeof q, "KILL QUERY WHERE query_id = '%s-%u' ASYNC FORMAT TSV", c->id, c->nq);
	c->kill.in.n = 0;
	return post(c, &c->kill, "", "", q, strlen(q));
}

int ch_cancel(Ch *c)
{
	if (c->state != CH_BUSY) return 0;
	c->state = CH_CANCEL, c->quiet = 1, c->pipe = 0;
	return stop(c);
}

int ch_pending(const Ch *c) { return c->l.net.snd.n > 0 || c->kill.net.snd.n > 0; }

/* s[0, n), the server's text, as net.h's: bytes that are not UTF-8 (a
   String holds any) as U+FFFD.  tsv: a row's, its \N NULL and the escapes
   net.h has not (\0 \b \f \') undone */
static int cells(Str *o, const char *s, size_t n, int tsv)
{
	const unsigned char *u = (const unsigned char *)s;
	int r = 0;
	for (size_t i = 0, j; i < n && !r; i = j) {
		for (j = i; j < n && u[j] < 128 && !(tsv && s[j] == '\\' && j + 1 < n); j++) ;
		r = str_add(o, s + i, j - i);
		if (r || j == n) return r;
		if (u[j] > 127) r = net_cp(o, uni_cp(u, n, j), 1), j += uni_len(u, n, j);
		else {
			char c = s[j + 1];
			const char *e = c ? strchr("0b\bf\f'", c) : NULL;
			r = c == 'N' ? str_add(o, NET_NULL, 5) : !e ? str_add(o, s + j, 2) : str_add(o, c == '0' ? "" : c == '\'' ? e : e + 1, 1);
			j += 2;
		}
	}
	return r;
}

/* the error m[0, n): its version cut, "failed at position 8" also as the run's character */
static int error(Ch *c, const char *m, size_t n)
{
	const char *v = find(m, n, " (version "), *at = find(m, v ? (size_t)(v - m) : n, "failed at position "), *e = m + n;
	if (v) n = (size_t)(v - m);
	while (n && isspace((unsigned char)m[n - 1])) n--;
	if (c->state == CH_LOGIN || (n > 10 && !memcmp(m, "Code: 372.", 10))) {   /* the session is gone, its database with it */
		char w[256];
		snprintf(w, sizeof w, "%.*s", n > 255 ? 255 : (int)n, m);
		return dead(c, w);
	}
	c->had = UINT64_MAX;   /* no rows for a reason: not "nothing here" */
	if (c->quiet) return 0;
	long i = at ? (at += 19, match_num(&at, e)) - 1 - c->pre : -1;
	Str t = {0};
	int r = cells(&t, m, n, 0) || str_add(&c->out, NET_ERR, 1) || net_esc(&c->out, t.n ? t.s : "", t.n) || (i >= 0 && net_at(&c->out, c->sql.s, c->from + (size_t)i, c->sql.n)) || str_add(&c->out, NET_ERR "\n", 2);
	str_free(&t);
	return r;
}

/* the whole lines of the answer's body so far; end: all of it is there */
static int lines(Ch *c, int end)
{
	Str *b = &c->body, *o = &c->out;
	char mark[64];
	size_t i = 0, k = (size_t)snprintf(mark, sizeof mark, "__exception__\r\n%s\r\n", c->tag);
	for (int r; i < b->n && !c->broke && c->status == 200 && c->state != CH_LOGIN && (end || !c->brief); ) {
		char *l = b->s + i, *e = memchr(l, '\n', b->n - i);
		size_t n = e ? (size_t)(e - l) : b->n - i, rest = b->n - i - n;
		if (!e && !end) break;
		/* the server breaks a row off with \r\n, then the error between two marks */
		if (n && l[n - 1] == '\r' && *c->tag) {
			if (rest <= k && !end) break;
			if (rest > k && !memcmp(e + 1, mark, k)) c->broke = 1, i += n + 1 + k;
			if (c->broke && !--n) break;
		}
		if (!c->quiet) {
			r = (c->grid && str_add(o, c->grid == 1 ? NET_HEAD : NET_ROW, 1)) || cells(o, l, n, c->grid) || str_add(o, "\n", 1);
			if (r) return -1;
			if (c->grid == 1) c->grid = 2;
			else c->set++, c->rows += !!c->grid;
		}
		if (!c->broke) i += n + !!e;
	}
	if (i) memmove(b->s, b->s + i, b->n - i), b->n -= i;
	return 0;
}

/* field w of the header h[0, n) into o, "" none */
static void field(const char *h, size_t n, const char *w, char *o, size_t on)
{
	size_t k = strlen(w);
	*o = 0;
	for (const char *p = h, *z = h + n, *e; p < z && (e = memchr(p, '\r', (size_t)(z - p))); p = e + 2)
		if ((size_t)(e - p) > k && p[k] == ':' && !strncasecmp(p, w, k)) snprintf(o, on, "%.*s", (int)(e - p - (long)k - 1 - (p[k + 1] == ' ')), p + k + 1 + (p[k + 1] == ' '));
}

/* the number after w in X-ClickHouse-Summary's s */
static double took(const char *s, const char *w)
{
	const char *p = strstr(s, w);
	return p ? (p += strlen(w), (double)match_num(&p, p + strlen(p))) : 0;
}

/* the header h[0, n) of an answer; -1 not the HTTP interface's */
static int head(Ch *c, const char *h, size_t n)
{
	char f[512], s[1024];
	const char *p = h + 9;
	c->status = n > 12 && !memcmp(h, "HTTP/1.", 7) ? (int)match_num(&p, h + 12) : 0;
	field(h, n, "Transfer-Encoding", f, sizeof f), c->chunked = !strcasecmp(f, "chunked");
	field(h, n, "Content-Length", f, sizeof f), p = f;
	c->left = 0;
	if (!c->status || (!c->chunked && !*f)) return dead(c, "this port does not speak ClickHouse's HTTP interface (8123, with TLS 8443)");
	if (!c->chunked) c->left = (size_t)match_num(&p, f + strlen(f));
	c->phase = c->chunked ? PH_SIZE : PH_DATA;
	field(h, n, "X-ClickHouse-Exception-Tag", c->tag, sizeof c->tag);
	field(h, n, "X-ClickHouse-Format", f, sizeof f), c->grid = !strcmp(f, "TabSeparatedWithNames");
	field(h, n, "X-ClickHouse-Summary", s, sizeof s);
	c->ms = took(s, "elapsed_ns\":\"") / 1e6, c->read = took(s, "read_rows\":\""), c->bytes = took(s, "read_bytes\":\""), c->wrote = took(s, "written_rows\":\"");
	field(h, n, "Connection", f, sizeof f), c->last = !strcasecmp(f, "close");
	c->set = c->body.n = 0, c->broke = 0;
	c->whole = took(s, "result_rows\":\"");
	return 0;
}

/* the statement's answer has ended: its error, what it took; the next */
static int end(Ch *c)
{
	Str *b = &c->body, *o = &c->out;
	int big = c->bytes >= 1e5;
	size_t was = o->n;
	if (lines(c, 1)) return -1;
	if (c->broke) {   /* "message\n<its length> <tag>\r\n__exception__\r\n" */
		char *t = find(b->s, b->n, c->tag);
		size_t n = t ? (size_t)(t - b->s) : b->n;
		while (t && n && b->s[n - 1] != '\n') n--;
		if (error(c, b->s, n)) return -1;
	} else if (c->status != 200 && (c->pipe = 0, error(c, b->n ? b->s : "", b->n))) return -1;
	else if (c->state == CH_LOGIN && b->n) snprintf(c->ver, sizeof c->ver, "%.*s", (int)strcspn(b->s, "\n"), b->s);
	if (c->brief && !c->set && c->status == 200) o->n = was;
	if (c->state >= CH_READY && !c->quiet && !(c->brief && !c->set)) {
		if (str_add(o, NET_END, 2)) return -1;
		if (c->brief ? 0 : c->plan && c->pre ? str_add(o, "\n", 1)
		    : str_addz(o, "(") || (c->wrote > 0 && str_addf(o, "%.0f rows written, ", c->wrote))
		      || (((double)c->set == c->whole || (!c->grid && c->whole > 0)) && (str_addf(o, "%.1f ms, ", c->ms) || (c->read > 0 && str_addf(o, "%.0f rows and %.*f %s read, ", c->read, big ? 1 : 0, big ? c->bytes / 1e6 : c->bytes, big ? "MB" : "bytes"))))
		      || str_addf(o, "query %s-%u)\n", c->id, c->nq)) return -1;
	}
	if (c->last) net_close(&c->l.net);
	return next(c);
}

int ch_parse(Ch *c)
{
	Str *in = &c->l.in;
	int r = 0;
	while (!r && c->state != CH_READY && c->at < in->n) {
		char *p = in->s + c->at, *e;
		size_t n = in->n - c->at, k;
		if (c->phase == PH_HEAD) {
			if (!(e = find(p, n, "\r\n\r\n"))) { r = n > 65536 ? dead(c, "a header without an end") : 0; break; }
			k = (size_t)(e - p), r = head(c, p, k + 2), c->at += k + 4;
			if (!r && !c->chunked && !c->left) r = end(c);
		} else if (c->phase == PH_DATA) {
			k = n < c->left ? n : c->left, c->left -= k, c->at += k;
			r = str_add(&c->body, p, k) || lines(c, 0);
			if (!r && !c->left) c->phase = PH_SIZE, r = c->chunked ? 0 : end(c);
		} else {   /* a chunk's size; the line break after a chunk or the last one's size 0 */
			if (!(e = memchr(p, '\n', n < 64 ? n : 64)) && n < 64) break;
			if (e && e - p < 2) { c->at += (size_t)(e - p) + 1, r = c->phase == PH_LAST ? end(c) : 0; continue; }
			if (!e || !isxdigit((unsigned char)*p)) { r = dead(c, "a chunk without its size"); break; }
			c->at += (size_t)(e - p) + 1, c->left = strtoul(p, NULL, 16), c->phase = c->left ? PH_DATA : PH_LAST;
		}
	}
	if (c->at) memmove(in->s, in->s + c->at, in->n - c->at), in->n -= c->at, c->at = 0;
	return r ? dead(c, NULL) : 0;
}

int ch_io(Ch *c, int readable)
{
	ChLink *k = &c->kill;
	if (!readable && c->again && (c->again = 0, stop(c))) net_close(&k->net);
	if (k->net.fd >= 0) {
		int gone = io(k, readable);
		char *b = gone || !k->in.n ? NULL : find(k->in.s, k->in.n, "\r\n\r\n");
		if (b && k->in.n > 4 && !memcmp(k->in.s + k->in.n - 5, "0\r\n\r\n", 5)) {
			gone = b + 9 < k->in.s + k->in.n || !find(k->in.s, k->in.n, " 200 ");   /* it found the statement, or may not */
			if (!gone) k->in.n = 0, c->again = 1;
		}
		if (gone) net_close(&k->net);
	}
	if (c->state == CH_READY) return 0;
	if (io(&c->l, readable)) return c->broke ? c->last = 1, end(c) : dead(c, NULL);   /* the server closes after an error amid the rows */
	return ch_parse(c);
}

void ch_close(Ch *c)
{
	net_close(&c->l.net), net_close(&c->kill.net);
	Str *s[] = { &c->l.in, &c->l.req, &c->kill.in, &c->kill.req, &c->out, &c->sql, &c->body };
	for (int i = 0; i < 7; i++) str_free(s[i]);
	*c = (Ch){ .l.net.fd = -1, .kill.net.fd = -1 };
}

int ch_open(Ch *c, const char *host, int port, const char *user, const char *pass, const char *db, int trust)
{
	unsigned char r[8];
	Str q = {0};
	*c = (Ch){ .state = CH_LOGIN, .l.net.fd = -1, .kill.net.fd = -1, .port = port, .trust = trust };
	if (!user) user = "default";
	if (strlen(pass) >= sizeof c->pass || strlen(host) >= sizeof c->host || strlen(user) >= sizeof c->user ) return dead(c, "a word of its line is too long");
	strcpy(c->pass, pass), strcpy(c->host, host), strcpy(c->user, user);
	if (RAND_bytes(r, sizeof r) != 1) return dead(c, "no random bytes");
	snprintf(c->id, sizeof c->id, "homeros-%016llx", net_be(r, 8));
	/* the login: the version, then the session's database */
	int bad = str_addz(&q, "SELECT version() FORMAT TSV") || (*db && str_addz(&q, ";USE `"));
	for (const char *p = db; *p && !bad; p++) bad = (strchr("`\\", *p) && str_add(&q, "\\", 1)) || str_add(&q, p, 1);
	bad = bad || (*db && str_addz(&q, "`")) || run(c, q.s);
	str_free(&q);
	return bad ? -1 : 0;
}
