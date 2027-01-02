/* SQL buffers (sql.h): SSMS's query window over the editor's buffers.  One
   connection per query buffer, opened at its first F5 and kept (so temp
   tables and an open transaction last, as in SSMS); its batches run one
   after another, everything the server says appended to the results
   buffer as it arrives, as make.c's buffer grows. */
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include "names.h"
#include "sql.h"
#include "core.h"
#include "file.h"
#include "loop.h"
#include "lsp.h"
#include "match.h"
#include "tools.h"
#include "uni.h"
#include "db.h"
#include "run.h"
#include "plan.h"
#include "flow.h"
#include "same.h"
#include "sqlfmt.h"
#include "tsql.h"

/* A connection as the connections file names it; name/db holds a
   database's name of 128 characters (SQL Server's sysname) at 4 bytes */
enum { NAME = 256 + 4 * 128 + 1 };
typedef struct { char name[NAME], host[256], inst[64], user[256], pass[256], db[NAME]; int pg, db2, ora, ch, port, trust, alone, bare, color; } Spec;   /* alone: the server, database - (Db2 for i's is the user's schema); bare: a host no line names; db2: Db2 for i (db its default schema); ora: Oracle (db the service); ch: ClickHouse; color: COLOR's */

/* the dialect of connection c, 0 SQL Server's */
static int kind(const Spec *c) { return c->pg ? 'p' : c->db2 ? 'd' : c->ora ? 'o' : c->ch ? 'c' : 0; }

enum { REST = -2 };   /* logged in, no connection open: ClickHouse's between runs */

typedef struct Sess {
	int nr, res;            /* the query buffer, its results buffer (0 none yet) */
	Spec spec;              /* the connection, spec.name[0] 0 until one is found */
	Db db;
	int fd, kill;           /* what the loop watches: db_net's and a cancel's own connection, -1 none, REST */
	SqlBatches q;           /* the run: its batches (offsets in the buffer at F5), the one running, its runs left */
	size_t i;
	long left;
	long ended;             /* the run's statements ended */
	int cancel;             /* Alt+Break sent a cancel the server has not answered yet */
	Str text, sql;          /* the run's text as it was at F5, from offset base; the running batch's */
	size_t base;
	long long t0;
	Str vars, decl;         /* :Declare's "@name\0type = value\0" pairs; the run's DECLAREs (SqlBatch's pre) */
	/* the results' layout (put): a line the read cut, the rows held until
	   the widths are known, the messages that came inside the open set,
	   the bytes for the buffer and where they go, the cut values whole; the
	   grids and the spans the faces come from */
	Str part, held, msgs, o, whole;
	size_t at, line, lo, nheld, ng, nsp, csp, ncut;   /* at, line: o's first byte and line in the buffer; lo: o's bytes counted in line */
	long long t1;           /* the open set's start */
	int in;                 /* a result set is open: 1 its rows held, 2 laid out, 3 a plan's */
	int plan, on, act;      /* the run's plans (1 estimated, 2 actual, COUNTS, PREVIEW: none), its SET sent (Postgres: 2 a savepoint); SPC L on */
	int quiet;              /* a plan's set ended: its row count or tag is not the query's (SSMS, pgAdmin show none) */
	int said, err;          /* a message block is open (its rule out); an error's text is */
	int looked;             /* the folder's connection looked up (conn) */
	/* :Compare's: its place in the comparison (from 1; 0 a query's own);
	   the clients' text of its run, laid out again once every run is in
	   with the widths fix (one Grid per set) the runs share */
	int cmp, nfix;
	int k;                  /* the results are K's or a preview's: their errors' places are in its own text */
	int names;              /* a run may have changed names since completion read them (reread) */
	void (*keep)(struct Sess *s);   /* the run's answer goes into raw, not the results, and to this at its end (gd's opendef) */
	char defn[NAME];        /* gd's name */
	int into;               /* gd's answer replaces its own buffer's text (the explorer's gd); 2: in a window opened for it */
	Str step, note;         /* the row counts asked for (FlowSteps), shown (FlowNotes) while the text is tick's */
	unsigned long tick;
	char why[256];          /* and the row they follow, "" all of them */
	Same *same;             /* two queries compared (SPC m s), old the first of them; vs: at KEYS, MADE or OWN; the */
	Str old;                /* databases both ran on, those where they gave rows */
	int vs, ran, some, made, gave;   /* made, gave: the same of the made-up ones */
	Str raw, dif;           /* dif: align's marks, a row's then each cell's, read from di */
	size_t di;
	struct Grid *fix;
	int bad;                /* the run's worst: 1 an error, 2 cancelled */
	char status[2 * NAME + 100];   /* the results' status line (Buf.status), SSMS's bar under the query */
	struct Grid { size_t line, rows, fill; int rn, n, *w; } *g;   /* fill: align's lines for keys the run lacks */
	struct Span { size_t a; unsigned n; unsigned char f; } *sp;
	struct Cut { size_t at, p, n; } *cut;   /* a cut cell's first byte in the results, its whole value in whole */
	struct Mark { size_t at, a; } *mk;   /* each batch sent: its first byte in the results, in the query at F5 (DECLAREs go on its first line) */
	size_t nmk;
} Sess;

enum { KEYS, MADE, OWN };   /* Sess.vs */
enum { COUNTS = 3, PREVIEW = 6, SAME = 9 };   /* Sess.plans of their own text: plan % COUNTS is a query plan, or 0 */

static Editor *E;
/* the session whose F5 waits for the Enter that answers its :Declare
   prompt; any key that reaches sql_key is typed outside that prompt and
   forgets it (Esc, Ctrl-C, BS on the empty line), so a :Declare typed
   later never runs other text */
static void *W;
static Sess **S;
static size_t nS;

/* nr's session or the one whose results nr is; a query's own comes before its
   :Compare runs' (sql_compare makes it first), which share its nr */
static Sess *sess(int nr, int make)
{
	for (size_t i = 0; i < nS; i++) if (S[i]->nr == nr || S[i]->res == nr) return S[i];
	Sess **s = make ? realloc(S, (nS + 1) * sizeof *S) : NULL;
	if (!s || !(s[nS] = calloc(1, sizeof **s))) { S = s ? s : S; return NULL; }
	S = s;
	*S[nS] = (Sess){ .nr = nr, .fd = -1, .kill = -1 };
	return S[nS++];
}

static int is_sql(const Buf *b)
{
	size_t n = b->path ? strlen(b->path) : 0;
	return n > 4 && !strcmp(b->path + n - 4, ".sql");
}

/* The results as SSMS's grid: the clients' text (net.h's marks) laid out
   in columns as wide as the names and the first HOLD rows (capped at CAP
   cells, a longer value cut with a ..., which Enter shows whole), so a
   long result shows its rows as they come; a set is laid out early when
   its rows trickle (WAIT).  SSMS's grid also sizes its columns from the
   first rows (hypothesis, not measured).  Messages show as they come, under
   a rule; one that comes inside a set waits for the set's end. */
enum { CAP = 40, HOLD = 500, WAIT = 200 /* ms */ };
#define NONAME "(No column name)"   /* SSMS's name for a column without one */
#define SHOWPLAN "Microsoft SQL Server 2005 XML Showplan"   /* a plan's set: its one column */

/* The bytes of p[0, n) that fit in w cells (whole graphemes), their cells
   in *c; a control byte takes 2 (^X, as the core draws it) */
static size_t fit(const char *p, size_t n, size_t w, size_t *c)
{
	const unsigned char *u = (const unsigned char *)p;
	size_t i = 0, k = 0;
	for (size_t x; i < n && k + (x = u[i] < 32 || u[i] == 127 ? 2 : (size_t)uni_width(u, n, i)) <= w; k += x) i += uni_glen(u, n, i);
	*c = k;
	return i;
}

static int add(Sess *s, const char *p, size_t n) { return str_add(&s->o, p, n); }
static int pad(Sess *s, size_t n)
{
	static const char b[] = "                                         ";   /* a cell's most: CAP + 1 */
	_Static_assert(sizeof b - 1 == CAP + 1, "pad's blanks");
	return add(s, b, n);
}
static int gap(Sess *s) { return (s->at || s->o.n) && add(s, "\n", 1); }   /* a blank line, unless first */
static int span(Sess *s, size_t a, size_t n, int f)   /* face f on the bytes [a, a + n) of o */
{
	if (s->nsp == s->csp) {
		struct Span *q = realloc(s->sp, (s->csp = s->csp ? 2 * s->csp : 64) * sizeof *q);
		if (!q) return s->csp = s->nsp, -1;
		s->sp = q;
	}
	s->sp[s->nsp++] = (struct Span){ s->at + a, (unsigned)n, (unsigned char)f };
	return 0;
}

/* a cell of w cells and its space (last: 1 the names' last cell, no
   space; 2 a row's, nothing after it): a NULL in its face; a value wider
   than w but within CAP whole, pushing the row's later cells right (an id
   that gains a digit after the first rows stays readable); a longer one cut
   at w with the ... in another face, kept whole for Enter */
static int cell(Sess *s, const char *p, size_t n, int w, int last, int diff)
{
	int null = n && (unsigned char)*p == 0xFD;
	p += null, n -= (size_t)null;
	size_t c, k = fit(p, n, CAP, &c);
	int cut = k < n;
	if (cut) {
		struct Cut *q = s->ncut % 64 ? s->cut : realloc(s->cut, (s->ncut + 64) * sizeof *q);
		if (!q) return -1;
		s->cut = q, s->cut[s->ncut++] = (struct Cut){ s->at + s->o.n, s->whole.n, n };
		if (str_add(&s->whole, p, n)) return -1;
		k = fit(p, n, (size_t)w - 1, &c), c++;
	}
	int f = diff ? diff : null ? FACE_DIAG_WARN : 0;
	return (f && span(s, s->o.n, k, f)) || add(s, p, k)
		|| (cut && (span(s, s->o.n, 3, FACE_NUMBER) || add(s, "\xe2\x80\xa6", 3)))
		|| (last < 2 && pad(s, (c < (size_t)w ? (size_t)w - c : 0) + !last));
}

/* a line of cells (the names or a row, without its mark): the row number
   (none for the names), then each cell after a |; the names fill their
   last cell, so their bar is as wide as the rule.  A comparison's (align):
   a key the run lacks an empty line, as Neovim's diff filler; a row with a
   key some run lacks its number marked, as DiffAdd; a cell that differs
   marked, as DiffText */
static int line(Sess *s, struct Grid *g, const char *p, size_t n, size_t nr)
{
	char t[32];
	int fill = nr && (unsigned char)p[-1] == 0xFA;   /* the row's mark, before p */
	const unsigned char *d = nr && !fill && s->di < s->dif.n ? (const unsigned char *)s->dif.s + s->di : NULL;
	size_t a = s->o.n;
	g->fill += (size_t)fill, s->di += d ? 1 + (size_t)g->n : 0;
	int r = add(s, t, (size_t)(nr && !fill ? snprintf(t, sizeof t, "%*zu ", g->rn, nr - g->fill) : snprintf(t, sizeof t, "%*s ", g->rn, "")))
		|| (d && *d && span(s, a, (size_t)g->rn, FACE_DIFF_PLUS));
	for (int i = 0; i < g->n && !r; i++) {
		const char *e = memchr(p, '\t', n);
		size_t k = e ? (size_t)(e - p) : n;
		int last = i < g->n - 1 ? 0 : nr ? 2 : 1;
		r = add(s, "\xe2\x94\x82 ", 4) || cell(s, nr || k ? p : NONAME, nr || k ? k : sizeof NONAME - 1, g->w[i], last, d && d[1 + i] ? FACE_DIFF_DELTA : 0);
		p += k + !!e, n -= k + !!e;
	}
	return r || (fill && span(s, a, s->o.n - a, FACE_DIFF_MINUS)) || add(s, "\n", 1);
}

/* the cells line q (its mark first, to z) needs in g: the names' (head) or a row's */
static void widen(struct Grid *g, const char *q, const char *z, int head)
{
	for (int i = 0; i < g->n && q < z; i++) {
		const char *t = memchr(q + 1, '\t', (size_t)(z - q - 1));
		size_t c, k = (size_t)((t ? t : z) - q - 1), nul = k && (unsigned char)q[1] == 0xFD;
		fit(q + 1 + nul, k - nul, CAP, &c);
		if (head && !k) c = sizeof NONAME - 1;
		if ((int)c > g->w[i]) g->w[i] = (int)c;
		q = t ? t : z;
	}
}

static int digits(size_t n) { int d = 1; for (; n >= 10; n /= 10) d++; return d; }

/* The held set laid out (open: more rows may come): the widths, the names
   on their rule, the rows */
static int lay(Sess *s, int open)
{
	struct Grid *g = &s->g[s->ng - 1];
	char *p = s->held.s, *e = p + s->held.n, *z;
	for (char *q = p; q < e; q = z + 1) z = memchr(q, '\n', (size_t)(e - q)), widen(g, q, z, q == p);   /* each line: its mark, then cells */
	g->rn = digits(open ? 1000000 : s->nheld);   /* the row numbers' width: a set still coming may pass its first rows' */
	int k = (int)s->ng - 1;   /* a comparison's widths */
	for (int i = 0; k < s->nfix && i < g->n && i < s->fix[k].n; i++) if (s->fix[k].w[i] > g->w[i]) g->w[i] = s->fix[k].w[i];
	int r = gap(s);
	for (char *q = s->o.s + s->lo; q < s->o.s + s->o.n; q++) s->line += *q == '\n';   /* the lines before it */
	s->lo = s->o.n, g->line = s->line, s->said = 0;
	z = memchr(p, '\n', (size_t)(e - p));
	r = r || line(s, g, p + 1, (size_t)(z - p - 1), 0);
	for (int k = 0; k <= g->rn && !r; k++) r = add(s, "\xe2\x94\x80", 3);   /* the rule, a + under each | */
	for (int i = 0; i < g->n && !r; i++) {
		r = add(s, "\xe2\x94\xbc", 3);
		for (int k = 0; k < g->w[i] + 2 - (i == g->n - 1) && !r; k++) r = add(s, "\xe2\x94\x80", 3);
	}
	r = r || add(s, "\n", 1);
	for (char *q = z + 1; q < e && !r; q = z + 1) z = memchr(q, '\n', (size_t)(e - q)), r = line(s, g, q + 1, (size_t)(z - q - 1), ++g->rows);
	s->held.n = 0, s->in = 2;
	return r;
}

/* a message line: under the Messages rule when one starts after a grid,
   an error (between NET_ERRs, which may span lines) in its face, no mark
   shown (a message holds no other: the clients' text is UTF-8) */
static int say(Sess *s, const char *p, size_t n)
{
	static const char h[] = "\xe2\x94\x80\xe2\x94\x80 Messages \xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\n";
	int r = !s->said && (gap(s) || span(s, s->o.n, sizeof h - 2, FACE_FUNCTION) || add(s, h, sizeof h - 1));
	size_t a = s->o.n;
	s->said = 1;
	for (size_t i = 0, j; i < n && !r; i = j + 1) {
		for (j = i; j < n && (unsigned char)p[j] != 0xFC; j++) ;
		r = add(s, p + i, j - i);
		if (!r && j < n) {
			if (s->err) r = span(s, a, s->o.n - a, FACE_DIAG_ERROR);
			s->err = !s->err, s->bad |= 1, a = s->o.n;
		}
	}
	return r || (s->err && span(s, a, s->o.n - a, FACE_DIAG_ERROR)) || add(s, "\n", 1);
}

/* the open set's end: laid out if still held, its row count under it, the
   messages that came inside it */
static int endset(Sess *s)
{
	if (!s->in || (s->in == 1 && lay(s, 0))) return s->in ? -1 : 0;
	char t[32];
	size_t rows = s->in < 3 ? s->g[s->ng - 1].rows - s->g[s->ng - 1].fill : 0, n = s->in < 3 ? (size_t)snprintf(t, sizeof t, "(%zu row%s)\n", rows, rows == 1 ? "" : "s") : 0;
	int r = n && (span(s, s->o.n, n - 1, FACE_ORG_TABLE) || add(s, t, n));
	s->quiet = s->in == 3, s->in = 0;
	for (char *q = s->msgs.s, *e = q + s->msgs.n, *z; q < e && !r; q = z + 1) z = memchr(q, '\n', (size_t)(e - q)), r = say(s, q, (size_t)(z - q));
	s->msgs.n = 0;
	return r;
}

static void put(Sess *s, const char *p, size_t n);
static void tick(void *s) { put(s, "", 0); }   /* a trickling set's rows shown */

/* one line of the clients' text (str_lines): a set's names start a grid,
   its rows go to it, its end (NET_END) ends it; anything else is a message,
   held while a set is open */
static void take(void *ctx, char *p, size_t n)
{
	Sess *s = ctx;
	unsigned char m = n ? (unsigned char)*p : 0;
	int r = 0;
	if (s->quiet && (s->quiet = 0, (n == 16 && !memcmp(p, "(1 row affected)", 16)) || (n == 9 && !memcmp(p, "(EXPLAIN)", 9)))) return;
	if (m == 0xFF && s->in == 3 && s->spec.pg) {
		SqlBatch b = s->q.b[s->i];
		r = plan_pg(p + 1, net_unesc(p + 1, n - 1), (int)s->i + 1, s->text.s + (b.a - s->base), b.z - b.a, &s->o);
	} else if (m == 0xFF && s->in == 3) r = plan_ms(p + 1, net_unesc(p + 1, n - 1), &s->o);
	else if ((m == 0xFF || m == 0xFA) && s->in) {
		if (s->in == 2) r = line(s, &s->g[s->ng - 1], p + 1, n - 1, ++s->g[s->ng - 1].rows);
		else r = str_add(&s->held, p, n) || str_add(&s->held, "\n", 1) || (++s->nheld == HOLD && lay(s, 1));
	} else if (m == 0xFE && ((n - 1 == sizeof SHOWPLAN - 1 && !memcmp(p + 1, SHOWPLAN, n - 1)) || (s->plan && s->spec.pg && n == 11 && !memcmp(p + 1, "QUERY PLAN", 10))))
		r = endset(s) || gap(s), s->in = 3;
	else if (m == 0xFE) {
		int k = 1, *w;
		for (size_t i = 1; i < n; i++) k += p[i] == '\t';
		struct Grid *g = (r = endset(s)) ? NULL : realloc(s->g, (s->ng + 1) * sizeof *g);
		if (g) s->g = g;
		if (!g || !(w = calloc((size_t)k, sizeof *w))) r = 1;
		else g[s->ng++] = (struct Grid){ .n = k, .w = w }, s->in = 1, s->nheld = 0, s->t1 = loop_now(), loop_timer(tick, s, WAIT), r = str_add(&s->held, p, n) || str_add(&s->held, "\n", 1);
	} else if (m == 0xFB) s->ended += !s->spec.db2 || s->db.i.left <= 0, r = endset(s);   /* a CALL ends with its last set */
	else r = s->in ? str_add(&s->msgs, p, n) || str_add(&s->msgs, "\n", 1) : say(s, p, n);
	if (r) core_msg(E, "sql: out of memory (the results are cut)");
}

/* n bytes of the clients' text at the end of the results
   (core_buf_append: a window on the last line follows); with no run
   going, what is held goes out */
static void opendef(Sess *s), counted(Sess *s), compared(Sess *s);
static ToolPane results = { .how = 'j' };   /* every query's results: one size */
static int xbuf, askx, xsplit;   /* the object explorer's buffer, 0 none; the node a password prompt is for (below); xopen's query in a window it opened */
static int xact(Editor *e, int key);

static void put(Sess *s, const char *p, size_t n)
{
	Buf *b = s->res ? core_buf_find(E, s->res) : NULL;
	if (s->keep && str_add(&s->raw, p, n)) core_msg(E, "sql: out of memory");
	if (!b || s->keep) return;
	s->o.n = s->lo = 0, s->at = text_len(b->text), s->line = text_lines(b->text);
	int r = (s->cmp && !s->fix && str_add(&s->raw, p, n)) || str_lines(&s->part, p, n, take, s);
	if (!r && s->in && !s->q.n) r = endset(s);   /* the run is over */
	else if (!r && s->in == 1 && loop_now() - s->t1 >= WAIT * 1000000LL) r = lay(s, 1);
	if (r) core_msg(E, "sql: out of memory (the results are cut)");
	if (s->o.n) core_buf_append(E, b, s->o.s, s->o.n);
}

static void putz(Sess *s, const char *z) { put(s, z, strlen(z)); }

/* passwords typed at the prompt a line without pass= asks for (SSMS's
   Connect dialog), by line name, for this run only: never written (the
   Connect design, Davy 2026-12-18); a failed login forgets its own */
static struct { char name[NAME], pass[256]; } keep[16];
static char asking[NAME];   /* the connection whose line lacked it, at the last lookup */

static int kept(const char *name, size_t n)   /* the line named by name's first n bytes: its keep, -1 none */
{
	for (int i = 0; i < (int)(sizeof keep / sizeof *keep); i++) if (*keep[i].name && strlen(keep[i].name) == n && !strncmp(keep[i].name, name, n)) return i;
	return -1;
}

/* a line of the client's own (net.err, out of memory) as an error */
static void fail(Sess *s, const char *m) { putz(s, NET_ERR), putz(s, m), putz(s, NET_ERR "\n"); }

/* name's login failed with m: the fix m names, "" none (the Connect
   design, Davy 2026-12-18: errors that say what to change); a typed
   password forgotten, asked again at the next :Connect */
static const char *fix(const char *name, const char *m)
{
	int k = kept(name, strcspn(name, "/"));
	if (k >= 0) memset(&keep[k], 0, sizeof keep[k]);
	return strstr(m, "certificate verify failed") ? "Its certificate is not trusted: add trust to its line (:Connect, Edit connections)."
		: strstr(m, "wrong version number") ? "Its port has no TLS: add trust to its line (:Connect, Edit connections), which on ClickHouse sends all in plain text."
		: strstr(m, "unknown host") ? "Check the host on its line (:Connect, Edit connections) and the network."
		: strstr(m, "Login failed") || strstr(m, "password authentication failed") || strstr(m, "ORA-01017") || strstr(m, "AUTHENTICATION_FAILED") ? "Check the user and pass= on its line (:Connect, Edit connections)." : "";
}

/* s's connection lost with its error; one that never logged in also
   gets its fix, under it */
static void lost(Sess *s, int login)
{
	const char *m = db_net(&s->db)->err, *f = login ? fix(s->spec.name, m) : "";
	fail(s, m);
	if (*f) putz(s, f), putz(s, "\n");
}

static void finish(void);

static void reread(const char *name);

/* the run is over: what it left held goes out, its status line */
static void end(Sess *s)
{
	size_t rows = 0;
	long long ms = (loop_now() - s->t0) / 1000000;
	int ran = s->q.n != 0;
	s->q.n = 0, s->on = 0, put(s, "", 0);
	if (!ran) return;   /* a connection dropped between runs: the last run's line stays */
	if (s->keep) {   /* the results as they were; it may start the next run, with a keep of its own */
		void (*keep)(Sess *) = s->keep;
		s->keep = NULL, keep(s), s->into = 0;
		return;
	}
	if (s->names && (s->fd < 0 || !db_txn(&s->db))) s->names = 0, reread(s->spec.name);   /* in a transaction nobody else sees them yet: at the end of the run that ends it */
	for (size_t i = 0; i < s->ng; i++) rows += s->g[i].rows;
	snprintf(s->status, sizeof s->status, "%s \xc2\xb7 %zu row%s \xc2\xb7 %02lld:%02lld:%02lld.%03lld \xc2\xb7 %.*s / %s",
		s->bad > 1 ? "Query was canceled by user" : s->bad ? "\xe2\x9c\x97 Query completed with errors" : "\xe2\x9c\x93 Query executed successfully",
		rows, rows == 1 ? "" : "s", ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, ms % 1000, (int)strcspn(s->spec.name, "/"), s->spec.name, s->spec.db);   /* name/db's name, then its database */
	if (s->cmp) finish();
}

/* :Compare's runs, ready once all have started */
static struct { int n, ready; Sess *s[8]; } G;

/* the end of w's line at q, NULL past its last */
static char *eol(const Str *w, char *q) { return q < w->s + w->n ? memchr(q, '\n', (size_t)(w->s + w->n - q)) : NULL; }

/* the widths s's run needs, set by set, widened into (*w)[0, *nw), grown */
static int measure(Sess *s, struct Grid **w, int *nw)
{
	int k = -1;
	for (char *q = s->raw.s, *z; (z = eol(&s->raw, q)); q = z + 1) {
		unsigned char m = (unsigned char)*q;
		if (m != 0xFE && (m != 0xFF || k < 0)) continue;
		if (m == 0xFE) {
			int c = 1;
			for (char *t = q + 1; t < z; t++) c += *t == '\t';
			if (++k >= *nw) {
				struct Grid *g = realloc(*w, (size_t)(k + 1) * sizeof *g);
				if (!g) return -1;
				*w = g, g[k] = (struct Grid){0}, *nw = k + 1;
			}
			struct Grid *g = &(*w)[k];
			if (c > g->n) {
				int *x = realloc(g->w, (size_t)c * sizeof *x);
				if (!x) return -1;
				memset(x + g->n, 0, (size_t)(c - g->n) * sizeof *x), g->w = x, g->n = c;
			}
		}
		widen(&(*w)[k], q, z, m == 0xFE);
	}
	return 0;
}

static void clear(Sess *s);

/* A comparison's row: run i's, in its set k, at byte at of its text; its
   key (its first cell, kn bytes) and the how-many-th with that key there */
typedef struct { const char *p; size_t n, kn, at; int i, k, occ; } Row;

static int integer(const char *p, size_t n) { size_t i = 0; while (i < n && p[i] >= '0' && p[i] <= '9') i++; return n && i == n; }
static int same(const Row *a, const Row *b) { return a->k == b->k && a->kn == b->kn && !memcmp(a->p, b->p, a->kn); }
static int bykey(const void *x, const void *y)
{
	const Row *a = x, *b = y;
	int na = integer(a->p, a->kn), nb = integer(b->p, b->kn), c = memcmp(a->p, b->p, a->kn < b->kn ? a->kn : b->kn);
	if (a->k != b->k) return a->k < b->k ? -1 : 1;
	if (na != nb) return na ? -1 : 1;   /* whole numbers before other keys: an order (PR 230's review: 9 < 10 < 1a < 9 was not) */
	if (a->kn != b->kn && (!c || na)) return a->kn < b->kn ? -1 : 1;   /* 9 before 10 */
	if (c) return c;
	return a->occ != b->occ ? (a->occ < b->occ ? -1 : 1) : a->i != b->i ? (a->i < b->i ? -1 : 1) : (a->at > b->at) - (a->at < b->at);
}

/* cell j of the row p[0, n) at *c, its length; -1 when the row has none */
static size_t nth(const char *p, size_t n, int j, const char **c)
{
	for (const char *t; j > 0; j--, n -= (size_t)(t - p) + 1, p = t + 1) if (!(t = memchr(p, '\t', n))) return (size_t)-1;
	const char *t = memchr(p, '\t', n);
	*c = p;
	return t ? (size_t)(t - p) : n;
}

/* Each run's rows paired by key, set by set (Davy, 2026-12-06: rows
   matched by a key column, as SSMS's Data Compare): the first column the
   key, each set's rows in the keys' order, a key a run lacks a filler
   there (a line marked 0xFA, which UTF-8 never holds), so a key is on the same line in every run's results; dif
   the marks line reads: a key some run lacks, each cell some run's
   differs from */
static int align(void)
{
	Row *r = NULL;
	size_t nr = 0, cr = 0;
	int nk[8], bad = 0;
	for (int i = 0; i < G.n && !bad; i++) {
		int k = -1;
		const Str *w = &G.s[i]->raw;
		for (char *q = w->s, *z; !bad && (z = eol(w, q)); q = z + 1) {
			unsigned char m = (unsigned char)*q;
			k += m == 0xFE;
			if (m != 0xFF || k < 0) continue;
			if (nr == cr) {
				Row *x = realloc(r, (cr = cr ? 2 * cr : 256) * sizeof *x);
				if (!(bad = !x)) r = x; else continue;
			}
			const char *c;
			r[nr++] = (Row){ q + 1, (size_t)(z - q - 1), nth(q + 1, (size_t)(z - q - 1), 0, &c), (size_t)(q - w->s), i, k, 0 };
		}
		nk[i] = k + 1;
	}
	if (nr) qsort(r, nr, sizeof *r, bykey);
	for (size_t j = 1; j < nr; j++) if (r[j].i == r[j - 1].i && same(&r[j], &r[j - 1])) r[j].occ = r[j - 1].occ + 1;
	if (nr) qsort(r, nr, sizeof *r, bykey);
	Str o[8] = {{0}};   /* the rows point into the old texts until every new one is made */
	for (int i = 0; i < G.n && !bad; i++) {
		Sess *s = G.s[i];
		int k = -1, nc = 0;
		size_t g = 0;
		s->dif.n = 0;
		for (char *q = s->raw.s, *z; !bad && (z = eol(&s->raw, q)); q = z + 1) {
			unsigned char m = (unsigned char)*q;
			if ((m == 0xFF && k >= 0) || (bad = str_add(&o[i], q, (size_t)(z - q + 1))) || m != 0xFE) continue;
			for (nc = 1, k++; q < z; q++) nc += *q == '\t';
			int hk = 0;
			for (int j = 0; j < G.n; j++) hk += nk[j] > k;
			while (g < nr && r[g].k < k) g++;
			for (size_t h = g, me; !bad && g < nr && r[g].k == k; g = h) {
				for (me = nr; h < nr && same(&r[h], &r[g]) && r[h].occ == r[g].occ; h++) if (r[h].i == i) me = h;
				if (me == nr) { bad = str_add(&o[i], "\xfa\n", 2); continue; }
				char d = (char)(h - g < (size_t)hk);
				bad = str_add(&o[i], r[me].p - 1, r[me].n + 2) || str_add(&s->dif, &d, 1);
				for (int j = 0; j < nc && !bad; j++) {
					const char *a = NULL, *b = NULL;
					size_t an = nth(r[me].p, r[me].n, j, &a), bn;
					d = 0;
					for (size_t x = g; x < h; x++) d |= (bn = nth(r[x].p, r[x].n, j, &b)) != an || (an != (size_t)-1 && memcmp(a, b, an));
					bad = str_add(&s->dif, &d, 1);
				}
			}
		}
	}
	for (int i = 0; i < G.n; i++)
		if (bad) str_free(&o[i]), G.s[i]->dif.n = 0;   /* each its own rows, unmarked */
		else str_free(&G.s[i]->raw), G.s[i]->raw = o[i];
	free(r);
	return bad ? -1 : 0;
}

/* Every run of the comparison in: each laid out again from its own text
   with the widest widths of them all, set by set, so the grids line up row
   for row (Davy, 2026-12-06: the same view across databases, diffed) */
static void finish(void)
{
	for (int i = 0; i < G.n; i++) if (!G.ready || G.s[i]->q.n) return;
	struct Grid *w = calloc(1, sizeof *w);   /* never NULL while laid out: fix marks the replay */
	int nw = 0, oom = !w || align();
	for (int i = 0; i < G.n && !oom; i++) oom = measure(G.s[i], &w, &nw);
	for (int i = 0; i < G.n && !oom; i++) {
		Sess *s = G.s[i];
		char st[sizeof s->status];
		Str r = s->raw;
		memcpy(st, s->status, sizeof st);
		s->raw = (Str){0}, clear(s), s->raw = r;
		s->fix = w, s->nfix = nw, s->di = 0;
		put(s, r.s, r.n);
		s->fix = NULL, s->nfix = 0, s->dif.n = 0;
		memcpy(s->status, st, sizeof st);
	}
	if (oom) core_msg(E, "sql: out of memory (the comparison's widths are each run's own)");
	for (int k = 0; k < nw; k++) free(w[k].w);
	free(w);
	G.ready = 0;
}

/* a new run's empty results */
static void clear(Sess *s)
{
	core_buf_fill(E, core_buf_find(E, s->res), "", 0, 0);
	for (size_t i = 0; i < s->ng; i++) free(s->g[i].w);
	snprintf(s->status, sizeof s->status, "Executing query... \xc2\xb7 %.*s / %s", (int)strcspn(s->spec.name, "/"), s->spec.name, s->spec.db);
	s->ng = s->nsp = s->ncut = s->nmk = s->raw.n = 0, s->in = s->bad = s->said = s->err = 0, s->part.n = s->held.n = s->msgs.n = s->whole.n = 0;
}

/* the grid line l is in (its names' line or after), or NULL */
static struct Grid *grid(Sess *s, size_t l)
{
	size_t lo = 0, hi = s->ng;
	while (lo < hi) { size_t m = (lo + hi) / 2; if (s->g[m].line <= l) lo = m + 1; else hi = m; }
	return lo && l - s->g[lo - 1].line < s->g[lo - 1].rows + 2 ? &s->g[lo - 1] : NULL;
}

/* line l of b, in memory kept for the next (no allocation once it is long
   enough); its length in *n, NULL when out of memory */
static char *text(const Buf *b, size_t l, size_t *n)
{
	static char *t;
	static size_t tn;
	size_t ls = text_line_start(b->text, l);
	*n = text_line_start(b->text, l + 1) - ls;
	char *q = *n > tn ? realloc(t, *n) : t;
	if (q) t = q, tn = *n > tn ? *n : tn, *n = text_read(b->text, ls, t, *n);
	return q;
}

/* the end of cell i of a row line t[0, n) whose cell starts at k (after
   its | ): its next |, past a value wider than the column (a | inside such
   a value, past the column's width, is taken for the cell's end) */
static size_t over(const struct Grid *g, int i, const char *t, size_t n, size_t k)
{
	size_t c, e = k + fit(t + k, k < n ? n - k : 0, (size_t)g->w[i], &c);
	while (i < g->n - 1 && e + 3 <= n && memcmp(t + e, "\xe2\x94\x82", 3)) e++;
	return i < g->n - 1 ? e : n;
}

/* The results' faces (Buf.faces): the grids' names, rule, row numbers and
   |, then the spans: NULLs, cuts, counts, the messages' rule and errors */
static void rfaces(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	Sess *s = sess(b->nr, 0);
	memset(f, FACE_NONE, z - a);
	if (!s) return;
	size_t l = text_line_of(b->text, a), ls = text_line_start(b->text, l), lo = 0, hi = s->nsp, n;
	struct Grid *g = grid(s, l);
	char *t;
	if (g && l - g->line < 2) memset(f, l == g->line ? FACE_PMENU_SEL : FACE_ORG_TABLE, z - a);
	else if (g && (t = text(b, l, &n))) {   /* a row: its number, then a | and a cell each */
		size_t k = (size_t)g->rn + 1;
		for (size_t j = a; j < z && j < ls + k; j++) f[j - a] = FACE_LINE_NR;
		for (int i = 0; i < g->n && k < n; i++) {
			for (size_t j = ls + k > a ? ls + k : a; j < z && j < ls + k + 3; j++) f[j - a] = FACE_ORG_TABLE;
			k = over(g, i, t, n, k + 4);
		}
	}
	while (lo < hi) { size_t m = (lo + hi) / 2; if (s->sp[m].a + s->sp[m].n <= a) lo = m + 1; else hi = m; }
	for (; lo < s->nsp && s->sp[lo].a < z; lo++)
		for (size_t j = s->sp[lo].a > a ? s->sp[lo].a : a, e = s->sp[lo].a + s->sp[lo].n; j < e && j < z; j++) f[j - a] = s->sp[lo].f;
}

/* the number after the line's last w (w[0] found from the end), -1 none */
static long after(const char *t, size_t n, const char *w)
{
	const char *p = t + n, *e = p;
	size_t k = strlen(w);
	while (p > t && *--p != *w) ;
	if ((size_t)(e - p) <= k || memcmp(p, w, k)) return -1;
	p += k;
	return match_num(&p, e);
}

/* Enter on an error's "Msg .., Line n" or the line under it, or on
   Postgres's, Oracle's, Db2's or ClickHouse's "(at character n)" (an error's face, the connection's kind): the query's line or character the server
   names, counted from the batch the message came in (SSMS's double-click
   on an error); the query's window, else the previous one (else this one)
   shows it.  1 taken, 0 not such a line. */
static int at(Sess *s)
{
	size_t l = E->win->line, n, lo = 0, hi = s->nsp, ls = core_line_start(E, l);
	while (lo < hi) { size_t m = (lo + hi) / 2; if (s->sp[m].a + s->sp[m].n <= ls) lo = m + 1; else hi = m; }
	if (lo >= s->nsp || s->sp[lo].a > ls || s->sp[lo].f != FACE_DIAG_ERROR) return 0;   /* an error's line, not a PRINT's */
	char *t = text(E->buf, l, &n);   /* a row's cell is whole's */
	if (!t) return 0;
	int pg = kind(&s->spec);
	long c = pg ? after(t, n, "(at character ") : -1, ln = !pg && n > 4 && !memcmp(t, "Msg ", 4) ? after(t, n, ", Line ") : -1;
	if (!pg && ln < 0 && l && (t = text(E->buf, l - 1, &n))) ln = n > 4 && !memcmp(t, "Msg ", 4) ? after(t, n, ", Line ") : -1;
	size_t commas = 0;
	for (size_t i = 0; ln >= 0 && i < n; i++) commas += t[i] == ',';
	if (commas > 3) return core_msg(E, "sql: a line in the procedure, not in the query"), 1;   /* "Procedure p, " before Line */
	if (s->k) return core_msg(E, "sql: a place in K's query or a preview's, not in yours"), 1;
	for (lo = 0, hi = s->nmk; lo < hi;) { size_t m = (lo + hi) / 2; if (s->mk[m].at <= ls) lo = m + 1; else hi = m; }
	Buf *q = core_buf_find(E, s->nr);
	if ((ln <= 0 && c <= 0) || !lo || !q) return 0;
	struct Mark m = s->mk[lo - 1];
	size_t z = text_len(q->text), a = m.a < z ? m.a : z, line = text_line_of(q->text, a), col = 0;
	if (ln > 0) line += (size_t)ln - 1;
	else {   /* Postgres counts characters, not bytes */
		for (long k = 1; k < c && a < z; k++) {
			unsigned char u[4];
			a += uni_len(u, text_read(q->text, a, (char *)u, z - a < 4 ? z - a : 4), 0);
		}
		line = text_line_of(q->text, a), col = a - text_line_start(q->text, line);
	}
	long k = core_buf_shown(E, s->nr);
	if (k ? core_win_goto(E, 'w', k) : (core_win_goto(E, 'p', 1), core_buf_goto(E, s->nr))) return 1;   /* no other window: this one */
	core_goto(E, line, col);
	return 1;
}

/* Enter on a row's cell: its whole value, unescaped, in the one Cell value
   buffer, shown in a split below as the results are (SSMS opens a long
   value in a window of its own).  1 taken, 0 not a cell. */
static int whole(Sess *s)
{
	static const char *const name = "Cell value";
	static int nr;
	static ToolPane pane = { .how = 'j' };
	size_t l = E->win->line, ls = core_line_start(E, l), n, k, lo = 0, hi = s->ncut;
	struct Grid *g = grid(s, l);
	char *t = g && l - g->line >= 2 ? text(E->buf, l, &n) : NULL;
	if (!t) return 0;
	k = (size_t)g->rn + 5;
	for (int i = 0; i < g->n - 1 && over(g, i, t, n, k) <= E->win->col; i++) k = over(g, i, t, n, k) + 4;
	if (k > n || E->win->col + 4 < k) return 0;   /* on the row number */
	while (lo < hi) { size_t m = (lo + hi) / 2; if (s->cut[m].at < ls + k) lo = m + 1; else hi = m; }
	Str v = {0};
	int i = 0;
	for (size_t x = (size_t)g->rn + 5; over(g, i, t, n, x) < k; i++) x = over(g, i, t, n, x) + 4;
	size_t e = over(g, i, t, n, k);
	if (lo < s->ncut && s->cut[lo].at < ls + e) i = str_add(&v, s->whole.s + s->cut[lo].p, s->cut[lo].n);
	else {
		while (e > k && (t[e - 1] == ' ' || t[e - 1] == '\n')) e--;
		i = str_add(&v, t + k, e - k);
	}
	if ((i = i || str_add(&v, "", 1))) core_msg(E, "sql: out of memory");
	if (i || core_pane(E, &nr, &pane, 1)) return str_free(&v), 1;
	E->buf->nomodifiable = 1;
	v.n = net_unesc(v.s, v.n - 1), v.s[v.n++] = '\n';   /* a line, as a file's */
	core_buf_fill(E, E->buf, v.s, v.n, 0);
	E->buf->status = name;
	str_free(&v);
	return 1;
}

/* The connections file's line for name, or with name "" the connection of
   the longest "dir" line holding path.  A line is
     name mssql|pg|db2|oracle|clickhouse host[\INSTANCE][:port] user database [trust] [pass=...]
   (db2: Db2 for i's host server, port 9471 unless given, database the
   default schema (- the user's own), a password always; oracle: port 1521
   unless given, database the service, trust: no TLS but on 2484;
   clickhouse: port 8443, or 8123 with trust, which has no TLS but on 8443; user - : the Windows login, SQL Server's from Windows; database - :
   the server alone, its default database), and name/db is name's with
   database db.  With all, every connection's name goes there, each ended by
   a 0 (the picker's list), and o is not set; a line that is none of these
   comes after them as a heading that says why, never what is in it
     dir folder name
   A password in the file makes it refused unless only its owner can read
   it (libpq's rule for ~/.pgpass).  0 found, -1 msg set. */
#ifdef _WIN32
#define HOME "USERPROFILE"
static int sep(char c) { return c == '\\' || c == '/'; }
#else
#define HOME "HOME"
static int sep(char c) { return c == '/'; }
#endif

/* The hosts :Connect took this run, each "T" (trust) or "-" then its
   name: the picker lists them and a picked host/db keeps the word */
static Str hosts;
static const char *known(const char *n, size_t len)
{
	for (const char *a = hosts.s, *z = a + hosts.n; a < z; a += strlen(a) + 1)
		if (strlen(a + 1) == len && !strncmp(a + 1, n, len)) return a;
	return NULL;
}

/* color= on a line: the status line's connection on a mode pill's face, a
   dot of its colour in the picker (SSMS's custom colour for a connection);
   none 0 */
static const struct { const char *name; int pill, dot; } COLOR[] = {
	{ "", 0, 0 }, { "red", FACE_MODE_REPLACE, FACE_MODE_REPLACE_FG }, { "peach", FACE_MODE_COMMAND, FACE_MODE_COMMAND_FG },
	{ "green", FACE_MODE_INSERT, FACE_MODE_INSERT_FG }, { "blue", FACE_MODE_NORMAL, FACE_MODE_NORMAL_FG }, { "mauve", FACE_MODE_VISUAL, FACE_MODE_VISUAL_FG },
};
static int color(const char *w)   /* w's index in COLOR, -1 none of them */
{
	for (int i = 1; i < (int)(sizeof COLOR / sizeof *COLOR); i++) if (!strcmp(w, COLOR[i].name)) return i;
	return -1;
}

static int lookup(const char *name, const char *path, Spec *o, Str *all)
{
	char f[4096], l[1024], want[NAME] = "", *db = NULL;
	size_t wn = 0;
	file_stdpath(f, sizeof f, 2, "/sql");
	FILE *fp = fopen(f, "r");
	if (!fp && !*name && !(all && hosts.n)) { core_msg(E, "sql: no connections file %s (src/sql/README.md)", f); return -1; }
#ifdef _WIN32   /* libpq checks pgpass.conf's mode off Windows only: the profile is the user's */
	int open = 1;
#else
	struct stat st;
	int open = fp && !fstat(fileno(fp), &st) && !(st.st_mode & 077);
#endif
	int host = 0, ln = 0;
	Str bad = { 0 };
	const char *kh;
	size_t best = 0, wl = (snprintf(want, sizeof want, "%s", name), strlen(want));
	/* ":Connect host trust": the word a line has after its database */
	int tr = wl > 6 && !strcmp(want + wl - 6, " trust") && (want[wl - 6] = 0, 1);
	for (int round = !!all; round < 2; round++, ln = 0, fp ? rewind(fp) : (void)0) {   /* the dir lines, then the connection */
		/* a name no line has is a SQL Server's host, on the Windows login,
		   alone: SSMS's Connect with Server name only (Davy, 2026-12-02) */
		while ((fp && fgets(l, sizeof l, fp)) || (round && !all && !host++ && snprintf(l, sizeof l, "%.*s mssql %.*s - -%s", (int)wn, want, (int)wn, want, tr || ((kh = known(want, wn)) && *kh == 'T') ? " trust" : "") > 0)) {
			char a[5][256] = {{0}}, x[3][256] = {""}, pass[256] = "", *pw = l, *g = l + strspn(l, " \t");
			ln++;
			if (all && !strncmp(g, "# group ", 8)) {   /* the picker's heading for the lines below it */
				g += 8 + strspn(g + 8, " \t");
				for (size_t n = strlen(g); n && match_space(g[n - 1]);) g[--n] = 0;
				if (*g && (str_add(all, "g", 1) || str_add(all, g, strlen(g) + 1))) break;
				continue;
			}
			/* pass= comes last and takes the rest of the line, spaces too
			   (Davy's password has them), but not a Windows editor's CR */
			while ((pw = strstr(pw + 1, "pass=")) && !match_space(pw[-1]));
			if (pw) pw[strcspn(pw, "\r\n")] = 0, snprintf(pass, sizeof pass, "%s", pw + 5), *pw = 0;
			int k = sscanf(l, "%255s %255s %255s %255s %255s %255s %255s %255s", a[0], a[1], a[2], a[3], a[4], x[0], x[1], x[2]);
			int tr1 = 0, co = 0, sp = 0, dir = !strcmp(a[0], "dir");
			for (int i = 0; i < 3; i++) {   /* trust and color= after the database, in any order; sp: a pass = with a space */
				tr1 |= !strcmp(x[i], "trust"), sp |= !strcmp(x[i], "pass");
				if (!co && !strncmp(x[i], "color=", 6)) co = color(x[i] + 6);
			}
			if (k < 1 || a[0][0] == '#' || (dir ? k < 3 || !path : !round)) continue;
			int hit = !strncmp(a[0], want, wn) && !a[0][wn];
			const char *no = dir ? NULL
				: strcmp(a[1], "mssql") && strcmp(a[1], "pg") && strcmp(a[1], "db2") && strcmp(a[1], "oracle") && strcmp(a[1], "clickhouse") ? "its second word is not mssql, pg, db2, oracle or clickhouse"
				: k < 5 ? "it needs name, kind, host, user and database" : sp ? "pass= takes no space before its =" : NULL;
			if (no && all && (str_addf(&bad, "gLine %d: %s", ln, no) || str_add(&bad, "", 1))) break;
			if (no && !all && hit) { fclose(fp); core_msg(E, "sql: line %d of %s: %s", ln, f, no); return -1; }
			if (no) continue;
			if (dir) {   /* "dir folder name": the folder may hold spaces */
				char t[4096], d[PATH_MAX], *fs = l + strspn(l, " 	") + 3, *fe = fs + strlen(fs), *nm;
				while (fe > fs && match_space(fe[-1])) fe--;
				for (nm = fe; nm > fs && !match_space(nm[-1]);) nm--;   /* the name: the last word */
				snprintf(a[2], sizeof a[2], "%.*s", (int)(fe - nm), nm);
				for (fe = nm; fe > fs && match_space(fe[-1]);) fe--;
				fs += strspn(fs, " 	");
				const char *h = getenv(HOME);
				int home = *fs == '~' && h;
				snprintf(t, sizeof t, "%s%.*s", home ? h : "", (int)(fe - fs - home), fs + home);
				if (file_full(t, d)) snprintf(d, sizeof d, "%s", t);   /* the buffer's name's form (C:\ on Windows) */
				size_t n = strlen(d);
				if (path && n > best && !strncmp(path, d, n) && (sep(path[n]) || sep(d[n - 1]))) best = n, snprintf(want, sizeof want, "%s", a[2]);
			} else if (all || hit) {
				if (all) {   /* its colour, its name; its kind, a password it lacks, its host */
					if (str_addf(all, "%c%s", '0' + (co > 0 ? co : 0), a[0]) || str_add(all, "", 1)
					    || str_addf(all, "%c%c%s", a[1][0], !*pass && strchr("mod", a[1][0]) && strcmp(a[3], "-") ? '1' : '0', a[2]) || str_add(all, "", 1)) break;
					continue;
				}
				*o = (Spec){ .pg = a[1][0] == 'p', .db2 = a[1][0] == 'd', .ora = a[1][0] == 'o', .ch = a[1][0] == 'c', .alone = !db && a[1][0] != 'd' && !strcmp(a[4], "-"), .bare = host };
				memcpy(o->name, want, sizeof want);
				/* host, host:port, [IPv6] or [IPv6]:port; SSMS's host,port too */
				char *cm = strrchr(a[2], ',');
				if (cm) *cm = ':';
				/* host\INSTANCE: its port comes from the server's SQL Browser at each connect, as SSMS's */
				char *bs = strchr(a[2], '\\');
				size_t il = bs ? strcspn(bs + 1, ":") : 0;
				if (bs) snprintf(o->inst, sizeof o->inst, "%.*s", (int)il, bs + 1), memmove(bs, bs + 1 + il, strlen(bs + 1 + il) + 1);
				char *h = a[2] + (a[2][0] == '['), *c = strrchr(h, a[2][0] == '[' ? ']' : ':');
				if (a[2][0] == '[' && c) *c++ = 0, c = *c == ':' ? c : NULL;
				const char *p = c ? c + 1 : NULL;
				long port = p ? match_num(&p, p + strlen(p)) : o->pg ? 5432 : o->db2 ? 9471 : o->ora ? 1521 : o->ch ? tr1 ? 8123 : 8443 : 1433;
				if (fp) fclose(fp);
				if (port <= 0 || port > 65535 || (p && *p)) { core_msg(E, "sql: %s: the port in %s is not a number from 1 to 65535", a[0], a[2]); return -1; }
				if (bs && (o->pg || o->ora || o->ch || !il)) { core_msg(E, o->ora ? "sql: %s: Oracle has no named instances: write host[:port], and the service name after the user" : il ? "sql: %s: only SQL Server has named instances" : "sql: %s: no instance name after the \\", a[0]); return -1; }
				if (p) *o->inst = 0;   /* a port given is used as it is, the Browser not asked (SqlClient's) */
				if (c && a[2][0] != '[') *c = 0;
				o->port = (int)port;
				snprintf(o->host, sizeof o->host, "%s", h);
				snprintf(o->user, sizeof o->user, "%s", a[3]);
				snprintf(o->db, sizeof o->db, "%s", db ? db : strcmp(a[4], "-") ? a[4] : o->pg ? "postgres" : "");   /* Postgres needs one: libpq's default */
				o->trust = tr1, o->color = co;
				if (co < 0) { core_msg(E, "sql: %s: color= takes red, peach, green, blue or mauve", o->name); return -1; }
				memcpy(o->pass, pass, sizeof pass);
				int kp = kept(a[0], strlen(a[0]));
				if (!o->pg && !o->db2 && !o->ch && !*o->pass && strcmp(o->user, "-") && kp < 0) { snprintf(asking, sizeof asking, "%s", want); core_msg(E, "sql: %s has no pass=", o->name); return -1; }   /* user "-": the Windows login */
				if (*o->pass && !open) { core_msg(E, "sql: %s holds a password but others can read it (chmod 600)", f); return -1; }
				if (kp >= 0 && !*o->pass) snprintf(o->pass, sizeof o->pass, "%s", keep[kp].pass);   /* typed, never in the file: its mode no matter */
				return 0;
			}
		}
		if (round == 0 && !*want) break;
		if (round == 0) db = strchr(want, '/'), wn = db ? (size_t)(db++ - want) : strlen(want);
	}
	if (fp) fclose(fp);
	if (all) {
		if (bad.n) str_add(all, bad.s, bad.n);
		str_free(&bad);
		return 0;
	}
	if (*want) core_msg(E, "sql: no connection %s in %s", want, f);
	else core_msg(E, "sql: no connection for this folder: :Connect name, or a dir line in %s", f);
	return -1;
}

static void wake(void *ctx, int fd);

static int up(const Sess *s) { return s->fd != -1 && db_state(&s->db) >= DB_READY; }

/* The loop's watch of *fd moved to where n now is (ClickHouse's client has a
   connection for each run: ch.h), w: more is to be sent.  n NULL: a
   cancel's, done.  -1: no watch left */
static int follow(int *fd, const Net *n, int w, void (*fn)(void *, int), void *ctx)
{
	int now = !n ? -1 : n->fd < 0 ? REST : n->fd;
	if (now != *fd) {
		if (*fd >= 0) loop_unwatch(*fd);
		*fd = now;
		if (now >= 0 && loop_watch(now, fn, ctx)) return -1;
	}
	if (now >= 0) loop_write(now, w);
	return 0;
}

/* Opens c with the loop watching it, fn waking: its fd, or -1 with d's
   error set (the caller closes d once it has read it: db_close clears it) */
static int dial(Db *d, const Spec *c, void (*fn)(void *, int), void *ctx)
{
	/* Db2 for i: a user and a password always (its line's dialect is read without them) */
	if (c->db2 && (!strcmp(c->user, "-") || !*c->pass)) { *d = (Db){ .t.net.fd = -1 }, snprintf(d->t.net.err, sizeof d->t.net.err, "sql: %.200s: Db2 for i needs a user and pass=", c->name); return -1; }
	int r = db_open(d, c->ch ? DB_CH : c->ora ? DB_ORA : c->db2 ? DB_DB2 : c->pg, c->host, c->port, *c->inst ? c->inst : NULL, c->pg || strcmp(c->user, "-") ? c->user : NULL, c->pass, c->db, c->trust);
	Net *n = db_net(d);
	int fd = -1;
	if (r || follow(&fd, n, 1, fn, ctx)) {   /* 1: the connect and the first bytes */
		if (!*n->err) snprintf(n->err, sizeof n->err, "sql: too many watches");
		return -1;
	}
	return fd;
}

/* A connection's catalog (sql_catalog), read on a connection of its own
   when a buffer on it is first shown, with no login asked for (Davy,
   2026-12-25), and at a session's login if that failed (SqlCat.tla) */
typedef struct Cat {
	struct Cat *next;
	char name[NAME];
	Db db;
	struct Look *look;      /* its server's lookup while st is 4 */
	int fd, st, pg, ora, ch;    /* its connection while it reads (-1 none); 0 not read, 4 its server looked up, 1 logging in, 3 reading, 2 read, -1 failed */
	char db2[2 * NAME + 3]; /* Db2 for i: its schema as a literal, '' none */
	int q;                  /* the query of names_query that is out */
	Names n, in, *to;       /* the names; those of a read again under way; which of the two it fills */
} Cat;

static Cat *C;

static Cat *cat(const char *name, int make)
{
	Cat *c = C;
	while (c && strcmp(c->name, name)) c = c->next;
	if (!c && make && (c = calloc(1, sizeof *c))) *c = (Cat){ .next = C, .fd = -1 }, snprintf(c->name, sizeof c->name, "%s", name), C = c;
	return c;
}

/* a server alone just picked: its databases, when read, open the picker
   again, unless a key reached sql_key since (any key but those the
   terminal takes), another :Connect (a password prompt's keys never
   reach sql_key), or the terminal is open
   (SqlCat.tla's Pick); one that failed opens it with its error and fix,
   as the Connect design draws it */
static char pickfor[NAME];
static int pickuse;   /* pickfor's read was :Use's: its list opens, not the picker */
static int uselist(Editor *e, const char *nm);

static void uncat(Cat *c, int st)   /* its connection closed, its state st */
{
	int mine = st && !strcmp(pickfor, c->name);
	char m[NAME + 1200] = "";   /* core_msg cuts it to the line */
	const char *err = db_net(&c->db)->err;   /* before the close clears it */
	const char *f = mine && st < 0 && c->st == 1 ? fix(c->name, err) : "";   /* its login's */
	if (mine && st < 0) snprintf(m, sizeof m, "sql: %s: %s%s%s", c->name, err, *f ? " " : "", f);
	if (c->fd >= 0) loop_unwatch(c->fd);
	if (c->st == 1 || c->st == 3) db_close(&c->db);
	c->fd = -1, c->st = st;
	names_free(&c->in);   /* half a read's: the next would add to them */
	if (mine) *pickfor = 0;
	if (mine && !pickuse && !tools_term()) tools_pick(E, PICK_SQL), core_changed = 1;
	if (*m) core_msg(E, "%s", m);
}

/* a background connection's wake (the catalog's, the explorer's): 1 its
   login or an answer is complete, -1 it failed; no login's messages */
static int bgio(Db *d)
{
	int was = db_state(d), r = db_io(d, 1), now = db_state(d);
	if (was < DB_READY) db_out(d)->n = 0;
	return r || now == DB_DEAD ? -1 : now == DB_READY && was != DB_READY;
}

/* the first error in a background answer o, cut out of it; NULL none */
static char *failure(Str *o)
{
	char *e = o->n ? memchr(o->s, NET_ERR[0], o->n) : NULL, *z = e ? memchr(e + 1, NET_ERR[0], o->n - (size_t)(e + 1 - o->s)) : NULL;
	if (z) *z = 0;
	return e ? e + 1 : NULL;
}

static void catwake(void *ctx, int fd)
{
	Cat *c = ctx;
	(void)fd;
	int r = bgio(&c->db);
	Str *o = db_out(&c->db);
	/* the first idle after the login (which may run a batch of its own
	   first: TDS's) sends the first query, each one after has its rows */
	if (r > 0) {
		const char *v = c->st == 3 ? failure(o) : NULL, *q;
		/* a timeout: no names, so those before stay; one after the first costs its own */
		if (v && !c->q) { snprintf(db_net(&c->db)->err, sizeof db_net(&c->db)->err, "%s", v), uncat(c, -1); return; }
		if (c->st == 1) r = 0, c->st = 3, c->q = 0, c->to = c->n.at.n ? &c->in : &c->n;   /* the first read's names serve as they come */
		else r = v ? 0 : names_take(c->to, o), c->q++;
		if (!r && c->q == 1 && !strcmp(pickfor, c->name)) {   /* its databases, which a picker waits for */
			*pickfor = 0;
			if (!tools_term()) pickuse ? uselist(E, c->name) : tools_pick(E, PICK_SQL), core_changed = 1;
		}
		o->n = 0;
		if (!r && (q = names_query(c->ch ? DB_CH : c->ora ? DB_ORA : *c->db2 ? DB_DB2 : c->pg ? DB_PG : DB_TDS, c->q, c->db2))) r = db_query(&c->db, q);
		else {   /* the names before a reread served until now */
			if (!r && c->to == &c->in) names_free(&c->n), c->n = c->in, c->in = (Names){ 0 };
			uncat(c, r ? -1 : 2);
			return;
		}
	}
	if (r) { uncat(c, -1); return; }
	if (follow(&c->fd, db_net(&c->db), db_pending(&c->db), catwake, c)) uncat(c, -1);
}

static void catread(const Spec *p)   /* a session on p logged in: its catalog read, unless read or reading */
{
	Cat *c = cat(p->name, 1);
	if (!c || c->st > 0) return;
	c->st = 1, c->pg = p->pg, c->ora = p->ora, c->ch = p->ch, *c->db2 = 0;
	if (p->db2) {   /* the default schema db2_open sets: the line's, else the user's, in capitals, quoted */
		char *o = c->db2;
		*o++ = '\'';
		for (const char *n = *p->db ? p->db : p->user; *n; n++) {
			if (*n == '\'') *o++ = '\'';
			*o++ = (char)toupper((unsigned char)*n);
		}
		*o++ = '\'', *o = 0;
	}
	if ((c->fd = dial(&c->db, p, catwake, c)) < 0) uncat(c, -1);
}

/* The names of name's server read again (Davy, 2026-12-23: after an F5
   that creates, alters or drops something and after R in the explorer), on
   each connection a session is on: now if it is logged in, else at its
   next login.  A read still logging in finds them; one further is begun
   again; the names before are served until then, also when it fails.  One
   that failed stays failed: at 0 the next drawing would log in again, with
   nobody asking (SqlCat.tla). */
static void reread(const char *name)
{
	size_t n = strcspn(name, "/");
	for (size_t i = 0; i < nS; i++) {
		const Sess *s = S[i];
		Cat *c = strncmp(s->spec.name, name, n) || !strchr("/", s->spec.name[n]) ? NULL : cat(s->spec.name, 0);
		if (!c || c->st == 1) continue;
		int now = c->st == 3 || up(s);   /* 3: the picker may wait for it */
		if (now || c->st == 2) uncat(c, 0);
		if (now) catread(&s->spec);
	}
}

/* A server is looked up in place (net_known, and up to BROWSE_MS for a
   named instance's port), which only a login the user asked for may wait
   for: a child of this program asks first, and once the server answered it
   the same questions take no time (hypothesis: the system keeps the
   answer).  l is c's, unless c was let go meanwhile (uncat). */
struct Look { Cat *c; Spec p; };
static int childs;   /* sql_host answers for this program's child */
int sql_host(int argc, char **argv)
{
	if (argc != 4 || strcmp(argv[1], "--sql-host")) return childs = 1, -1;
	const char *host = argv[2], *inst = argv[3];
	char err[300];
	int r = *inst ? net_browse(host, 1434, inst, err, sizeof err) < 0 : net_known(host, err, sizeof err) != 0;
	if (r) fputs(err, stdout);
	return r;
}
static void looked(void *ctx, int stream, const char *b, size_t n)
{
	struct Look *l = ctx;
	int mine = l->c->st == 4 && l->c->look == l;
	if (stream) {   /* why not, for uncat's message */
		Net *t = db_net(&l->c->db);
		if (mine && n) snprintf(t->err, sizeof t->err, "%.*s", (int)n, b);
		return;
	}
	if (mine) uncat(l->c, n ? -1 : 0);
	if (mine && !n) catread(&l->p);
	free(l);
}
static void look(const Spec *p)   /* a buffer on p is shown: its names read, once */
{
	Cat *c = cat(p->name, 1);
	struct Look *l = childs && c && !c->st ? malloc(sizeof *l) : NULL;
	if (!l) return;
	*l = (struct Look){ c, *p }, c->look = l, c->st = 4;
	if (proc_spawn((char *[]){ (char *)proc_self(), "--sql-host", l->p.host, l->p.inst, NULL }, NULL, looked, l) < 0) c->st = -1, free(l);
}

static void next(Sess *s);
static void none(void *ctx)
{
	Sess *s = ctx;
	put(s, db_out(&s->db)->s, db_out(&s->db)->n), db_out(&s->db)->n = 0;
	next(s);
}

static void kills(Sess *s)   /* the loop's watch of the cancel's connection; closed: the cancel is done */
{
	Net *k = db_kill(&s->db);
	follow(&s->kill, k, k && k->snd.n > 0, wake, s);
}

static void rekill(void *ctx) { Sess *s = ctx; db_io(&s->db, 0), kills(s); }   /* ClickHouse's KILL again (ch.h) */

static void hang(Sess *s)   /* the connection closed (drop's, without its run's end) */
{
	if (s->fd >= 0) loop_unwatch(s->fd);
	if (s->kill >= 0) loop_unwatch(s->kill);
	if (s->fd != -1 || s->kill >= 0) db_close(&s->db);
	loop_timer(none, s, -1), loop_timer(rekill, s, -1);
	s->fd = s->kill = -1;
	s->i = s->cancel = 0;
}

/* the connection, gone or replaced: a run ends with how far it got, since
   no server says whether what it was running took effect (Davy, 2026-12-23) */
static void drop(Sess *s)
{
	if (s->q.n) s->bad |= 1;
	if (s->i < s->q.n && s->left < s->q.b[s->i].count && !s->k) {   /* one is out; K's query changes nothing */
		char t[200];
		long done = -1 - s->left, all = 0;   /* the one out is not done */
		for (size_t i = 0; i < s->q.n; i++) all += s->q.b[i].count, done += i <= s->i ? s->q.b[i].count : 0;
		if (s->spec.ora || s->spec.db2 || s->spec.ch) snprintf(t, sizeof t, "%ld statement%s finished. The next one", s->ended, s->ended == 1 ? "" : "s");   /* cut from one batch by the client */
		else snprintf(t, sizeof t, "%ld of %ld batch%s finished. Batch %ld", done, all, all == 1 ? "" : "es", done + 1);
		putz(s, t), putz(s, strstr(db_net(&s->db)->err, "SESSION_NOT_FOUND") ? " was not run: the server restarted, or an hour passed. F5 logs in again.\n"
			: s->spec.ch ? " may or may not have been carried out.\n" : " may or may not have been carried out. Anything not committed is undone.\n");
	}
	hang(s), end(s);
}

static void send(Sess *s, const char *q)
{
	if (db_query(&s->db, q) || follow(&s->fd, db_net(&s->db), db_pending(&s->db), wake, s)) { fail(s, db_net(&s->db)->err); drop(s); return; }
	if (db_state(&s->db) == DB_READY) loop_timer(none, s, 0);   /* nothing sent (only comments; Db2's refusal), so no answer will wake us */
}

/* SSMS's plans: SET SHOWPLAN_XML (nothing runs) or STATISTICS XML ON in a
   batch of its own before the run's, OFF after them, cancelled or not.
   Postgres's EXPLAIN in a transaction rolled back after them, a savepoint
   in one already open: ANALYZE's changes undone (Davy, 2026-12-06), and a
   statement misread as two too; in a failed one EXPLAIN fails anyway.  The
   row counts too: one that fails must not fail Davy's transaction; and a
   preview, READ ONLY, so the server itself refuses a change */
static int set(Sess *s, int on)
{
	if (!s->plan || s->spec.ch || (s->plan >= COUNTS && !s->spec.pg) || (s->on > 0) == on || (on && (s->i >= s->q.n || (s->spec.pg && s->db.g.txn == 'E')))) return 0;
	char q[64];
	int sp = on ? s->spec.pg && s->db.g.txn == 'T' : s->on == 2;
	if (s->spec.pg) snprintf(q, sizeof q, "%s", s->plan == PREVIEW && on ? (sp ? "SAVEPOINT homeros; SET TRANSACTION READ ONLY" : "BEGIN READ ONLY") : on ? (sp ? "SAVEPOINT homeros" : "BEGIN") : sp ? "ROLLBACK TO homeros; RELEASE homeros" : "ROLLBACK");
	else snprintf(q, sizeof q, "SET %s %s", s->plan == 1 ? "SHOWPLAN_XML" : "STATISTICS XML", on ? "ON" : "OFF");
	s->on = on ? 1 + sp : -s->on;   /* its end sent: the plan's until the run ends */
	send(s, q);
	if (s->spec.pg) s->db.g.quiet = 1;   /* its tags are not the query's */
	return 1;
}

/* The state file's lines, "time\tname\tversion\n", newest first: the
   picker's Recent (SSMS's most recently used servers) and each server's
   version as its last login gave it */
static Str recent;
static int rread;
static void recents(void)
{
	char f[4096], t[4096];
	if (rread++) return;
	file_stdpath(f, sizeof f, 1, "/sql-recent");
	FILE *fp = fopen(f, "r");
	for (size_t k; fp && (k = fread(t, 1, sizeof t, fp)) && !str_add(&recent, t, k);) {}
	if (fp) fclose(fp);
}

/* name logged in, the server ver: first in the file, an older line of name gone */
static void used(const char *name, const char *ver)
{
	Str w = { 0 };
	char f[4096];
	recents();
	int r = str_addf(&w, "%lld\t%s\t%s\n", (long long)time(NULL), name, ver);
	for (char *p = recent.s, *z = p + recent.n, *n, *t; !r && p < z && (n = memchr(p, '\n', (size_t)(z - p))); p = n + 1)
		if (!(t = memchr(p, '\t', (size_t)(n - p))) || strncmp(t + 1, name, strlen(name)) || t[1 + strlen(name)] != '\t') r = str_add(&w, p, (size_t)(n + 1 - p));
	if (r) { str_free(&w); return; }
	str_free(&recent), recent = w;
	file_stdpath(f, sizeof f, 1, "/sql-recent");
	file_mkdirs(f);
	FILE *fp = fopen(f, "w");
	if (fp) fwrite(recent.s, 1, recent.n, fp), fclose(fp);
}

/* the i-th line of the state file: its name into *name, its version, its time; NULL past the last */
static const char *recent_at(size_t i, const char **name, long long *when)
{
	for (char *p = recent.s, *z = p + recent.n, *n; p < z && (n = memchr(p, '\n', (size_t)(z - p))); p = n + 1, i--) {
		char *a = memchr(p, '\t', (size_t)(n - p)), *b = a ? memchr(a + 1, '\t', (size_t)(n - a - 1)) : NULL;
		if (!b) return NULL;
		if (i) continue;
		static char nm[NAME], v[32];
		snprintf(nm, sizeof nm, "%.*s", (int)(b - a - 1), a + 1), snprintf(v, sizeof v, "%.*s", (int)(n - b - 1), b + 1);
		*name = nm, *when = atoll(p);
		return v;
	}
	return NULL;
}

/* server's version as the state file has it (name or name/db's newest line), "" none */
static const char *version(const char *server)
{
	const char *n, *v;
	long long t;
	size_t sn = strlen(server);
	for (size_t i = 0; (v = recent_at(i, &n, &t)); i++) if (!strncmp(n, server, sn) && (!n[sn] || n[sn] == '/') && *v) return v;
	return "";
}

/* Sends the next batch that runs, or ends the run */
static void next(Sess *s)
{
	if (set(s, 1)) return;
	while (s->i < s->q.n && s->left <= 0) if (++s->i < s->q.n) s->left = s->q.b[s->i].count;
	if (s->i >= s->q.n) {
		if (set(s, 0)) return;
		if (s->q.n && s->bad > 1) end(s);   /* cancelled: no time */
		else if (s->q.n) {
			char t[64];
			putz(s, (snprintf(t, sizeof t, "\nCompletion time: %.0f ms\n", (double)(loop_now() - s->t0) / 1e6), t));
			end(s);
		}
		return;
	}
	SqlBatch b = s->q.b[s->i];   /* from the text at F5: edits since do not change the run (SqlSess.tla's Snapshot) */
	const char *x = !s->spec.pg || !(s->plan % COUNTS) ? "" : s->plan == 1 ? "EXPLAIN (FORMAT JSON) " : "EXPLAIN (ANALYZE, FORMAT JSON) ";
	s->sql.n = 0;
	if (s->spec.ch) s->db.c.plan = s->plan % COUNTS, s->db.c.brief = (s->k && s->plan != PREVIEW) || *s->defn;
	if (s->spec.pg) s->db.g.skip = (long)strlen(x);   /* the server counts the prefix in an error's place */
	if (str_add(&s->sql, x, strlen(x)) || str_add(&s->sql, s->decl.s + b.pre, b.npre) || str_add(&s->sql, s->text.s + (b.a - s->base), b.z - b.a) || str_add(&s->sql, "", 1)) { fail(s, "sql: out of memory"); end(s); return; }
	s->left--;
	if (b.npre) put(s, s->decl.s + b.pre, b.npre - 1), putz(s, "\n");   /* which value ran (Davy, 2026-11-27: a kept value wins over an edited DECLARE) */
	Buf *r = s->keep ? NULL : core_buf_find(E, s->res);   /* a kept answer is in no results */
	struct Mark *m = r ? realloc(s->mk, (s->nmk + 1) * sizeof *m) : NULL;
	if (m) s->mk = m, m[s->nmk++] = (struct Mark){ text_len(r->text), b.a };
	send(s, s->sql.s);
}

static void wake(void *ctx, int fd)
{
	Sess *s = ctx;
	(void)fd;
	int was = db_state(&s->db), r = db_io(&s->db, 1);
	Str *o = db_out(&s->db);
	if (was >= DB_READY) put(s, o->s, o->n);   /* the login's messages are not the query's (SSMS shows none) */
	o->n = 0;
	kills(s);
	if (s->spec.ch && s->db.c.again == 1) s->db.c.again = 2, loop_timer(rekill, s, 100);
	if (r || db_state(&s->db) == DB_DEAD) {
		lost(s, was < DB_READY);
		drop(s);
		core_changed = 1;
		return;
	}
	follow(&s->fd, db_net(&s->db), db_pending(&s->db), wake, s);
	if (was < DB_READY && db_state(&s->db) >= DB_READY) catread(&s->spec), used(s->spec.name, db_ver(&s->db));
	if (db_state(&s->db) == DB_READY && was != DB_READY) {
		if (s->cancel) s->cancel = 0, s->i = s->q.n, core_changed = 1;   /* the status line's word; the server answered the cancel: the run ends here (SqlSess.tla) */
		next(s);
	}
}

static void dress(Sess *s)   /* the current buffer, s's results */
{
	E->buf->nonumber = E->buf->nomodifiable = 1;
	E->buf->faces = rfaces, E->buf->status = s->status;
}

/* The results in a split below the query (make.c's window); another
   query's results shown give their window up first (one results split, as
   SSMS has one per query window).  The cursor stays.  With any, results
   shown in another frame are left there, written in place (Davy,
   2026-12-06: F5 writes there and stays put).  0 ok, -1 msg set. */
static int show(Sess *s, int any)
{
	if (s->res && core_buf_shown(E, s->res)) { core_unzoom(E); return 0; }
	if (any && s->res && core_buf_elsewhere(E, s->res)) return 0;
	long k, one = 0;   /* one results split; the query's comparison, all of it (Davy, 2026-12-07) */
	for (size_t i = 0; i < nS; i++)
		if (S[i]->res && (k = core_buf_shown(E, S[i]->res)) && (!one++ || (S[i]->cmp && S[i]->nr == s->nr)) && (core_win_goto(E, 'w', k) || core_close(E, 0))) return -1;
	if (one && core_win_goto(E, 'w', core_buf_shown(E, s->nr))) return -1;
	if (core_pane(E, &s->res, &results, 1)) return -1;
	dress(s);
	return core_win_goto(E, 'p', 1);
}

/* name's "type = value" in a "@name\0type = value\0" list, case ignored */
static const char *val(const Str *l, const char *name)
{
	for (size_t i = 0; i < l->n; i += strlen(l->s + i) + 1, i += strlen(l->s + i) + 1)
		if (!strcasecmp(l->s + i, name)) return l->s + i + strlen(l->s + i) + 1;
	return NULL;
}

/* The file's DECLAREs, batch by batch (GO ends one), into d */
static int defaults(const Buf *b, Str *out, Str *d)
{
	SqlBatches f = {0};
	int r = sql_split(b->text, 0, text_len(b->text), &f) < 0;
	for (size_t i = 0; !r && i < f.n; i++) r = sql_vars(b->text, f.b[i].a, f.b[i].z, out, d);
	free(f.b);
	return r;
}

/* Each batch's undeclared @variables DECLAREd before it, on its first
   line (the server's line numbers stay the buffer's), from :Declare; the
   first without one is asked for as Davy would type it (DataGrip's
   parameter prompt), with the file's own DECLARE of it as the default.
   0 ready, 1 asked, -1 out of memory. */
static int params(Sess *s, const Buf *b)
{
	Str need = {0}, file = {0}, d = {0};
	int r = 0;
	s->decl.n = 0;
	for (size_t i = 0; !r && i < s->q.n; i++) {
		SqlBatch *q = &s->q.b[i];
		r = sql_vars(b->text, q->a, q->z, &need, NULL), q->pre = s->decl.n;
		for (size_t j = 0; !r && j < need.n; j += strlen(need.s + j) + 1) {
			const char *v = val(&s->vars, need.s + j), *f;
			if (v) { r = str_addf(&s->decl, "DECLARE %s %s; ", need.s + j, v); continue; }
			if ((r = defaults(b, &file, &d))) break;
			/* the default only if the command line holds all of it, and no
			   line break (a string's), which would be Enter */
			char k[sizeof E->cmd];
			f = val(&d, need.s + j);
			if (snprintf(k, sizeof k, "Declare %s %s", need.s + j, f && !strpbrk(f, "\r\n") ? f : "") > (int)sizeof k - 4) snprintf(k, sizeof k, "Declare %s ", need.s + j);   /* keys takes a key while 4 bytes are left */
			keys_feed(E, KEY_ESC, 1), keys_feed(E, ':', 1);
			for (size_t i = 0, m = strlen(k), l; i < m; i += l)   /* code points, as typed */
				l = uni_len((const unsigned char *)k, m, i), keys_feed(E, (int)uni_cp((const unsigned char *)k, m, i), i + l < m);
			W = s, r = 1;
		}
		q->npre = s->decl.n - q->pre;
	}
	free(need.s), free(file.s), free(d.s);
	return r;
}

/* sql_dialect's: 't' SQL Server's, 0 none found yet (an oracle line without
   a password gives its dialect alone) */
static int dialect(const Spec *c) { return kind(c) ? kind(c) : c->name[0] ? 't' : 0; }

/* s may start a run: none running, its connection known.  0 yes, -1 msg set */
static int idle(Sess *s, const Buf *b)
{
	if (s->q.n) { core_msg(E, s->cancel ? "sql: the server has not answered the cancel yet" : "sql: a query is running (Ctrl-C or Alt+Break cancels)"); return -1; }
	if (s->spec.name[0]) return 0;
	if (lookup("", b->full, &s->spec, NULL)) return -1;
	if (dialect(&s->spec)) lsp_restart(b->lsp);   /* asked before the status line did: checked in its dialect */
	return 0;
}

/* t may change the names completion offers (INSERT INTO does not, SELECT
   INTO does); a word in a string counts, since EXEC may run it, and a
   false yes only reads them once more */
static int renames(const Str *t)
{
	static const char *const w[] = { "CREATE", "ALTER", "DROP", "RENAME", "SP_RENAME", NULL };
	int sel = 0;
	for (size_t i = 0; i < t->n; i++) {
		if (i && sql_part(t->s[i - 1])) continue;
		if (sql_any(t->s, t->n, i, w) || (sel && sql_word(t->s, t->n, i, "INTO"))) return 1;
		sel = (sel || sql_word(t->s, t->n, i, "SELECT")) && !sql_word(t->s, t->n, i, "INSERT");
	}
	return 0;
}

/* the first of s's n bytes that is not text, n when all are: a NUL would
   end a batch early, and what is not UTF-8 would reach SQL Server as another
   character (uni_len takes Neovim's: C0 A7 is a quote, surrogates and past
   U+10FFFF too) */
static size_t untext(const char *s, size_t n)
{
	const unsigned char *u = (const unsigned char *)s;
	unsigned char enc[4];
	size_t i = 0;
	for (size_t k; i < n && u[i]; i += k) {
		unsigned c = uni_cp(u, n, i);
		k = uni_len(u, n, i);
		if (c >= 0x110000 || (c >= 0xD800 && c < 0xE000) || (size_t)uni_put(enc, c) != k) break;
	}
	return i;
}

/* s's run of s->text in the batches s->q, into its results */
static int go(Sess *s)
{
	size_t n = s->text.n, i = untext(s->text.s, n);   /* never another batch than the one shown */
	if (i < n) {
		core_msg(E, "sql: line %zu has the byte %02X, which is not text: nothing sent",
			text_line_of(core_buf_find(E, s->nr)->text, s->base + (s->k || s->keep ? 0 : i)) + 1, (unsigned char)s->text.s[i]);   /* K's and gd's text is a template */
		s->keep = NULL, s->q.n = 0;
		return -1;
	}
	if (!s->k && !s->keep) s->names |= renames(&s->text);
	if (s->keep) s->raw.n = 0, s->bad = 0;
	else if (show(s, 1)) { s->q.n = 0; return -1; }
	else clear(s);
	s->i = 0, s->ended = 0, s->left = s->q.b[0].count, s->t0 = loop_now();
	if (s->fd != -1) { next(s); return 0; }
	if ((s->fd = dial(&s->db, &s->spec, wake, s)) < 0) { lost(s, 1); db_close(&s->db), end(s); return -1; }
	return 0;
}

/* why two queries cannot be compared (same.h's r), said: 1, or 0 when they can */
static int unlike(int r)
{
	static const char *const no[] = { "out of memory", "a table variable is empty outside its own batch: not compared", "each must be one SELECT, without INTO, FOR, a sequence's next number or a query sent to another server",
		"a WITH query has the name of a table: not compared", "two tables have one name: not compared" };
	return r < 0 && (core_msg(E, "sql: %s", no[-r - 1]), 1);
}

/* the query that counts the rows of b's [a, z), or previews its change, into q */
static int made(Sess *s, const Buf *b, size_t a, size_t z, int plan, Str *q)
{
	q->n = 0;
	if (plan == PREVIEW) {
		static const char *const no[] = { "out of memory", "this changes or reads a table variable, which is empty outside its own batch: not previewed", "no UPDATE or DELETE under the cursor",
			"no preview of this form: (a, b) = .., @v = .., a part of a column, a cursor's row, a sequence's next number, a query sent to another server, two tables it may mean, a quote left open or a second statement" };
		int r = preview(b->text, a, z, kind(&s->spec), q);
		return r ? core_msg(E, "sql: %s", no[-r - 1]), -1 : 0;
	}
	long n = flow(b->text, a, z, kind(&s->spec), s->why, q, &s->step);
	if (n <= 0) {
		core_msg(E, n == -1 ? "sql: out of memory" : n ? "sql: this reads a table variable, which is empty outside its own batch: not counted" : *s->why ? "sql: name the row by its table's name in this query (:Why o.id = 3)" : "sql: no SELECT from a table here to count");
		return -1;
	}
	return 0;
}

static int copy(Str *o, const Text *t, size_t a, size_t z)
{
	char b[4096];
	int bad = 0;
	for (size_t k; !bad && a < z; a += k) k = text_read(t, a, b, z - a < sizeof b ? z - a : sizeof b), bad = !k || str_add(o, b, k);
	return bad;
}

static int run(Sess *s, size_t a, size_t z, int plan)
{
	Buf *b = core_buf_find(E, s->nr);
	if (idle(s, b)) return -1;
	long bad = 0;
	static Str cq;   /* the counts', preview's or keys' own text, made before a :Declare is asked for */
	s->q.n = 0;
	if (plan >= COUNTS && plan != SAME && made(s, b, a, z, plan, &cq)) return -1;
	if (plan % COUNTS && (s->spec.db2 || s->spec.ora)) return core_msg(E, "sql: %s shows no query plans yet (SPC L turns the actual plan off)", s->spec.ora ? "Oracle" : "Db2 for i"), 0;
	if (kind(&s->spec) || plan >= COUNTS) {   /* one batch (Db2's, Oracle's and ClickHouse's clients split it); a plan's statements one by one, as EXPLAIN takes one */
		size_t (*u)[2], nu = plan % COUNTS && !s->spec.ch ? sqlfmt_units(b->path, b->text, &u) : 0;
		SqlBatch *q = realloc(s->q.b, (nu + 1) * sizeof *q);
		if (!q) return -1;
		s->q.b = q, s->q.cap = nu + 1;   /* sql_split's own, after a :Connect to SQL Server */
		if (!(plan % COUNTS) || s->spec.ch) s->q.b[s->q.n++] = (SqlBatch){ .a = a, .z = z, .count = 1 };
		for (size_t i = 0; i < nu; i++)
			if (u[i][1] > a && u[i][0] < z) s->q.b[s->q.n++] = (SqlBatch){ .a = u[i][0] > a ? u[i][0] : a, .z = u[i][1] < z ? u[i][1] : z, .count = 1 };
	} else bad = sql_split(b->text, a, z, &s->q);
	if (bad < 0) return -1;
	if (bad) core_msg(E, "sql: line %ld: a GO line sqlcmd refuses (Syntax error near command 'GO')", bad);
	if (!s->q.n) {
		if (plan && !bad) core_msg(E, "sql: no statement here to explain");   /* Bombus passes over some (CREATE VIEW) */
		return bad ? -1 : 0;
	}
	s->plan = plan, s->k = 0;   /* plan kept for the run a :Declare prompt's answer starts */
	int all = z == text_len(b->text), p = kind(&s->spec) ? 0 : params(s, b);   /* only SQL Server has @variables */
	int oom = p < 0;
	if (all) z = text_len(b->text);   /* the prompt's Esc took an indent away, or typed a count's text again */
	s->text.n = 0, s->base = a;   /* the run's own copy (SqlSess.tla's Snapshot) */
	oom = oom || copy(&s->text, b->text, a, z);
	if (oom) { core_msg(E, "sql: out of memory"); s->q.n = 0; return -1; }
	if (p) return s->q.n = 0, 0;   /* sql_declare runs this text again */
	if (plan == SAME) {
		same_free(s->same), cq.n = 0;
		s->same = same_new(kind(&s->spec), text_new(s->old.s, s->old.n), text_new(s->text.s, s->text.n), s->decl.n ? s->decl.s : "");
		if (unlike(s->same ? same_ask(s->same, &cq) : -1)) return s->q.n = 0, -1;
		s->q.b[0].npre = 0, s->plan = 0, s->vs = KEYS;
	}
	if (plan >= COUNTS) {
		Str was = s->text;
		s->text = cq, cq = was, s->q.b[0].z = a + s->text.n;
		if (plan == PREVIEW) s->k = 1, core_msg(E, "sql: a preview: nothing is changed");
		else if (plan == SAME) s->keep = compared, core_msg(E, "sql: comparing (Ctrl-C cancels)");
		else s->keep = counted, s->tick = b->tick, core_msg(E, "sql: counting (Ctrl-C cancels)");   /* sent as gd's: the answer into raw */
	}
	return go(s);
}

/* the name at byte at of t, in the lexer's tokens (tsql.h): words, [..],
   "..", `..` and #t joined by dots (dbo.[a]]b], master..t), up to its last part;
   none in a comment or a string */
static int name_at(const Text *t, size_t at, size_t *a, size_t *z)
{
	TsqlRd r = { .t = t };
	size_t s = 0, e = 0, w = 0, n;   /* the name: from s, its last part's end w, its dots' e */
	int k, dot = 0;
	for (size_t p = 0;; p = n) {
		n = tsql_token(&r, p, &k);
		if (n > p && tsql_byte(&r, p) == '`') {   /* ClickHouse's other quotes */
			size_t j = n;
			while (tsql_byte(&r, j) >= 0 && tsql_byte(&r, j) != '`') j++;
			if (tsql_byte(&r, j) == '`') n = j + 1, k = TQ_IDENT;
		}
		int part = n > p && (k == TQ_WORD || k == TQ_IDENT || k == TQ_VAR), d = n > p && k == TQ_PUNCT && tsql_byte(&r, p) == '.';
		if (w > s && p == e && (d || (part && dot))) { e = n, dot = d, w = part ? n : w; continue; }
		if (w > s && at < e) return *a = s, *z = w, 1;
		if (n <= p || p > at) return 0;
		s = p, e = n, w = part ? n : p, dot = 0;
	}
}

/* s's run of template ms (SQL Server's), pg, ora, db2 or ch with \1 the text
   [a, z) of b, its quotes doubled: one batch, at a; the dialect known once
   idle has looked the connection up.  \2 and \3 the name's schema and
   object as literals, as Oracle's, Db2 for i's and ClickHouse's SQL reads
   them (capitals unless in "..", but ClickHouse's; the schema's default the session's), \4 the kind of it
   the explorer knows (askof).
   K's (gd 0): its errors' places are in the template, not Davy's text, and
   Enter on one says so (at); gd's: the name into defn, the results left as
   they are */
static char askof;   /* the folder (T V P F) of the object the next ask is for: a table and a routine may share a name; 0 not known */
static int ask(Sess *s, const Buf *b, size_t a, size_t z, const char *ms, const char *pg, const char *ora, const char *db2, const char *ch, int gd)
{
	char of[2] = { askof };
	askof = 0;
	if (idle(s, b)) return -1;
	const char *x = s->spec.pg ? pg : s->spec.ora ? ora : s->spec.db2 ? db2 : s->spec.ch ? ch : ms;
	int oom = 0, in = 0, dots = 0;   /* in: the quote the part is in, " or ` */
	Str v[3] = { 0 };
	char c, was = 0;
	if (gd) s->keep = opendef, s->defn[text_read(b->text, a, s->defn, z - a < NAME - 1 ? z - a : NAME - 1)] = 0;
	else s->k = 1;
	s->text.n = 0, s->base = a, s->plan = 0;
	for (size_t i = a; i < z && !oom; i++, was = c) {
		text_read(b->text, i, &c, 1);
		size_t n = 1 + (c == '\'');
		oom = str_add(&v[0], (char[]){ c, c }, n);
		if (c == '.' && !in) { str_free(&v[1]), v[1] = v[2], v[2] = (Str){ 0 }, dots++; continue; }
		if (c == (in ? in : c == '`' ? c : '"') && (!(in = in ? 0 : c) || was != c)) continue;   /* "" in ".." is a " */
		char u = in || s->spec.ch ? c : (char)toupper((unsigned char)c);
		oom = oom || str_add(&v[2], (char[]){ u, u }, n);
	}
	if (s->spec.ora && dots > 1) v[2].n = 0;   /* a schema's package's part: its resolver's (ORA_ID) */
	for (const char *p = x; *p && !oom; p++) {
		const Str *w = *p >= '\1' && *p <= '\3' ? &v[*p - '\1'] : NULL;
		oom = *p == '\4' ? str_addz(&s->text, of) : !w ? str_add(&s->text, p, 1) : *p == '\2' && !w->n ? str_addz(&s->text, s->spec.ora ? "SYS_CONTEXT('USERENV', 'CURRENT_SCHEMA')" : s->spec.ch ? "currentDatabase()" : "CURRENT SCHEMA")
			: str_addf(&s->text, *p == '\1' ? "%.*s" : "'%.*s'", (int)w->n, w->n ? w->s : "");
	}
	for (int i = 0; i < 3; i++) str_free(&v[i]);
	SqlBatch *q = oom ? NULL : realloc(s->q.b, sizeof *q);
	if (!q) return s->keep = NULL, core_msg(E, "sql: out of memory"), -1;
	s->q.b = q, s->q.cap = s->q.n = 1, *q = (SqlBatch){ .a = a, .z = a + s->text.n, .count = 1 };
	return go(s);
}

/* the name at the cursor (name_at) into [*a, *z), or a message saying
   what key wants one */
static int named_at(Editor *e, const char *what, size_t *a, size_t *z)
{
	if (name_at(e->buf->text, text_line_start(e->buf->text, e->win->line) + e->win->col, a, z)) return 0;
	return core_msg(e, "sql: %s the name under the cursor", what), -1;
}

/* Oracle's object of a name: the schema's own of that name (a materialized
   view before its table), else what DBMS_UTILITY's resolver finds, asked
   for each kind (tables, PL/SQL, sequences, triggers, types, indexes): it
   follows synonyms, but reads the "A" of "A"."T" as the login schema's
   object A before the schema A */
#define ORA_ID "FUNCTION id RETURN NUMBER IS s VARCHAR2(128); a VARCHAR2(128); b VARCHAR2(128); l VARCHAR2(128); t NUMBER; o NUMBER; " \
	"BEGIN s := \2; a := \3; SELECT MIN(object_id) KEEP (DENSE_RANK FIRST ORDER BY object_type) INTO o FROM all_objects WHERE owner = s AND object_name = a " \
	"AND object_type IN ('TABLE', 'VIEW', 'MATERIALIZED VIEW', 'PROCEDURE', 'FUNCTION', 'PACKAGE', 'SEQUENCE', 'TYPE'); IF o IS NOT NULL THEN RETURN o; END IF; " \
	"FOR c IN 0 .. 9 LOOP BEGIN DBMS_UTILITY.NAME_RESOLVE('\1', c, s, a, b, l, t, o); RETURN o; EXCEPTION WHEN OTHERS THEN NULL; END; END LOOP; RETURN NULL; END; "
/* K leaves it as the session's ACTION, so that the text of its queries is
   the same for every object and the server parses them once: 0.2 s, not 1.7
   to 3.9 (measured, 5 objects) */
#define ORA_IT "SYS_CONTEXT('USERENV', 'ACTION')"
#define ORA_REL "(SELECT owner, object_name FROM all_objects WHERE object_id = " ORA_IT " AND object_type IN ('TABLE', 'VIEW', 'MATERIALIZED VIEW'))"

/* Db2 for i's catalog (QSYS2, IBM's SQL reference): a table's or view's
   rows by its name, long or the system's; one routine's by its specific
   name (the explorer's), else its name; the object's kind, as DROP and
   GENERATE_SQL name it, and its own name, a table before a routine of the
   same name when the kind is not known */
#define D2T "TABLE_SCHEMA = \2 AND \3 IN (TABLE_NAME, SYSTEM_TABLE_NAME) AND '\4' IN ('', 'T', 'V')"
#define D2R "SPECIFIC_SCHEMA = \2 AND SPECIFIC_NAME = (SELECT SPECIFIC_NAME FROM QSYS2.SYSROUTINES WHERE ROUTINE_SCHEMA = \2 AND \3 IN (SPECIFIC_NAME, ROUTINE_NAME) AND '\4' IN ('', LEFT(ROUTINE_TYPE, 1)) " \
	"ORDER BY CASE SPECIFIC_NAME WHEN \3 THEN 0 ELSE 1 END FETCH FIRST 1 ROW ONLY)"
#define D2KIND "CASE TABLE_TYPE WHEN 'V' THEN 'VIEW' WHEN 'L' THEN 'VIEW' WHEN 'A' THEN 'ALIAS' ELSE 'TABLE' END AS KIND"
#define D2O "(SELECT " D2KIND ", TABLE_NAME AS NAME FROM QSYS2.SYSTABLES WHERE " D2T " UNION ALL SELECT ROUTINE_TYPE, SPECIFIC_NAME FROM QSYS2.SYSROUTINES WHERE " D2R ") AS X ORDER BY CASE WHEN KIND IN ('PROCEDURE', 'FUNCTION') THEN 1 ELSE 0 END FETCH FIRST 1 ROW ONLY"
/* x of each row in one text (a VARCHAR long enough: LISTAGG's own is 4000) */
#define D2LIST(x) "LISTAGG(CAST(" x " AS VARCHAR(16000)), ', ') WITHIN GROUP (ORDER BY ORDINAL_POSITION)"

/* ClickHouse's: a table's rows in its system tables; a name in ".." */
#define CHT " WHERE database = \2 AND table = \3"
#define CHQ(x) "'\"' || replaceAll(" x ", '\"', '\"\"') || '\"'"

/* K: the object the cursor is on (or the selection) described in the
   results, SSMS's Alt+F1 (sp_help); Postgres's psql's \d in sp_help's
   sets: the relation, its columns, indexes and constraints */
static int help(Editor *e, Sess *s)
{
	static const char *const ms = "exec sp_help N'\1'";
	static const char *const pg = "select n.nspname as \"Owner\", c.relname as \"Name\", case c.relkind when 'r' then 'table' when 'p' then 'partitioned table' when 'v' then 'view' when 'm' then 'materialized view' when 'f' then 'foreign table' when 'S' then 'sequence' when 'i' then 'index' else 'other' end as \"Type\" "
		"from pg_class c join pg_namespace n on n.oid = c.relnamespace where c.oid = '\1'::regclass;\n"
		"select a.attname as \"Column_name\", format_type(a.atttypid, a.atttypmod) as \"Type\", case when a.attnotnull then 'no' else 'yes' end as \"Nullable\", pg_get_expr(d.adbin, d.adrelid) as \"Default\" "
		"from pg_attribute a left join pg_attrdef d on d.adrelid = a.attrelid and d.adnum = a.attnum where a.attrelid = '\1'::regclass and a.attnum > 0 and not a.attisdropped order by a.attnum;\n"
		"select indexrelid::regclass as \"index_name\", pg_get_indexdef(indexrelid) as \"index_description\" from pg_index where indrelid = '\1'::regclass;\n"
		"select conname as \"constraint_name\", pg_get_constraintdef(oid) as \"constraint_keys\" from pg_constraint where conrelid = '\1'::regclass\n";
	static const char *const ora = "DECLARE " ORA_ID "BEGIN DBMS_APPLICATION_INFO.SET_ACTION(id); END;\n/\n"
		"SELECT owner, object_name, object_type, status, created, last_ddl_time FROM all_objects WHERE object_id = " ORA_IT ";\n"
		"SELECT column_name, data_type || CASE WHEN char_length > 0 THEN '(' || char_length || ')' WHEN data_type = 'NUMBER' AND data_precision > 0 THEN '(' || data_precision || ',' || data_scale || ')' END AS type, nullable, data_default "
		"FROM all_tab_columns WHERE (owner, table_name) = " ORA_REL " ORDER BY column_id;\n"
		"SELECT index_name, uniqueness, (SELECT LISTAGG(k.column_name, ', ') WITHIN GROUP (ORDER BY k.column_position) FROM all_ind_columns k WHERE k.index_owner = i.owner AND k.index_name = i.index_name) AS index_keys "
		"FROM all_indexes i WHERE (table_owner, table_name) = " ORA_REL " ORDER BY 1;\n"
		"SELECT constraint_name, DECODE(constraint_type, 'P', 'primary key', 'U', 'unique', 'R', 'foreign key', 'C', 'check', constraint_type) AS type, "
		"(SELECT LISTAGG(k.column_name, ', ') WITHIN GROUP (ORDER BY k.position) FROM all_cons_columns k WHERE k.owner = c.owner AND k.constraint_name = c.constraint_name) AS constraint_keys, "
		"(SELECT r.owner || '.' || r.table_name FROM all_constraints r WHERE r.owner = c.r_owner AND r.constraint_name = c.r_constraint_name) AS referenced, search_condition "
		"FROM all_constraints c WHERE (owner, table_name) = " ORA_REL " ORDER BY 2, 1;\n"
		"SELECT object_name, argument_name, in_out, data_type, defaulted FROM all_arguments WHERE object_id = " ORA_IT " ORDER BY subprogram_id, overload, sequence\n";
	static const char *const db2 = "SELECT TABLE_SCHEMA AS OBJECT_SCHEMA, TABLE_NAME AS OBJECT_NAME, " D2KIND ", TABLE_OWNER AS OWNER, LAST_ALTERED_TIMESTAMP AS ALTERED FROM QSYS2.SYSTABLES WHERE " D2T
		" UNION ALL SELECT ROUTINE_SCHEMA, ROUTINE_NAME, ROUTINE_TYPE, ROUTINE_DEFINER, ROUTINE_CREATED FROM QSYS2.SYSROUTINES WHERE " D2R ";\n"
		"SELECT COLUMN_NAME, " D2TYPE " AS TYPE, IS_NULLABLE, COLUMN_DEFAULT, COLUMN_TEXT FROM QSYS2.SYSCOLUMNS WHERE " D2T " ORDER BY ORDINAL_POSITION;\n"
		"SELECT INDEX_SCHEMA, INDEX_NAME, IS_UNIQUE, (SELECT " D2LIST("K.COLUMN_NAME || CASE K.ORDERING WHEN 'D' THEN ' DESC' ELSE '' END") " FROM QSYS2.SYSKEYS K WHERE K.INDEX_SCHEMA = I.INDEX_SCHEMA AND K.INDEX_NAME = I.INDEX_NAME) AS INDEX_KEYS "
		"FROM QSYS2.SYSINDEXES I WHERE " D2T " ORDER BY 1, 2;\n"
		"SELECT CONSTRAINT_NAME, CONSTRAINT_TYPE, (SELECT " D2LIST("K.COLUMN_NAME") " FROM QSYS2.SYSKEYCST K WHERE K.CONSTRAINT_SCHEMA = C.CONSTRAINT_SCHEMA AND K.CONSTRAINT_NAME = C.CONSTRAINT_NAME) AS CONSTRAINT_KEYS, "
		"(SELECT U.TABLE_SCHEMA || '.' || U.TABLE_NAME FROM QSYS2.SYSREFCST R JOIN QSYS2.SYSCST U ON U.CONSTRAINT_SCHEMA = R.UNIQUE_CONSTRAINT_SCHEMA AND U.CONSTRAINT_NAME = R.UNIQUE_CONSTRAINT_NAME "
		"WHERE R.CONSTRAINT_SCHEMA = C.CONSTRAINT_SCHEMA AND R.CONSTRAINT_NAME = C.CONSTRAINT_NAME) AS REFERENCED, "
		"(SELECT CAST(H.CHECK_CLAUSE AS VARCHAR(2000)) FROM QSYS2.SYSCHKCST H WHERE H.CONSTRAINT_SCHEMA = C.CONSTRAINT_SCHEMA AND H.CONSTRAINT_NAME = C.CONSTRAINT_NAME) AS CHECK_CLAUSE "
		"FROM QSYS2.SYSCST C WHERE " D2T " ORDER BY 2, 1;\n"
		"SELECT PARAMETER_NAME, PARAMETER_MODE, " D2TYPE " AS TYPE FROM QSYS2.SYSPARMS WHERE " D2R " ORDER BY ORDINAL_POSITION\n";
	/* its engine's words, then what the name is besides: a function, a setting (sets without rows are not shown) */
	static const char *const ch = "SELECT database, name, engine_full AS engine, total_rows AS rows, formatReadableSize(total_bytes) AS size, active_parts AS parts, comment FROM system.tables WHERE database = \2 AND name = \3;\n"
		"SELECT name, type, trim(default_kind || ' ' || default_expression) AS default, compression_codec AS codec, is_in_partition_key AS partition_key, is_in_sorting_key AS sorting_key, "
		"formatReadableSize(data_compressed_bytes) AS compressed, formatReadableSize(data_uncompressed_bytes) AS uncompressed, comment FROM system.columns" CHT " ORDER BY position;\n"
		"SELECT name AS index_name, type_full AS type, expr, granularity FROM system.data_skipping_indices" CHT " ORDER BY name;\n"
		"SELECT name AS projection_name, type, query FROM system.projections" CHT " ORDER BY name;\n"
		"SELECT name AS function_name, syntax, trim(BOTH '\\n' FROM description) AS description, returned_value, alias_to FROM system.functions WHERE name = \3 OR (case_insensitive AND lower(name) = lower(\3));\n"
		"SELECT name AS setting_name, value, default, type, description FROM system.settings WHERE name = \3\n";
	Buf *b = e->buf;
	size_t a, z;
	char c;
	if (e->ks.visual) {   /* V's line without its line break */
		core_visual(e, &a, &z);
		while (a < z && text_read(b->text, a, &c, 1) && isspace((unsigned char)c)) a++;
		while (z > a && text_read(b->text, z - 1, &c, 1) && isspace((unsigned char)c)) z--;
	} else if (named_at(e, "K describes", &a, &z)) return -1;
	return ask(s, b, a, z, ms, pg, ora, db2, ch, 0);
}

/* each script's first column, the object's database or search path */
#define MSB "select quotename(db_name()) as b, "
#define PGB "select quote_literal(current_setting('search_path')) as b, "
/* the columns INSERT and UPDATE set: not identity or computed (generated) */
#define MSIN "from sys.columns where object_id = object_id(N'\1') and is_identity = 0 and is_computed = 0"
#define PGIN "from pg_attribute where attrelid = to_regclass('\1') and attnum > 0 and not attisdropped and attgenerated = '' and attidentity <> 'a'"
/* a PostgreSQL routine's oid by its name with its arguments' types (the
   explorer's, oidvectortypes) or without (a name in a query), a relation's
   by its name (no relation's ends in a parenthesis, quoted or not): only
   the function that fits is called, as before 16 each raises on text it
   cannot parse, and the planner calls a qual's to_regclass for its
   estimate though coalesce would not reach it (measured, 13 and 15) */
#define PGFN "(case when right('\1', 1) = ')' then to_regprocedure('\1') else to_regproc('\1') end)"
#define PGREL "(case when right('\1', 1) <> ')' then to_regclass('\1') end)"

#define ORAB "SELECT '\"' || SYS_CONTEXT('USERENV', 'CURRENT_SCHEMA') || '\"' AS b, "
/* a table's columns: named, those INSERT and UPDATE set, their places, both */
#define ORACOLS "WITH " ORA_ID "FUNCTION cols(p NUMBER) RETURN CLOB IS x CLOB; i NUMBER := id; BEGIN FOR r IN (SELECT column_name AS n, '<' || column_name || ', ' || data_type || ',>' AS v FROM all_tab_cols " \
	"WHERE (owner, table_name) = (SELECT owner, object_name FROM all_objects WHERE object_id = i) AND hidden_column = 'NO' AND (p = 0 OR (virtual_column = 'NO' AND identity_column = 'NO')) ORDER BY column_id) " \
	"LOOP x := x || CASE WHEN x IS NOT NULL THEN ', ' END || CASE WHEN p <> 2 THEN '\"' || r.n || '\"' END || CASE p WHEN 3 THEN ' = ' END || CASE WHEN p > 1 THEN r.v END; END LOOP; RETURN x; END; " ORAB

#define D2Q(x) "'\"' || REPLACE(" x ", '\"', '\"\"') || '\"'"
#define D2COL D2Q("COLUMN_NAME")
#define D2B "SELECT " D2Q("CURRENT SCHEMA") " AS B, "
#define D2VAL "'<' || COLUMN_NAME || ', ' || DATA_TYPE || ',>'"
/* the columns INSERT and UPDATE set: with a default or none, not generated */
#define D2IN " FROM QSYS2.SYSCOLUMNS WHERE " D2T " AND HAS_DEFAULT IN ('N', 'Y')"

/* ClickHouse's: x of each column in one text, in its order; those INSERT sets */
#define CHB "SELECT " CHQ("currentDatabase()") " AS b, "
#define CHLIST(x) "arrayStringConcat(arrayMap(t -> t.2, arraySort(groupArray((position, " x ")))), ', ')"
#define CHVAL "'<' || name || ', ' || type || ',>'"
#define CHIN " AS d FROM system.columns" CHT " AND default_kind NOT IN ('MATERIALIZED', 'ALIAS') HAVING count() > 0"

/* gd's query and the explorer's scripts (SSMS's Script As, its s menu),
   each its name, then SQL Server's, PostgreSQL's, Oracle's, Db2 for i's and ClickHouse's (ask): the object's
   database or search path, then its text (opendef), \1 its name */
static const char *const scr[][6] = {
	{ "CREATE OR ALTER", MSB "object_definition(object_id(N'\1')) as d",
		PGB "coalesce(pg_get_functiondef(" PGFN "), (select 'CREATE OR REPLACE VIEW ' || c.relnamespace::regnamespace || '.' || quote_ident(c.relname) || E' AS\\n' || pg_get_viewdef(c.oid, true) "
		"from pg_class c where c.oid = " PGREL " and c.relkind = 'v')) as d",
		"WITH " ORA_ID "FUNCTION ddl RETURN CLOB IS s VARCHAR2(128); a VARCHAR2(128); t VARCHAR2(128); i NUMBER := id; "
		"BEGIN SELECT owner, object_name, REPLACE(REPLACE(object_type, ' BODY'), ' ', '_') INTO s, a, t FROM all_objects WHERE object_id = i; "
		"DBMS_METADATA.SET_TRANSFORM_PARAM(DBMS_METADATA.SESSION_TRANSFORM, 'SQLTERMINATOR', TRUE); RETURN DBMS_METADATA.GET_DDL(t, a, s); EXCEPTION WHEN NO_DATA_FOUND THEN RETURN NULL; END; "
		ORAB "ddl AS d FROM dual",
		/* the text in the job's own file, a line a row (opendef) */
		"BEGIN DECLARE T VARCHAR(10); DECLARE N VARCHAR(128); SELECT KIND, NAME INTO T, N FROM " D2O "; "
		"IF T IS NULL THEN SIGNAL SQLSTATE '42704' SET MESSAGE_TEXT = 'no definition of \1'; END IF; "
		"CALL QSYS2.GENERATE_SQL(DATABASE_OBJECT_NAME => N, DATABASE_OBJECT_LIBRARY_NAME => \2, DATABASE_OBJECT_TYPE => T, CREATE_OR_REPLACE_OPTION => '1', HEADER_OPTION => '0'); END;\n"
		D2B "RTRIM(SRCDTA) AS D FROM QTEMP.Q_GENSQL ORDER BY SRCSEQ",
		CHB "d FROM (SELECT replaceRegexpOne(formatQuery(create_table_query), '^CREATE VIEW', 'CREATE OR REPLACE VIEW') || ';' AS d FROM system.tables WHERE database = \2 AND name = \3 AND create_table_query <> '' "
		"UNION ALL SELECT replaceRegexpOne(formatQuery(create_query), '^CREATE FUNCTION', 'CREATE OR REPLACE FUNCTION') || ';' FROM system.functions WHERE name = \3 AND create_query <> '') LIMIT 1" },
	{ "SELECT", MSB "'SELECT ' + string_agg(cast(quotename(name) as nvarchar(max)), ', ') within group (order by column_id) + char(10) + '  FROM \1;' as d from sys.columns where object_id = object_id(N'\1')",
		PGB "'SELECT ' || string_agg(quote_ident(attname), ', ' order by attnum) || chr(10) || '  FROM \1;' as d from pg_attribute where attrelid = to_regclass('\1') and attnum > 0 and not attisdropped",
		ORACOLS "'SELECT ' || cols(0) || CHR(10) || '  FROM \1;' AS d FROM dual",
		D2B "'SELECT ' || " D2LIST(D2COL) " || '\n  FROM \1;' AS D FROM QSYS2.SYSCOLUMNS WHERE " D2T,
		CHB "'SELECT ' || " CHLIST(CHQ("name")) " || '\\n  FROM \1;' AS d FROM system.columns" CHT " HAVING count() > 0" },
	{ "INSERT", MSB "'INSERT INTO \1 (' + string_agg(cast(quotename(name) as nvarchar(max)), ', ') within group (order by column_id) + ')' + char(10) + 'VALUES (' + string_agg(cast('<' + name + ', ' + type_name(user_type_id) + ',>' as nvarchar(max)), ', ') within group (order by column_id) + ');' as d "
		MSIN,
		PGB "'INSERT INTO \1 (' || string_agg(quote_ident(attname), ', ' order by attnum) || ')' || chr(10) || 'VALUES (' || string_agg('<' || attname || ', ' || format_type(atttypid, atttypmod) || ',>', ', ' order by attnum) || ');' as d "
		PGIN,
		ORACOLS "'INSERT INTO \1 (' || cols(1) || ')' || CHR(10) || 'VALUES (' || cols(2) || ');' AS d FROM dual WHERE cols(1) IS NOT NULL",
		D2B "'INSERT INTO \1 (' || " D2LIST(D2COL) " || ')\nVALUES (' || " D2LIST(D2VAL) " || ');' AS D" D2IN,
		CHB "'INSERT INTO \1 (' || " CHLIST(CHQ("name")) " || ')\\nVALUES (' || " CHLIST(CHVAL) " || ');'" CHIN },
	{ "UPDATE", MSB "'UPDATE \1' + char(10) + '   SET ' + string_agg(cast(quotename(name) + ' = <' + name + ', ' + type_name(user_type_id) + ',>' as nvarchar(max)), ', ') within group (order by column_id) + char(10) + ' WHERE <Search Conditions,,>;' as d "
		MSIN,
		PGB "'UPDATE \1' || chr(10) || '   SET ' || string_agg(quote_ident(attname) || ' = <' || attname || ', ' || format_type(atttypid, atttypmod) || ',>', ', ' order by attnum) || chr(10) || ' WHERE <Search Conditions,,>;' as d "
		PGIN,
		ORACOLS "'UPDATE \1' || CHR(10) || '   SET ' || cols(3) || CHR(10) || ' WHERE <Search Conditions,,>;' AS d FROM dual WHERE cols(1) IS NOT NULL",
		D2B "'UPDATE \1\n   SET ' || " D2LIST(D2COL " || ' = ' || " D2VAL) " || '\n WHERE <Search Conditions,,>;' AS D" D2IN,
		CHB "'ALTER TABLE \1\\n  UPDATE ' || " CHLIST(CHQ("name") " || ' = ' || " CHVAL) " || '\\n WHERE <Search Conditions,,>;'" CHIN },
	{ "DELETE", MSB "'DELETE FROM \1' + char(10) + '      WHERE <Search Conditions,,>;' as d", PGB "'DELETE FROM \1' || chr(10) || '      WHERE <Search Conditions,,>;' as d",
		ORAB "'DELETE FROM \1' || CHR(10) || '      WHERE <Search Conditions,,>;' AS d FROM dual",
		D2B "'DELETE FROM \1\n      WHERE <Search Conditions,,>;' AS D FROM SYSIBM.SYSDUMMY1",
		CHB "'DELETE FROM \1\\n      WHERE <Search Conditions,,>;' AS d" },
	{ "EXECUTE", MSB "'EXECUTE \1' + isnull(' ' + string_agg(cast(name + ' = NULL' as nvarchar(max)), ', ') within group (order by parameter_id), '') + ';' as d from sys.parameters where object_id = object_id(N'\1')",
		PGB "format('CALL %I.%I(%s);', nspname, proname, (select string_agg('NULL', ', ') from generate_series(1, coalesce(array_length(proallargtypes, 1), pronargs)))) as d "
		"from pg_proc p join pg_namespace n on n.oid = p.pronamespace where p.oid = " PGFN,
		"WITH " ORA_ID "FUNCTION args RETURN CLOB IS x CLOB; i NUMBER := id; BEGIN FOR r IN (SELECT '\"' || argument_name || '\" => ' || CASE in_out WHEN 'IN' THEN 'NULL' ELSE '<' || argument_name || ', ' || data_type || ',>' END AS v FROM all_arguments "
		"WHERE object_id = i AND data_level = 0 AND argument_name IS NOT NULL ORDER BY position) LOOP x := x || CASE WHEN x IS NOT NULL THEN ', ' END || r.v; END LOOP; RETURN x; END; "
		ORAB "CASE WHEN object_type = 'FUNCTION' AND NVL(INSTR(args, '=> <'), 0) = 0 THEN 'SELECT \1(' || args || ') FROM dual;' ELSE 'BEGIN' || CHR(10) || '  ' || CASE object_type WHEN 'FUNCTION' THEN '<Result,,> := ' END || '\1(' || args || ');' || CHR(10) || 'END;' || CHR(10) || '/' END AS d FROM all_objects WHERE object_id = (SELECT id FROM dual)",
		D2B "CASE WHEN ROUTINE_TYPE = 'PROCEDURE' THEN 'CALL ' WHEN FUNCTION_TYPE = 'T' THEN 'SELECT * FROM TABLE(' ELSE 'VALUES ' END || " D2Q("ROUTINE_SCHEMA") " || '.' || " D2Q("ROUTINE_NAME") " || '(' || COALESCE((SELECT "
		D2LIST("COALESCE(" D2Q("PARAMETER_NAME") " || ' => ', '') || CASE PARAMETER_MODE WHEN 'IN' THEN 'NULL' ELSE '<' || COALESCE(PARAMETER_NAME, '') || ', ' || DATA_TYPE || ',>' END")
		" FROM QSYS2.SYSPARMS P WHERE P.SPECIFIC_SCHEMA = R.SPECIFIC_SCHEMA AND P.SPECIFIC_NAME = R.SPECIFIC_NAME AND COALESCE(ROW_TYPE, 'P') = 'P'), '') || CASE FUNCTION_TYPE WHEN 'T' THEN ')) AS T;' ELSE ');' END AS D FROM QSYS2.SYSROUTINES R WHERE " D2R, NULL },
	{ "DROP", MSB "'DROP ' + case type when 'U' then 'TABLE' when 'V' then 'VIEW' when 'P' then 'PROCEDURE' else 'FUNCTION' end + ' \1;' as d from sys.objects where object_id = object_id(N'\1')",
		PGB "'DROP ' || coalesce((select case prokind when 'p' then 'PROCEDURE' else 'FUNCTION' end from pg_proc where oid = " PGFN "), (select case relkind when 'v' then 'VIEW' when 'm' then 'MATERIALIZED VIEW' else 'TABLE' end from pg_class where oid = " PGREL ")) || ' \1;' as d",
		"WITH " ORA_ID ORAB "'DROP ' || object_type || ' \1;' AS d FROM all_objects WHERE object_id = (SELECT id FROM dual)",
		D2B "'DROP ' || CASE WHEN KIND IN ('PROCEDURE', 'FUNCTION') THEN 'SPECIFIC ' ELSE '' END || KIND || ' \1;' AS D FROM " D2O,
		CHB "'DROP ' || multiIf(engine = 'Dictionary', 'DICTIONARY', endsWith(engine, 'View'), 'VIEW', 'TABLE') || ' \1;' AS d FROM system.tables WHERE database = \2 AND name = \3" },
};

int sql_def(Editor *e)
{
	E = e;
	Buf *b = e->buf;
	if (xbuf && b->nr == xbuf) return xact(e, 'g');
	if (!is_sql(b)) return 0;
	Sess *s = sess(b->nr, 1);
	size_t a, z;
	if (!s) return core_msg(e, "sql: out of memory"), 1;
	if (!named_at(e, "gd opens the definition of", &a, &z)) ask(s, b, a, z, scr[0][1], scr[0][2], scr[0][3], scr[0][4], scr[0][5], 1);
	return 1;
}

/* the first token at or after p that is not a blank or a comment: its
   start, its end into *e, its kind into *k */
static size_t token(TsqlRd *r, size_t p, size_t *e, int *k)
{
	while ((*e = tsql_token(r, p, k)) > p && (*k == TQ_SPACE || *k == TQ_COMMENT)) p = *e;
	return p;
}

/* the file a definition of name goes to, in full's folder (NULL: the
   current one): [a b].[c] as a b.c.sql, a file's name */
static void defpath(char path[PATH_MAX], const char *full, const char *name)
{
	const char *x = NULL;
	for (const char *c = full ? full : ""; *c; c++) if (*c == '/' || *c == '\\') x = c;
	int m = snprintf(path, PATH_MAX, "%.*s/", x ? (int)(x - full) : 1, x ? full : ".");
	for (const char *p = name; *p && m < PATH_MAX - 5; p++)
		if (!strchr("[]\"", *p)) path[m++] = strchr("/\\:*?<>|", *p) ? '_' : *p;
	snprintf(path + m, PATH_MAX - (size_t)m, ".sql");
}

/* gd's answer, in raw (its database or search path, then its
   definition): the definition in a buffer of its own beside the query,
   named for the object, on the query's connection and, as SSMS's Modify,
   that place first and CREATE OR ALTER (Postgres's own text is CREATE OR
   REPLACE already, the view's schema named) */
/* no answer for the explorer's gd or script: the buffer that waited for
   it, holding the name, goes, so the next try opens it anew (xopen) */
static void nodef(Sess *s)
{
	if (!s->into || !core_buf_find(E, s->nr)) return;
	long me = 1, k;
	for (Win *w = E->wins; w != E->win; w = w->next) me++;
	/* each window it took shows again what it showed (CTRL-^); :bd closes
	   one opened for it (into 2) */
	while (s->into == 1 && (k = core_buf_shown(E, s->nr)) && !core_win_goto(E, 'w', k) && E->win->alt && !core_buf_alt(E)) ;
	core_win_goto(E, 'w', me), core_buf_delete(E, s->nr, 1), hang(s);   /* its connection with it (in end(): no second) */
}

static void opendef(Sess *s)
{
	Str *o = &s->raw, w = { 0 };
	char *v = failure(o), *z, *h = NULL, *d = NULL, *x = NULL;
	if (v) { if ((z = strstr(v, " (at character "))) *z = 0; core_msg(E, "sql: %s", v); nodef(s); return; }
	o->n = net_plain(o->s, o->n);
	for (char *p = o->s, *n; (!v || s->spec.db2) && (n = memchr(p, '\n', o->n - (size_t)(p - o->s))); p = n + 1)   /* Db2 for i's a row a line: joined */
		if ((z = memchr(p, '\t', (size_t)(n - p))) && (h || !(h = p))) {
			if (v) *x++ = '\n';
			else d = p, x = v = z + 1, *z = 0;
			memmove(x, z + 1, (size_t)(n - z - 1)), *(x += n - z - 1) = 0;
		}
	if (!v || !strcmp(v, "NULL")) { core_msg(E, "sql: no definition of %s on %s", s->defn, s->spec.name); nodef(s); return; }
	size_t n = net_unesc(v, strlen(v)), k = 0;
	d[net_unesc(d, strlen(d))] = 0;
	for (size_t i = 0; i < n; i++) if (v[i] != '\r' || i + 1 == n || v[i + 1] != '\n') v[k++] = v[i];   /* the server's CRLF: lines as files load them */
	if (!k || v[k - 1] != '\n') v[k++] = '\n';
	Buf *q = core_buf_find(E, s->nr), *into = s->into ? q : NULL;
	char path[PATH_MAX];
	struct stat st;
	if (s->into && !q) return;   /* its buffer gone meanwhile */
	if (!s->into) {
		defpath(path, q ? q->full : NULL, s->defn);
		int there = core_buf_path(E, path) || !stat(path, &st);
		if (core_edit_file(E, path, 0)) return;
		if (there) { core_msg(E, "sql: %s is there already: opened, not replaced", path); return; }
		into = E->buf;
	}
	Text *t = text_new(v, k);
	TsqlRd r = { .t = t };
	size_t e = 0, p = 0;
	int k1 = 0;
	if (t) p = token(&r, 0, &e, &k1);
	int alter = !kind(&s->spec) && k1 == TQ_WORD && e - p == 6 && !strncasecmp(v + p, "create", 6);   /* SQL Server keeps OR ALTER as blanks */
	/* where it came from: SQL Server's database, PostgreSQL's search path (a
	   view's or BEGIN ATOMIC body names its tables as the query's session saw
	   them); set_config takes any path back, SET none that is empty */
	int oom = !t || str_addf(&w, s->spec.pg ? "SELECT set_config('search_path', %s, false);\n" : s->spec.ora ? "ALTER SESSION SET CURRENT_SCHEMA = %s;\n" : s->spec.db2 ? "SET CURRENT SCHEMA = %s;\n" : s->spec.ch ? "USE %s;\n" : "USE %s\nGO\n", d) || str_add(&w, v, e) || (alter && str_add(&w, " OR ALTER", 9)) || str_add(&w, v + e, k - e);
	if (!oom) core_buf_fill(E, into, w.s, w.n, 0);
	text_free(t), str_free(&w);
	if (oom) { core_msg(E, "sql: out of memory"); return; }
	Sess *ns = s->into ? NULL : sess(E->buf->nr, 1);   /* the explorer's is on its connection already */
	if (ns) ns->spec = s->spec;
	if (ns && dialect(&s->spec)) lsp_restart(E->buf->lsp);   /* checked in its dialect */
	core_msg(E, "sql: %s from %s (:w writes it, F5 runs it)", s->defn, s->spec.name);
}

/* F5's query (the selection, or the whole buffer; in the results their
   query's, as SSMS) run with plan (-1: SPC L's).  0 not a SQL buffer, 1 taken */
static int f5(Editor *e, Sess *s, int plan)
{
	Buf *qb = s ? core_buf_find(e, s->nr) : e->buf;
	if (!qb || !is_sql(qb)) return 0;
	if (!s && !(s = sess(e->buf->nr, 1))) return core_msg(e, "sql: out of memory"), 1;
	size_t a = 0, z = text_len(qb->text);
	if (e->ks.visual == 22 && qb == e->buf) return core_msg(e, "sql: select with v or V, not a Ctrl-V block"), 1;
	if (e->ks.visual && qb == e->buf) core_visual(e, &a, &z);   /* the selection */
	run(s, a, z, plan < 0 ? 2 * s->act : plan);
	return 1;
}

static int xtoggle(Editor *e), xkeyed(Editor *e, int key), xstop(void), xopen(Editor *e, long i, const char *path, const char *text), xon(void);
static void xcompare(Editor *e);
static long xat(int id);
static void xask(size_t i, int keyed), xshow(void);

int sql_key(Editor *e, int key)
{
	W = NULL, *pickfor = 0;
	if (key == KEY_F8) {   /* from any mode, ended as Esc ends it: SSMS's F8 lands ready to move */
		E = e;
		while (e->mode != MODE_NORMAL || e->ks.visual) keys_feed(e, KEY_ESC, 0);   /* twice after Insert's CTRL-R */
		return xtoggle(e), 1;
	}
	if (key == KEY_F5 && xbuf && e->buf->nr == xbuf && e->ks.visual) return E = e, xcompare(e), 1;
	if (xbuf && e->buf->nr == xbuf && e->mode == MODE_NORMAL && !e->ks.visual && !e->ks.pending) {
		E = e;
		if (key == 'l' || key == 'h' || key == 'R') return xkeyed(e, key);
		if (key == 14) return xopen(e, xat(xon()), NULL, ""), 1;   /* Ctrl-N: SSMS's New Query */
		if (key == 'K' || key == KEY_ENTER || key == 's') return xact(e, key);
		if ((key == KEY_CTRL_C || key == KEY_BREAK) && xstop()) return 1;   /* else Vim's */
	}
	if (key != KEY_F5 && key != KEY_BREAK && key != KEY_CTRL_C && key != KEY_ENTER && key != 'K') return 0;
	E = e;
	Sess *s = sess(e->buf->nr, 0);
	if (key == 'K') return e->mode == MODE_NORMAL && is_sql(e->buf) && ((s = s ? s : sess(e->buf->nr, 1)) ? help(e, s) : core_msg(e, "sql: out of memory"), 1);
	if (key == KEY_ENTER) return s && s->res == e->buf->nr && e->mode == MODE_NORMAL && !e->ks.pending && (whole(s) || at(s));   /* as make_key */
	if (key != KEY_F5) {
		/* Ctrl-C cancels as Alt+Break, which a terminal cannot send (Davy,
		   2026-11-24); with no run to cancel it stays Vim's */
		if (!s || !s->q.n || s->cancel) return s && key == KEY_BREAK;
		s->bad = 2;
		if (db_state(&s->db) != DB_BUSY || db_cancel(&s->db)) drop(s);   /* logging in: the connection goes */
		else {   /* the run stays busy until the server answers (SqlSess.tla's Break and Ack) */
			s->cancel = 1;
			follow(&s->kill, db_kill(&s->db), 1, wake, s);
			follow(&s->fd, db_net(&s->db), db_pending(&s->db), wake, s);
		}
		putz(s, "Query was cancelled by user.\n");   /* SSMS's line, at once */
		return 1;
	}
	return f5(e, s, -1);
}

int sql_plan(Editor *e, int actual)
{
	E = e;
	Sess *s = sess(e->buf->nr, 0);
	if (!actual) return f5(e, s, 1) ? 0 : (core_msg(e, "sql: not a SQL buffer"), -1);
	if (!s && is_sql(e->buf) && !(s = sess(e->buf->nr, 1))) return core_msg(e, "sql: out of memory"), -1;
	if (!s) return core_msg(e, "sql: not a SQL buffer"), -1;
	s->act = !s->act;
	if (!s->spec.name[0]) lookup("", core_buf_find(e, s->nr)->full, &s->spec, NULL);   /* the dialect: what F5 brings */
	core_msg(e, !s->act ? "sql: F5 brings no plan" : s->spec.ch ? "sql: F5 brings a SELECT's EXPLAIN ANALYZE (SPC L again: the rows)" : s->spec.pg ? "sql: F5 brings the actual plan, its changes rolled back (SPC L again: the rows)" : "sql: F5 brings the actual plan too (SPC L again: no more)");
	return 0;
}

/* s holds a transaction Davy opened: not a Postgres plan's own BEGIN,
   nor a comparison's (its sessions are the comparison's: :Disconnect, :q
   and the next :Compare end them, as the README says) */
static int txn(const Sess *s) { return !s->cmp && db_txn(&s->db) && !(s->spec.pg && (s->on == 1 || s->on == -1)); }

/* s's transaction kept: SSMS asks before a query window's goes; Vim's E37 refuses */
static int held(const Sess *s) { return s && txn(s) ? core_msg(E, "sql: a transaction is open: COMMIT or ROLLBACK it first"), 1 : 0; }

/* Buf.eol of a query: its row counts, until its text changes */
static int notes(const Buf *b, size_t l, const VirtText **v)
{
	static VirtText x[16];
	const Sess *s = sess(b->nr, 0);
	const FlowNote *f = s ? (const FlowNote *)s->note.s : NULL;
	int n = 0;
	for (size_t i = 0; f && b->tick == s->tick && i < s->note.n / sizeof *f && n < 16; i++) if (f[i].line == l) x[n++] = (VirtText){ f[i].s, f[i].face };
	*v = x;
	return n;
}

/* the row counts' answer, in raw */
static void counted(Sess *s)
{
	Buf *b = core_buf_find(E, s->nr);
	s->note.n = 0;
	if (!b) return;
	if (b->tick != s->tick) { core_msg(E, "sql: the text changed while the server counted: nothing shown"); return; }
	if (flow_notes(b->text, &s->step, *s->why, s->raw.s, s->raw.n, &s->note)) { core_msg(E, "sql: out of memory"); return; }
	const char *v = failure(&s->raw);
	b->eol = notes, core_changed = 1;
	core_msg(E, s->bad > 1 ? "sql: counting cancelled" : v ? "sql: %s" : *s->why ? "sql: %s (SPC m r: every row)" : "sql: rows after each step (SPC m r takes them away)", v ? v : s->why);
}

/* the next step of a comparison: both queries on the made-up databases, or on the data there is */
static int versus(Sess *s, int vs)
{
	int n = vs == OWN ? 1 : SAME_DBS, bad = 0;
	SqlBatch *q = realloc(s->q.b, (size_t)n * sizeof *q);
	if (!q) return -1;
	s->q.b = q, s->q.cap = (size_t)n, s->text.n = 0, s->base = 0, s->vs = vs;
	for (int i = 0; i < n && !bad; i++) {
		size_t a = s->text.n;
		bad = same_db(s->same, vs == OWN ? -1 : i, &s->text);
		q[i] = (SqlBatch){ .a = a, .z = s->text.n, .count = 1, .npre = s->decl.n };
	}
	if (bad) return -1;
	s->q.n = (size_t)n, s->keep = compared;
	return go(s), 0;
}

/* a comparison's answer, in raw: the next step, or what it found */
static void compared(Sess *s)
{
	Str o = { 0 };
	char most[120] = "", lost[40] = "";
	int r = s->bad > 1 ? 0 : s->vs == KEYS ? 0 : same_judge(s->same, &s->raw, &o, &s->ran, &s->some), none = !r && s->vs != KEYS && !s->ran;
	if (s->vs == MADE && s->bad <= 1) s->made = s->ran, s->gave = s->some;
	if (s->made && s->made < SAME_DBS) snprintf(lost, sizeof lost, ", %d more an error", SAME_DBS - s->made);
	if (s->made) snprintf(most, sizeof most, "no difference in %d made-up databases (%d gave rows%s)", s->made, s->gave, lost);
	const char *v = s->bad > 1 ? "cancelled" : s->vs == KEYS || none || s->fd < 0 ? failure(&s->raw) : NULL;
	if (r > 0) {
		s->k = 1;
		if (!show(s, 1)) {
			clear(s), put(s, o.s, o.n);
			snprintf(s->status, sizeof s->status, "\xe2\x9c\x97 Not the same query \xc2\xb7 %s", s->vs == OWN ? "on your own data" : "on a made-up database, above");
			core_msg(E, "sql: not the same: %s", s->vs == OWN ? "the rows below are in one of the two only" : "a made-up database below shows it");
		}
	} else if (r < 0) core_msg(E, "sql: out of memory");
	else if (v) core_msg(E, "sql: %s%s%s", most, *most ? "; your own data: " : "", v);
	else if (s->vs == OWN) core_msg(E, "sql: %s%s your own data (no proof)", *most ? most : "no difference", *most ? ", none on" : " on");
	else {
		int t = s->vs == KEYS ? same_tables(s->same, &s->raw) : 0;
		if (unlike(t)) {}
		else if (versus(s, t ? MADE : OWN)) core_msg(E, "sql: out of memory");
		else if (s->keep) core_msg(E, "sql: %s%scomparing on %s (Ctrl-C cancels)", most, *most ? "; " : "", t ? "made-up databases" : "your own data");
	}
	str_free(&o), core_changed = 1;
	if (!s->keep) same_free(s->same), s->same = NULL;
}

/* the two statements to compare: the selection's, else the one under the
   cursor, at [*a, *z), and before it was changed: its file's of the same
   number.  The first into s->old.  0 ok, -1 msg set. */
static int pair(Sess *s, Buf *b, size_t *a, size_t *z)
{
	int lines = E->ks.visual;
	size_t (*u)[2], x = *a, y = *z, i = 0, no, sel = 0;
	if (lines) core_visual(E, &x, &y), keys_feed(E, KEY_ESC, 0);
	size_t n = sqlfmt_units(b->path, b->text, &u);
	s->old.n = 0;
	if (lines) {
		for (size_t j = 0; j < n; j++) if (u[j][1] > x && u[j][0] < y && !sel++) i = j;
		if (sel != 2) return core_msg(E, "sql: select two statements to compare"), -1;
		*a = u[i + 1][0], *z = u[i + 1][1];
		return copy(&s->old, b->text, u[i][0], u[i][1]) ? core_msg(E, "sql: out of memory"), -1 : 0;
	}
	while (i < n && u[i][0] != x) i++;
	int dos;
	FileId id;
	Text *t = file_text(b->full, &dos, &no, &id);
	if (!t) return core_msg(E, "sql: the saved file cannot be read"), -1;
	size_t m = sqlfmt_units(b->path, t, &u);
	int bad = m == n && copy(&s->old, t, u[i][0], u[i][1]);
	text_free(t);
	if (bad) return core_msg(E, "sql: out of memory"), -1;
	if (m != n) return core_msg(E, "sql: the saved file has %zu statements, this one %zu: select the two to compare", m, n), -1;
	return 0;
}

/* the statement under the cursor, run as plan (COUNTS, why its row; PREVIEW; SAME) */
static int here(Editor *e, int plan, const char *why)
{
	E = e;
	Buf *b = e->buf;
	Sess *s = is_sql(b) ? sess(b->nr, 1) : NULL;
	if (!s) return core_msg(e, is_sql(b) ? "sql: out of memory" : "sql: not a SQL buffer"), -1;
	if (plan == COUNTS && !*why && !*s->why && s->note.n && s->tick == b->tick) return s->note.n = 0;
	if (strlen(why) >= sizeof s->why) return core_msg(e, "sql: that condition is too long"), -1;
	if (idle(s, b)) return -1;
	/* an error while it runs (a value that is no number) would roll the
	   transaction back there, whatever XACT_ABORT says (measured) */
	if ((!kind(&s->spec) || plan == SAME) && held(s)) return -1;
	if (plan == SAME && kind(&s->spec) && !s->spec.pg) return core_msg(e, "sql: two queries are compared on SQL Server and PostgreSQL only"), -1;
	size_t (*u)[2], n = sqlfmt_units(b->path, b->text, &u), i = 0, l = e->win->line;
	while (i < n && text_line_of(b->text, u[i][1]) < l) i++;
	if (i == n || text_line_of(b->text, u[i][0]) > l) return core_msg(e, "sql: no statement under the cursor"), -1;
	if (plan == COUNTS) snprintf(s->why, sizeof s->why, "%s", why);
	size_t a = u[i][0], z = u[i][1];
	if (plan == SAME) {
		if (pair(s, b, &a, &z)) return -1;
		s->made = s->gave = 0;
	}
	return run(s, a, z, plan);
}

int sql_count(Editor *e, const char *why) { return here(e, COUNTS, why); }
int sql_preview(Editor *e) { return here(e, PREVIEW, ""); }
int sql_same(Editor *e) { return here(e, SAME, ""); }

int sql_results(Editor *e)
{
	E = e;
	Sess *s = sess(e->buf->nr, 0);
	if (!s || !s->res || !core_buf_find(e, s->res)) { core_msg(e, "sql: no results yet (F5 runs the query)"); return -1; }
	return core_buf_shown(E, s->res) ? core_pane(e, &s->res, &results, -1) : show(s, 0);
}

/* the length of full's folder with its last separator, 0 none */
static size_t dirlen(const char *full)
{
	size_t dn = full ? strlen(full) : 0;
	while (dn && !sep(full[dn - 1])) dn--;
	return dn;
}

/* The picker's own items after the connections: server management in the
   editor, the connections file still the one truth (Davy, 2026-12-06).
   A name in the file has no space, so none of these is one. */
static const char EDIT[] = "Edit connections", SAVE[] = " as a connection", FOR[] = " for this folder";

/* name is one of the picker's own items: done (0 ok, -1 msg set), else 1.
   Edit opens the file (made first, owner-only, with the README's format
   as comments); Save adds a line for a host :Connect took, named after
   it, Use a dir line for the buffer's folder, each as an edit at its end
   that :w keeps (oil's way: the buffer is the change) */
static int own(const char *name)
{
	char f[4096], l[4096 + NAME + 32] = "";
	size_t n = strlen(name), sn = sizeof SAVE - 1;
	size_t fn = sizeof FOR - 1, dn = dirlen(E->buf->full);
	if (n > 5 + sn && !strncmp(name, "Save ", 5) && !strcmp(name + n - sn, SAVE)) {
		const char *h = known(name + 5, n - 5 - sn);
		snprintf(l, sizeof l, "%.*s mssql %.*s - -%s\n", (int)(n - 5 - sn), name + 5, (int)(n - 5 - sn), name + 5, h && *h == 'T' ? " trust" : "");
	} else if (n > 4 + fn && !strncmp(name, "Use ", 4) && !strcmp(name + n - fn, FOR) && dn > 1) snprintf(l, sizeof l, "dir %.*s %.*s\n", (int)(dn - 1), E->buf->full, (int)(n - 4 - fn), name + 4);
	else if (strcmp(name, EDIT)) return 1;
	file_stdpath(f, sizeof f, 2, "/sql");
	FILE *fp = fopen(f, "r");
	if (fp) fclose(fp);
	else {   /* x: a file there that could not be read is not made again */
		file_mkdirs(f);
		int w = !(fp = fopen(f, "wx")) || fputs("# name  mssql|pg|db2|oracle|clickhouse  host[\\INSTANCE][:port]  user  database  [trust]  [pass=...]\n# dir folder name\n", fp) == EOF;
		if (fp && fclose(fp)) w = 1;
		if (w) { core_msg(E, "sql: %s could not be made", f); return -1; }
	}
#ifndef _WIN32
	chmod(f, 0600);   /* it may come to hold a password, typed in this buffer */
#endif
	if (core_edit_file(E, f, 0)) return -1;
	if (!*l) return 0;
	size_t z = text_len(E->buf->text);   /* its last line's newline is there, read or not (noeol) */
	if (core_edit(E, z, 0, l, strlen(l))) { core_msg(E, "sql: out of memory"); return -1; }
	core_goto(E, text_line_of(E->buf->text, z), 0);
	core_msg(E, "sql: :w keeps the line");
	return 0;
}

/* name's connection into c: a line's, else a host that answers; a name
   neither leaves the connection as it was (PR 207's review).  0 ok, -1 msg set. */
static int named(const char *name, Spec *c)
{
	char why[256];
	if (lookup(name, NULL, c, NULL)) return -1;
	if (c->bare && net_known(c->host, why, sizeof why)) { core_msg(E, "sql: %s: no line names it, and as a host: %s", c->name, why); return -1; }
	return 0;
}

/* the prompt's answer: kept for asking's line, which is connected again */
static void answered(Editor *e, const char *pass)
{
	static int at;
	char nm[NAME];
	size_t n = strcspn(asking, "/");
	int k = at++ % (int)(sizeof keep / sizeof *keep);   /* asked only while none is kept */
	snprintf(keep[k].name, sizeof keep[k].name, "%.*s", (int)n, asking), snprintf(keep[k].pass, sizeof keep[k].pass, "%s", pass);
	snprintf(nm, sizeof nm, "%s", asking);
	long i = askx ? xat(askx) : -1;
	if (!askx) sql_connect(e, nm);
	else if (askx = 0, i >= 0) xask((size_t)i, 0), xshow();   /* the explorer's node read again */
}

/* asking's line has no pass=: user's password is asked for, the typing hidden */
static int askpass(Editor *e, const char *user)
{
	char p[NAME + 320];
	snprintf(p, sizeof p, "Password for %s on %s (kept for this run only, never written)", user, asking);
	keys_secret(e, p, answered);
	return 0;
}

/* a picker item's name into nm without marked's mark: a database's name may hold spaces */
static const char *unmark(const char *name, char nm[NAME])
{
	size_t n = strlen(name);
	n -= n > 4 && !strcmp(name + n - 4, " \xe2\x9c\x93") ? 4 : 0;
	snprintf(nm, NAME, "%.*s", (int)n, name);
	return nm;
}

int sql_connect(Editor *e, const char *name)
{
	E = e, *pickfor = 0;
	Sess *s = sess(e->buf->nr, name && *name);
	if (!name || !*name) return tools_pick(e, PICK_SQL);
	if (held(s)) return -1;
	char nm[NAME];
	name = unmark(name, nm);
	int r = own(name);
	if (r < 1) return r;
	if (!s) { core_msg(e, "sql: out of memory"); return -1; }
	Spec c;
	*asking = 0;
	if (named(name, &c)) return *asking ? (askx = 0, askpass(e, c.user)) : -1;   /* lookup filled the user before it found no pass=; the answer this buffer's, not an abandoned explorer prompt's */
	size_t bl = strcspn(c.name, "/");
	const char *h = c.bare ? known(c.name, bl) : NULL;
	if (h) *(char *)h = c.trust ? 'T' : '-';
	else if (c.bare && (str_add(&hosts, c.trust ? "T" : "-", 1) || str_add(&hosts, c.name, bl) || str_add(&hosts, "", 1))) { core_msg(e, "sql: out of memory"); return -1; }
	Cat *k = cat(name, 0);
	if (k) uncat(k, 0), names_free(&k->n);   /* read again when next shown: the file may name another server now */
	drop(s);
	int was = dialect(&s->spec);
	s->spec = c;
	if (dialect(&c) != was) lsp_restart(e->buf->lsp);   /* checked again in its dialect */
	core_msg(e, "sql: %s (%s%s)%s", c.name, c.host, c.trust ? ", trust" : "", c.alone ? ": its databases come in the picker" : "");
	if (c.alone) snprintf(pickfor, sizeof pickfor, "%s", c.name), pickuse = 0, catread(&c);
	return 0;
}

int sql_compare(Editor *e, const char *names)
{
	E = e;
	Buf *qb = e->buf;
	char nm[8][NAME];
	int n = 0;
	for (const char *p = names + strspn(names, " \t"); *p && n <= 8; p += strspn(p, " \t")) {
		size_t k = strcspn(p, " \t");
		if (n < 8) snprintf(nm[n], NAME, "%.*s", (int)k, p);
		n++, p += k;
	}
	if (!is_sql(qb)) { core_msg(e, "sql: :Compare runs a SQL buffer"); return -1; }
	if (n < 2 || n > 8) { core_msg(e, "sql: :Compare takes 2 to 8 connections"); return -1; }
	for (int i = 0; i < G.n; i++) if (G.s[i]->q.n) { core_msg(e, "sql: a comparison is running (Ctrl-C in its results cancels one)"); return -1; }
	Sess *m = sess(qb->nr, 1);
	if (!m) { core_msg(e, "sql: out of memory"); return -1; }
	size_t a = 0, z = text_len(qb->text);
	if (e->ks.visual) core_visual(e, &a, &z);   /* the selection, as F5 */
	G.n = G.ready = 0;
	for (int i = 0; i < n; i++) {   /* each connection's session, its own beside the query's */
		Sess *s = NULL;
		Spec c;
		for (size_t j = 0; j < nS && !s; j++) if (S[j]->nr == qb->nr && S[j]->cmp == i + 1) s = S[j];
		if (!s && (s = sess(-1, 1))) s->nr = qb->nr, s->cmp = i + 1;
		if (!s) { core_msg(e, "sql: out of memory"); return -1; }
		if (named(nm[i], &c)) return -1;
		if (strcmp(s->spec.name, c.name)) drop(s);
		s->spec = c, s->vars.n = 0;
		if (str_add(&s->vars, m->vars.s, m->vars.n)) { core_msg(e, "sql: out of memory"); return -1; }   /* the query's :Declare values */
		G.s[G.n++] = s;
	}
	/* below the query, side by side in the order named (splitright) */
	long k;
	for (size_t j = 0; j < nS; j++)
		if (S[j]->nr == qb->nr && S[j]->res && (k = core_buf_shown(E, S[j]->res)) && (core_win_goto(E, 'w', k) || core_close(E, 0))) return -1;
	if (core_win_goto(E, 'w', core_buf_shown(E, qb->nr))) return -1;
	for (int i = 0; i < n; i++) {
		Sess *s = G.s[i];
		if (!i ? core_pane(E, &s->res, &results, 1) : s->res && core_buf_find(E, s->res) ? core_split(E, 1, 0) || core_buf_goto(E, s->res) : core_new(E, 1)) return -1;
		s->res = E->buf->nr;
		dress(s);
	}
	if (core_win_goto(E, 'w', core_buf_shown(E, qb->nr))) return -1;
	for (int i = 0; i < n; i++) run(G.s[i], a, z, 0);
	G.ready = 1;
	finish();   /* every run may have ended at once (no connection) */
	return 0;
}

int sql_txn(Editor *e)
{
	for (size_t i = 0; i < nS; i++) {
		Buf *b = core_buf_find(e, S[i]->nr);
		if (txn(S[i]) && b) return core_msg(e, "sql: \"%s\" holds an open transaction: COMMIT or ROLLBACK it (:q! rolls it back)", b->path ? b->path : "[No Name]"), 1;
	}
	return 0;
}

int sql_disconnect(Editor *e)
{
	E = e;
	Sess *s = sess(e->buf->nr, 0), *d = NULL;
	if (held(s)) return -1;
	for (size_t i = 0; s && i < nS; i++)   /* in the query its comparison's too, which hold logins and transactions (PR 230's review) */
		if ((S[i] == s || S[i]->nr == e->buf->nr) && S[i]->fd != -1) d = d ? d : S[i], drop(S[i]);   /* the server ends each: its temp tables, an open transaction rolled back */
	if (!d) { core_msg(e, "sql: not connected"); return -1; }
	core_msg(e, "sql: disconnected from %s (F5 connects again)", d->spec.name);
	return 0;
}

/* path's folder's connection into c, with no message (completion, the
   status line or the picker asked, not Davy).  0 found. */
static int folder(const char *path, Spec *c)
{
	char m[sizeof E->msg];
	memcpy(m, E->msg, sizeof m);
	int r = lookup("", path, c, NULL);
	memcpy(E->msg, m, sizeof m);
	return r;
}

/* buffer nr checked as T-SQL when it opened: again in its dialect, not
   while the status line, drawn after the text, asks for its connection */
static void recheck(void *nr)
{
	Buf *b = core_buf_find(E, (int)(intptr_t)nr);
	if (b) lsp_restart(b->lsp);
}

/* b's session with its connection, or NULL; the folder's looked up once */
static Sess *conn(const Buf *b)
{
	Sess *s = is_sql(b) ? sess(b->nr, 1) : NULL;
	Spec c = { 0 };
	if (s && !s->looked) {
		if (s->spec.name[0]) {}   /* its session's (sql_named) */
		else if (!folder(b->full, &c)) s->spec = c;
		else s->spec.ora = c.ora;   /* no password yet: its dialect all the same, or :w formats it as T-SQL */
		s->looked = 1;
		if (dialect(&s->spec)) loop_timer(recheck, (void *)(intptr_t)b->nr, 0);
	}
	if (s && s->spec.name[0]) look(&s->spec);
	return s && s->spec.name[0] ? s : NULL;
}

const char *sql_name(const Buf *b)
{
	const Sess *s = is_sql(b) ? sess(b->nr, 0) : NULL;
	return s ? s->spec.name : "";
}

void sql_named(Editor *e, const Buf *b, const char *name)
{
	char m[sizeof e->msg];
	Spec c;
	E = e;
	Sess *s = sess(b->nr, is_sql(b));
	memcpy(m, e->msg, sizeof m);
	if (s && !lookup(name, NULL, &c, NULL) && !c.bare) s->spec = c;   /* a host would be asked of DNS, and hold the start */
	memcpy(e->msg, m, sizeof m);
	*asking = 0;
}

/* name, and " ✓" while live: the picker's and the status line's one mark */
static const char *marked(const char *name, int live)
{
	static char m[NAME + 4];
	return live ? (snprintf(m, sizeof m, "%s \xe2\x9c\x93", name), m) : name;
}

const char *sql_status(Editor *e, const Buf *b)
{
	E = e;
	Sess *s = conn(b);
	static char m[NAME + 12];
	const char *n = s ? marked(s->spec.name, up(s)) : NULL;
	return n && txn(s) ? (snprintf(m, sizeof m, "%s TRAN", n), m) : n;   /* an open transaction shown, as SSMS's close prompt would find it */
}

int sql_face(Editor *e, const Buf *b, int *dot)
{
	E = e;
	Sess *s = conn(b);
	int c = s && s->spec.color > 0 ? s->spec.color : 0;
	return *dot = COLOR[c].dot, COLOR[c].pill;
}

/* The picker's items, rebuilt at item 0, each "face\0name\0detail\0" (face
   a COLOR index digit, or 'h' a heading): Recent's five, then each line of
   the connections file under its # group heading, each followed by its
   server's databases once a catalog read them, the hosts :Connect took,
   then the file's management */
static Str items;

static int item(int f, const char *name, const char *detail)
{
	return str_addf(&items, "%c%s", f, name) || str_add(&items, "", 1) || str_add(&items, detail, strlen(detail) + 1);
}

/* a server line's detail: its host, its kind and version, or that it needs a password */
static const char *about(const char *rec, const char *name, char *d, size_t n, int pad)   /* pad: the host's width */
{
	const char *v = version(name);
	snprintf(d, n, "%-*s %s%s%s", pad, rec + 2, rec[0] == 'p' ? "PostgreSQL" : rec[0] == 'd' ? "Db2 for i" : rec[0] == 'o' ? "Oracle" : rec[0] == 'c' ? "ClickHouse" : "SQL Server", *v ? " " : "", rec[1] == '1' && kept(name, strcspn(name, "/")) < 0 ? "  password needed" : v);
	return d;
}

/* lookup's list: a record after a ("g" a heading, else a line's two strings) */
static const char *nxt(const char *a) { const char *b = a + strlen(a) + 1; return *a == 'g' ? b : b + strlen(b) + 1; }
/* the line named n's first len bytes in lookup's list l, NULL none */
static const char *line_of(const Str *l, const char *n, size_t len)
{
	for (const char *a = l->s, *z = a + l->n; a < z; a = nxt(a)) if (*a != 'g' && strlen(a + 1) == len && !strncmp(a + 1, n, len)) return a;
	return NULL;
}

/* the read catalog of the server named by n's first sn bytes (a connection of it, name or name/db), NULL none */
static const Cat *dbs(const char *n, size_t sn)
{
	const Cat *k = C;
	while (k && (!k->n.at.n || strncmp(k->name, n, sn) || (k->name[sn] && k->name[sn] != '/'))) k = k->next;
	return k;
}

/* k's j-th database, NULL past the last (they come first, schema '') */
static const char *dbat(const Cat *k, size_t j)
{
	SqlName o;   /* they are among the first: their schema is "" */
	for (size_t i = 0; k && names_at(&k->n, i, &o) && !*o.schema; i++) if (o.kind == 'D' && !j--) return o.name;
	return NULL;
}

/* :Use's list picked: that database */
static void usedb(Editor *e, int i)
{
	Sess *s = conn(e->buf);
	const char *b = s ? dbat(dbs(s->spec.name, strcspn(s->spec.name, "/")), (size_t)i) : NULL;
	if (b) sql_use(e, b);
}

/* :Use's list of server nm's read databases; 1 none read */
static int uselist(Editor *e, const char *nm)
{
	const Cat *k = dbs(nm, strlen(nm));
	const char *v[512];
	int n = 0;
	for (const char *b; n < 512 && (b = dbat(k, (size_t)n));) v[n++] = b;
	return k ? tools_select(e, nm, v, n, usedb) : 1;
}

int sql_use(Editor *e, const char *db)
{
	E = e;
	Sess *s = conn(e->buf);
	if (!s) { core_msg(e, "sql: :Use picks a database of the buffer's connection: :Connect one first"); return -1; }
	char nm[NAME];
	size_t sn = strcspn(s->spec.name, "/");
	snprintf(nm, sizeof nm, "%.*s%s%s", (int)sn, s->spec.name, *db ? "/" : "", db);
	if (*db) return sql_connect(e, nm);
	int r = uselist(e, nm);
	if (r < 1) return r;
	Spec c;
	if (named(nm, &c)) return -1;
	snprintf(pickfor, sizeof pickfor, "%s", nm), pickuse = 1, catread(&c);
	core_msg(e, "sql: %s: its databases come in a list", nm);
	return 0;
}

/* the connection whose databases the picker lists all of (Tab), "" none */
static char wide[NAME];

int sql_expand(Editor *e, const char *name)
{
	E = e;
	char nm[NAME];
	unmark(name, nm), nm[strcspn(nm, "/")] = 0;
	if (strchr(nm, ' ')) return -1;   /* Edit, Save, Use: no server's (a name has no space) */
	snprintf(wide, sizeof wide, "%s", nm);
	Cat *k = cat(nm, 0);
	Spec c;
	if (k && k->n.at.n) return 0;
	pickuse = 0;
	if (k && k->st > 0) return snprintf(pickfor, sizeof pickfor, "%s", nm), 1;
	if (named(nm, &c)) return -1;
	snprintf(pickfor, sizeof pickfor, "%s", nm), catread(&c);
	return 1;
}

const char *sql_pick(Editor *e, int i, const char **detail, int *face)
{
	static size_t at, n;   /* item n is at items.s + at: the picker asks in order */
	E = e;
	if (!i) {
		static Str names;
		char d[NAME + 64], w[NAME + 128];
		items.n = at = n = names.n = 0;
		recents();
		lookup("", NULL, NULL, &names);   /* none, or no file: the hosts still */
		const char *rn, *rv, *f;
		long long t, now = (long long)time(NULL), ago;
		for (size_t j = 0, shown = 0; shown < 5 && (rv = recent_at(j, &rn, &t)); j++) {   /* those still named: a line or a host taken */
			char r[NAME];
			size_t sn = strcspn(rn, "/");
			snprintf(r, sizeof r, "%s", rn), rn = r;   /* about's version reads the file again */
			if (!(f = line_of(&names, rn, sn)) && !known(rn, sn)) continue;
			ago = now - t;
			snprintf(w, sizeof w, "%s  ", f ? about(f + strlen(f) + 1, f + 1, d, sizeof d, 18) : "");
			if (ago < 60) strcat(w, "just now");
			else snprintf(w + strlen(w), sizeof w - strlen(w), ago < 3600 ? "%lld min ago" : ago < 86400 ? "%lld h ago" : ago < 172800 ? "yesterday" : "%lld days ago",
				ago < 3600 ? ago / 60 : ago < 86400 ? ago / 3600 : ago / 86400);
			if ((!shown++ && item('h', "Recent", "")) || item(f ? *f : '0', rn, w)) return NULL;
		}
		if (items.n && names.n && *names.s != 'g' && item('h', "Connections", "")) return NULL;   /* the lines before any group, apart from Recent */
		for (const char *a = names.s, *z = a + names.n; a < z; a = nxt(a)) {
			if (*a == 'g') { if (item('h', a + 1, "")) return NULL; continue; }
			const char *nm = a + 1;
			size_t an = strlen(nm);
			if (item(*a, nm, about(nm + an + 1, nm, d, sizeof d, 18))) return NULL;
			const Cat *k = dbs(nm, an);
			size_t j = 0, all = !strcmp(wide, nm) ? (size_t)-1 : 3;   /* three shown, all once Tab asked or a prompt typed */
			for (const char *b; (b = dbat(k, j)); j++)
				if (snprintf(d, sizeof d, "%s/%.512s", nm, b), item(j < all ? '0' : 'x', d, "")) return NULL;
			if (j > all && (snprintf(d, sizeof d, "     \xe2\x94\x94 %zu more (Tab)", j - all), item('h', d, ""))) return NULL;   /* under the databases (a heading's drawn at the edge) */
		}
		for (int save = 0; save < 2; save++)   /* the hosts no line names, then Save for each */
			for (const char *h = hosts.s, *hz = h + hosts.n; h < hz; h += strlen(h) + 1)
				if (!line_of(&names, h + 1, strlen(h + 1)) && (save ? str_addf(&items, "0Save %s%s", h + 1, SAVE) || str_add(&items, "\0", 2) : item('0', h + 1, version(h + 1)))) return NULL;
		Sess *s = sess(e->buf->nr, 0);   /* a connection :Connect set that the folder's is not */
		if (s && s->spec.name[0] && !strchr(s->spec.name, ' ') && dirlen(e->buf->full) > 1) {   /* a dir line's name is its last word */
			Spec c;
			if ((folder(e->buf->full, &c) || strcmp(c.name, s->spec.name)) && (str_addf(&items, "0Use %s%s", s->spec.name, FOR) || str_add(&items, "\0", 2))) return NULL;
		}
		if (str_addf(&items, "0%s", EDIT) || str_add(&items, "\0", 2)) return NULL;
	}
	for (; n < (size_t)i && at < items.n; n++) at += strlen(items.s + at) + 1, at += strlen(items.s + at) + 1;
	if (n != (size_t)i || at >= items.n) return NULL;
	const char *it = items.s + at, *nm = it + 1;
	int h = *it == 'h', live = 0;
	if (detail) *detail = nm + strlen(nm) + 1;
	if (face) *face = h ? -1 : *it == 'x' ? -2 : COLOR[*it - '0'].dot;
	for (size_t j = 0; j < nS && !live && !h; j++) live = up(S[j]) && !strcmp(S[j]->spec.name, nm);
	return marked(nm, live);
}

int sql_catalog(Editor *e, const Buf *b, const char *db, const char *name, void (*fn)(void *ctx, const SqlName *n), void *ctx)
{
	E = e;
	Sess *s = conn(b);
	if (!s) return 0;
	Spec c = s->spec;
	size_t n = strcspn(c.name, "/");
	const char *d = NULL;
	if (*db && strcasecmp(db, c.db)) {   /* another database: a connection of its own, as :Connect name/db */
		const Cat *k = dbs(c.name, n);
		for (size_t j = 0; !c.pg && !c.db2 && !c.ora && (d = dbat(k, j)) && strcasecmp(d, db); j++);
		if (!d || (size_t)snprintf(c.name + n, sizeof c.name - n, "/%s", d) >= sizeof c.name - n || strlen(d) >= sizeof c.db) return 0;
		strcpy(c.db, d), look(&c);
	}
	const Cat *k = cat(c.name, 0);
	return !k || (!k->n.at.n && k->st <= 0) ? 0 : !k->n.at.n ? -1 : names_each(&k->n, name, fn, ctx);
}

int sql_declare(Editor *e, const char *arg)
{
	E = e;
	Sess *s = sess(e->buf->nr, is_sql(e->buf));
	if (!s) return core_msg(e, "sql: :Declare is for a .sql buffer"), -1;
	if (!*arg) {   /* the list */
		char m[sizeof e->msg] = "sql:";
		for (size_t i = 0, n; i < s->vars.n; i += n + strlen(s->vars.s + i + n) + 1)
			n = strlen(s->vars.s + i) + 1, snprintf(m + strlen(m), sizeof m - strlen(m), " %s %s;", s->vars.s + i, s->vars.s + i + n);
		return core_msg(e, "%s", s->vars.n ? m : "sql: nothing declared"), 0;
	}
	size_t n = strcspn(arg, " \t");
	if (*arg != '@' || n < 2 || n > 128) return core_msg(e, "sql: :Declare @name type = value"), -1;
	const char *rest = arg + n + strspn(arg + n, " \t");
	Text *t = text_new(rest, strlen(rest));
	TsqlRd r = { .t = t };
	int k, open = 0;   /* the batch's first line follows the value: in its comment or string it would not run */
	for (size_t at = 0, z; t && (z = tsql_token(&r, at, &k)) > at; at = z) open = r.open || (k == TQ_COMMENT && tsql_byte(&r, at) == '-');
	text_free(t);
	if (!t) return core_msg(e, "sql: out of memory"), -1;
	if (open || rest[untext(rest, strlen(rest))]) return core_msg(e, "sql: the value leaves a comment or a quote open, or has a byte that is not text"), -1;
	char name[130];
	memcpy(name, arg, n), name[n] = 0;
	const char *v = val(&s->vars, name);
	if (v) {   /* forgotten, or replaced */
		char *p = (char *)v - n - 1;
		size_t len = n + 1 + strlen(v) + 1;
		memmove(p, p + len, s->vars.n - (size_t)(p - s->vars.s) - len), s->vars.n -= len;
	}
	if (!*rest) return 0;
	if (str_add(&s->vars, name, n + 1) || str_add(&s->vars, rest, strlen(rest) + 1)) return core_msg(e, "sql: out of memory"), -1;
	if (W != s) return 0;
	W = NULL;
	if (!text_has(core_buf_find(e, s->nr)->text, s->base, s->text.s, s->text.n))   /* no key came between, but a reload from disk */
		return core_msg(e, "sql: the file changed while F5 asked: nothing sent"), -1;
	return run(s, s->base, s->base + s->text.n, s->plan);   /* the F5 whose prompt this answers */
}

int sql_dialect(const Text *t)
{
	/* through the live buffer: a deleted one's text may be another's now */
	for (size_t i = 0; i < nS; i++) {
		const Buf *b = core_buf_find(E, S[i]->nr);
		if (b && b->text == t) return dialect(&S[i]->spec);
	}
	return 0;
}

/* The object explorer (F8: SSMS's Object Explorer, the SQL plan's PR 2,
   docked left as Davy asked, 2026-12-18): a read-only buffer, a line a
   node.  A node opened reads its children on a connection of the
   explorer's own, one per server (Postgres's one per database: a
   connection reaches no other), in the background, so no key waits on a
   server: a key only marks nodes and dials (design/specs/SqlExplore.tla);
   a failed read shows under its node with its fix.  Kinds: g a group, s
   a server, D its databases, Y the system ones, d a database, c a schema
   (Postgres's), T V P F the tables, views, procedures and functions, o an
   object.  Oracle's databases are its schemas, its P packages, its F
   procedures and functions; Db2 for i's its schemas too. */
typedef struct { int id, depth, st, n, open; char kind, pg, ora, db2, ch, color; size_t name, err; } Node;   /* st: 0 not read, 1 asked, 3 reading, 2 read, -1 failed (err its words); a server's line (kind, password, host) follows its name in xs */
static Node *X;
static size_t nX, capX;
static Str xs;            /* the nodes' names and errors, each with its 0 */
static int xid, xcur;     /* the last node's id; the node the cursor goes to (0: the one it is on) */
static int *xl;           /* each line's node's id */
static size_t nxl, capxl;
static Str xt, xf, xkeep, xp, xhere;   /* the text and a face for each of its bytes; the nodes open before an R, as paths (xpath), opened again as they come back; the node R was pressed on, the cursor put back on it as it comes */

typedef struct Xc { struct Xc *next; char key[NAME]; Db db; int fd, id, ready; } Xc;   /* id: the node it reads, 0 none */
static Xc *XC;

static const char *xname(size_t i) { return xs.s + X[i].name; }

static long xat(int id)   /* node id's index, -1 gone */
{
	for (size_t i = 0; i < nX; i++) if (X[i].id == id) return (long)i;
	return -1;
}

/* node i's nearest ancestor of kind k (i itself if it is one; 0: any
   other than i), -1 none */
static long xup(size_t i, char k)
{
	for (long j = (long)i, d = X[i].depth + 1; j >= 0; j--)
		if (X[j].depth < d && (d = X[j].depth, X[j].kind == k || (!k && j < (long)i))) return j;
	return -1;
}

/* nothing to open: an object, or a folder known empty (its count is its parent's read) */
static int xleaf(size_t i) { return X[i].kind == 'o' || (!X[i].n && (X[i].st == 2 || strchr("TVPF", X[i].kind))); }

static int xgrow(size_t n)
{
	while (nX + n > capX) {
		size_t c = capX ? 2 * capX : 64;
		Node *g = realloc(X, c * sizeof *X);
		if (!g) return -1;
		X = g, capX = c;
	}
	return 0;
}

/* a node made at at: -1 out of memory */
static int xadd(size_t at, int depth, char kind, const char *name, int n, int st)
{
	size_t o = xs.n;
	if (xgrow(1) || str_add(&xs, name, strlen(name) + 1)) return -1;
	memmove(X + at + 1, X + at, (nX++ - at) * sizeof *X);
	X[at] = (Node){ .id = ++xid, .depth = depth, .kind = kind, .n = n, .st = st, .name = o };
	return 0;
}

static size_t xend(size_t i)   /* past node i's subtree */
{
	size_t j = i + 1;
	while (j < nX && X[j].depth > X[i].depth) j++;
	return j;
}

/* node i's subtree gone, i kept */
static void xprune(size_t i)
{
	size_t j = xend(i);
	memmove(X + i + 1, X + j, (nX - j) * sizeof *X), nX -= j - i - 1;
}

/* the connection that reads node i: its server, and for Postgres below
   its databases, the database */
static void xkey(size_t i, char k[NAME])
{
	long s = xup(i, 's'), d = X[s].pg && X[i].kind != 'D' ? xup(i, 'd') : -1;
	snprintf(k, NAME, "%s%s%s", xname((size_t)s), d >= 0 ? "/" : "", d >= 0 ? xname((size_t)d) : "");
}

static void xfail(size_t i, const char *m)
{
	size_t o = xs.n;
	X[i].st = -1, X[i].err = str_add(&xs, m, strlen(m) + 1) ? X[i].name : o;
	xhere.n = 0;   /* a read ended without it (perhaps its own) */
}

/* the query that reads node i's children into one result set */
static int xquery(size_t i, Str *q)
{
	/* a dictionary's folder is the fourth, where others have functions */
	static const char *const ch[] = { "NOT endsWith(engine, 'View') AND engine <> 'Dictionary'", "endsWith(engine, 'View') AND engine <> 'MaterializedView'", "engine = 'MaterializedView'", "engine = 'Dictionary'" },
		*const ms[] = { "'U'", "'V'", "'P'", "'FN', 'IF', 'TF'" }, *const pg[] = { "relkind IN ('r', 'p')", "relkind IN ('v', 'm')", "prokind = 'p'", "prokind = 'f'" },
		*const ora[] = { "'TABLE'", "'VIEW', 'MATERIALIZED VIEW'", "'PACKAGE'", "'PROCEDURE', 'FUNCTION'" },
		*const db2[] = { "TABLES WHERE TABLE_TYPE IN ('T', 'P', 'M')", "TABLES WHERE TABLE_TYPE IN ('V', 'L')", "ROUTINES WHERE ROUTINE_TYPE = 'PROCEDURE'", "ROUTINES WHERE ROUTINE_TYPE = 'FUNCTION'" };
	long d = xup(i, 'd'), c = xup(i, 'c');
	const char *f = strchr("TVPF", X[i].kind), *dn = d >= 0 ? xname((size_t)d) : "", *cn = c >= 0 ? xname((size_t)c) : X[i].ora || X[i].db2 || X[i].ch ? dn : "";
	int k = f ? (int)(f - "TVPF") : 0, r = 0;
	if (X[i].kind == 'D') return str_addf(q, X[i].ch ? "SELECT name, lower(name) IN ('system', 'information_schema') FROM system.databases ORDER BY name" : X[i].ora ? "SELECT username, DECODE(oracle_maintained, 'Y', 1, 0) FROM all_users ORDER BY 1" : X[i].db2 ? "SELECT SCHEMA_NAME, CASE WHEN SCHEMA_NAME LIKE 'Q%%' OR SCHEMA_NAME LIKE 'SYS%%' THEN 1 ELSE 0 END FROM QSYS2.SYSSCHEMAS ORDER BY 1" : X[i].pg ? "SELECT datname, 0 FROM pg_database WHERE datallowconn AND NOT datistemplate ORDER BY 1" : "SELECT name, CASE WHEN database_id <= 4 THEN 1 ELSE 0 END FROM sys.databases ORDER BY name");
	if (X[i].pg && X[i].kind == 'd') return str_addf(q, "SELECT nspname FROM pg_namespace WHERE nspname NOT LIKE 'pg\\_%%' AND nspname <> 'information_schema' ORDER BY 1");
	if (!X[i].pg && !X[i].ora && !X[i].db2 && !X[i].ch) {   /* a database's name in brackets, ] doubled; every object of its own */
		Str b = { 0 };
		for (const char *p = dn; !r && *p; p++) r = str_add(&b, p, *p == ']' ? 2 : 1) || (*p == ']' && (b.s[b.n - 1] = ']', 0));
		int n = (int)b.n;
		const char *s = n ? b.s : "";
		for (int j = 0; !r && X[i].kind == 'd' && j < 4; j++)   /* no positional printf arguments: Windows's has none */
			r = str_addf(q, "%s(SELECT count(*) FROM [%.*s].sys.objects WHERE is_ms_shipped = 0 AND type IN (%s))", j ? ", " : "SELECT ", n, s, ms[j]);
		if (!r && X[i].kind != 'd') r = str_addf(q, "SELECT s.name + '.' + o.name, quotename(s.name) + '.' + quotename(o.name) FROM [%.*s].sys.objects o JOIN [%.*s].sys.schemas s ON s.schema_id = o.schema_id WHERE o.is_ms_shipped = 0 AND o.type IN (%s) ORDER BY 1", n, s, n, s, ms[k]);
		str_free(&b);
		return r;
	}
	Str l = { 0 };   /* the schema as a literal, ' doubled */
	for (const char *p = cn; !r && *p; p++) r = str_add(&l, *p == '\'' ? "''" : p, *p == '\'' ? 2 : 1);
	for (int j = 0; !r && X[i].ora && X[i].kind == 'd' && j < 4; j++) r = str_addf(q, "%s COUNT(CASE WHEN object_type IN (%s) THEN 1 END)", j ? "," : "SELECT", ora[j]);
	if (X[i].ora) {   /* what it generated, its recycle bin and a materialized view's own table are not listed (a login that may only read the view sees its table alone, so that is) */
		r = r || (X[i].kind != 'd' && str_addz(q, "SELECT object_name, '\"' || owner || '\".\"' || object_name || '\"'")) || str_addf(q, " FROM all_objects WHERE owner = '%.*s' AND generated = 'N' AND object_name NOT LIKE 'BIN$%%' AND (object_type <> 'TABLE' OR (owner, object_name) NOT IN (SELECT owner, object_name FROM all_objects WHERE object_type = 'MATERIALIZED VIEW'))", (int)l.n, l.n ? l.s : "")
			|| (X[i].kind != 'd' && str_addf(q, " AND object_type IN (%s) ORDER BY 1", ora[k]));
		str_free(&l);
		return r;
	}
	if (X[i].ch) {
		for (int j = 0; !r && X[i].kind == 'd' && j < 4; j++) r = str_addf(q, "%s countIf(%s)", j ? "," : "SELECT", ch[j]);
		r = r || (X[i].kind != 'd' && str_addz(q, "SELECT name, " CHQ("database") " || '.' || " CHQ("name"))) || str_addf(q, " FROM system.tables WHERE database = '%.*s'", (int)l.n, l.n ? l.s : "")
			|| (X[i].kind != 'd' && str_addf(q, " AND %s ORDER BY name", ch[k]));
		str_free(&l);
		return r;
	}
	if (X[i].db2) {   /* a routine by its specific name: overloads share the other */
		for (int j = 0; !r && X[i].kind == 'd' && j < 4; j++) r = str_addf(q, "%s(SELECT COUNT(*) FROM QSYS2.SYS%s AND %s_SCHEMA = '%.*s')", j ? ", " : "SELECT ", db2[j], j < 2 ? "TABLE" : "ROUTINE", (int)l.n, l.n ? l.s : "");
		const char *t = k < 2 ? "TABLE" : "ROUTINE";
		r = r || (X[i].kind == 'd' ? str_addz(q, " FROM SYSIBM.SYSDUMMY1") : str_addf(q, "SELECT %s_NAME, " D2Q("%s_SCHEMA") " || '.' || " D2Q("%s_NAME") " FROM QSYS2.SYS%s AND %s_SCHEMA = '%.*s' ORDER BY 1, 2", t, t, k < 2 ? t : "SPECIFIC", db2[k], t, (int)l.n, l.n ? l.s : ""));
		str_free(&l);
		return r;
	}
	for (int j = 0; !r && X[i].kind == 'c' && j < 4; j++)
		r = str_addf(q, "%s(SELECT count(*) FROM %s = n.oid AND %s)%s", j ? ", " : "SELECT ", j < 2 ? "pg_class WHERE relnamespace" : "pg_proc WHERE pronamespace", pg[j], j < 3 ? "" : " FROM pg_namespace n WHERE nspname = '");
	if (!r && X[i].kind == 'c') r = str_addf(q, "%.*s'", (int)l.n, l.n ? l.s : "");
	else if (!r) r = str_addf(q, k < 2 ? "SELECT relname, format('%%I.%%I', nspname, relname) FROM pg_class c JOIN pg_namespace n ON n.oid = c.relnamespace WHERE nspname = '%.*s' AND %s ORDER BY 1" : "SELECT proname, format('%%I.%%I(%%s)', nspname, proname, oidvectortypes(p.proargtypes)) FROM pg_proc p JOIN pg_namespace n ON n.oid = p.pronamespace WHERE nspname = '%.*s' AND %s ORDER BY 1", (int)l.n, l.n ? l.s : "", pg[k]);
	str_free(&l);
	return r;
}

static void xwake(void *ctx, int fd);

/* c's next asked node read, if it is idle */
static void xpump(Xc *c)
{
	char k[NAME];
	Str q = { 0 };
	for (size_t i = 0; c->ready && !c->id && i < nX; i++) {
		if (X[i].st != 1 || (xkey(i, k), strcmp(k, c->key))) continue;
		if ((q.n = 0, xquery(i, &q)) || db_query(&c->db, q.s)) { xfail(i, "sql: out of memory"); continue; }
		X[i].st = 3, c->id = X[i].id;
		follow(&c->fd, db_net(&c->db), db_pending(&c->db), xwake, c);
	}
	str_free(&q);
}

static void xclose(Xc *c)
{
	if (c->fd >= 0) loop_unwatch(c->fd);
	db_close(&c->db);
	Xc **p = &XC;
	while (*p != c) p = &(*p)->next;
	*p = c->next, free(c);
}

/* c gone with its error m (NULL: Ctrl-C): each node it was to read says
   so, a failed login with its fix */
static void xdrop(Xc *c, const char *m)
{
	char k[NAME], w[1200];
	const char *f = c->ready || !m ? "" : fix(c->key, m);
	snprintf(w, sizeof w, "%s%s%s", m ? m : "sql: cancelled (R reads again)", *f ? " " : "", f);
	for (size_t i = 0; i < nX; i++) if ((X[i].st == 1 || X[i].st == 3) && (xkey(i, k), !strcmp(k, c->key))) xfail(i, w);
	xclose(c);
}

static Xc *xconn(const char *k)
{
	Xc *c = XC;
	while (c && strcmp(c->key, k)) c = c->next;
	return c;
}

/* node i asked for its children; keyed: by a key, which may ask for a
   password the line lacks, as :Connect does */
static void xask(size_t i, int keyed)
{
	char k[NAME];
	xkey(i, k);
	Xc *c = xconn(k);
	X[i].st = 1;
	if (c) { xpump(c); return; }
	Spec sp;
	*asking = 0;
	if (named(k, &sp)) {   /* its line's words: a password, the file */
		xfail(i, E->msg);
		if (*asking && keyed) askx = X[i].id, askpass(E, sp.user);
		return;
	}
	if (!(c = calloc(1, sizeof *c))) { xfail(i, "sql: out of memory"); return; }
	snprintf(c->key, sizeof c->key, "%s", k), c->next = XC, XC = c;
	if ((c->fd = dial(&c->db, &sp, xwake, c)) < 0) xdrop(c, db_net(&c->db)->err);
}

/* a row's fields at p (after NET_ROW, to the line's end n), unescaped, NULL as "" */
static int xfields(char *p, char *n, char **f, int max)
{
	int k = 0;
	for (char *t; k < max && p <= n; p = t + 1) {
		if (!(t = memchr(p, '\t', (size_t)(n - p)))) t = n;
		*t = 0, f[k++] = p;
		if (!strncmp(p, NET_NULL, 5)) *p = 0;
		else p[net_unesc(p, (size_t)(t - p))] = 0;
	}
	return k;
}

static int xon(void)   /* the node under the explorer's cursor (the current window's, if on it), 0 none */
{
	if (E->win->buf->nr == xbuf) return E->win->line < nxl ? xl[E->win->line] : 0;
	for (Win *w = E->wins; w; w = w->next) if (w->buf->nr == xbuf && w->line < nxl) return xl[w->line];
	return 0;
}

/* node j's path from its server, its kinds and names: the same node
   after a read again */
static int xpath(size_t j)
{
	long a[16];
	int n = 0, r = 0;
	for (long k = (long)j; k >= 0 && n < 16 && X[k].kind != 'g'; k = xup((size_t)k, 0)) a[n++] = k;
	xp.n = 0;
	while (!r && n--) r = str_addf(&xp, "%c%s\x1f", X[a[n]].kind, xname((size_t)a[n]));
	return r || str_add(&xp, "", 1);
}

/* the answer o for node id: its children, or its error; those open
   before an R open again (the plan's "refresh keeps them open") */
static void xread(int id, Str *o)
{
	long i = xat(id);
	if (i < 0) return;   /* gone meanwhile (an R above it) */
	char *e = failure(o), *f[4];
	if (e) { xfail((size_t)i, e); return; }
	char kind = X[i].kind, child = kind == 'D' ? 'd' : kind == 'd' && X[i].pg ? 'c' : 'o';
	int d = X[i].depth, n = 0, r = 0, k, four = kind == 'c' || (kind == 'd' && !X[i].pg);   /* four: the folders' counts */
	size_t at = (size_t)i + 1, y = 0;   /* y: the System databases folder (SSMS's), first */
	Str rw = { 0 };   /* the rows' fields, four pointers a row */
	for (char *p = o->s, *x = o->s + o->n, *l; !r && p < x && (l = memchr(p, '\n', (size_t)(x - p))); p = l + 1)
		if (*p == NET_ROW[0] && (memset(f, 0, sizeof f), k = xfields(p + 1, l, f, 4)) >= (four ? 4 : 1)) r = str_add(&rw, (const char *)f, sizeof f);
	for (int pass = kind != 'D'; !r && pass < 2; pass++)
		for (char **g = (char **)rw.s, **gz = g + rw.n / sizeof (char *); !r && g < gz; g += 4) {
			memcpy(f, g, sizeof f);
			int sys = kind == 'D' && f[1] && atoi(f[1]);
			if (sys == pass) continue;
			if (sys && !y && !(r = xadd(at, d + 1, 'Y', X[i].ora || X[i].db2 ? "System schemas" : "System databases", 0, 2))) y = at++;
			for (int j = 0; four && !r && j < 4; j++) r = xadd(at++, d + 1, "TVPF"[j], ((const char *const[]){ "Tables", "Views", "Procedures", "Functions", "Tables", "Views", "Packages", "Procedures and functions", "Tables", "Views", "Materialized views", "Dictionaries" })[j + 4 * X[i].ora + 8 * X[i].ch], atoi(f[j]), 0);
			if (!four && !r) r = xadd(at++, d + 1 + sys, child, f[0], 0, 0) || (child == 'o' && str_add(&xs, f[f[1] != NULL], strlen(f[f[1] != NULL]) + 1));   /* an object's name as its server quotes it, after it (xact) */
			if (sys) X[y].n++;
			else n++;
		}
	X[i].st = 2, X[i].n = n + (y ? X[y].n : 0);
	str_free(&rw);
	/* each child's path built on its parent's (System databases' for the
	   system ones), not walked up: a long folder stays linear */
	size_t pn = (xkeep.n || xhere.n) && !xpath((size_t)i) ? xp.n - 1 : 0, py = pn;
	for (size_t j = (size_t)i + 1; j < at; j++) {
		X[j].pg = X[i].pg, X[j].ora = X[i].ora, X[j].db2 = X[i].db2, X[j].ch = X[i].ch, X[j].color = X[i].color;
		int keep = 0;
		if (pn && (xp.n = X[j].depth > d + 1 ? py : pn, str_addf(&xp, "%c%s\x1f", X[j].kind, xname(j)) || str_add(&xp, "", 1))) pn = 0;
		for (char *p = xkeep.s, *pz = p + xkeep.n; pn && !keep && p < pz; p += strlen(p) + 1) if ((keep = !strcmp(p, xp.s))) *p = 0x1f;   /* used, its length kept (no path starts so): a node made there later is not opened */
		if (pn && xhere.n && !strcmp(xhere.s, xp.s)) xhere.n = 0, xcur = xon() == X[i].id ? X[j].id : xcur;   /* used once, the cursor not taken from elsewhere */
		if (X[j].kind == 'Y') py = xp.n - 1;
		if (keep && !xleaf(j) && (X[j].open = 1, !X[j].st)) xask(j, 0);
	}
	if (r) xfail((size_t)i, "sql: out of memory");
}

static void xshow(void);

static void xwake(void *ctx, int fd)
{
	Xc *c = ctx;
	(void)fd;
	int r = bgio(&c->db);
	Str *o = db_out(&c->db);
	if (r > 0) {
		if (!c->ready) used(c->key, db_ver(&c->db));   /* its version on the server's line, as the picker's */
		if (c->id) xread(c->id, o);
		o->n = 0, c->id = 0, c->ready = 1;
		xpump(c), xshow();
		return;
	}
	if (r) { xdrop(c, db_net(&c->db)->err), xshow(); return; }
	follow(&c->fd, db_net(&c->db), db_pending(&c->db), xwake, c);
}

static int xput(const char *s, size_t n, int face)
{
	if (str_add(&xt, s, n) || str_add(&xf, s, n)) return -1;   /* its bytes overwritten by the face */
	memset(xf.s + xf.n - n, face, n);
	return 0;
}

/* a name or a server's words: a line break in it a blank, so each node
   keeps its one line (both servers allow them in a name) */
static int xword(const char *s, int face)
{
	size_t n = strlen(s);
	if (xput(s, n, face)) return -1;
	for (char *p = xt.s + xt.n - n; p < xt.s + xt.n; p++) if (*p == '\n' || *p == '\r') *p = ' ';
	return 0;
}

static void xfaces(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	(void)b;
	memset(f, FACE_NONE, z - a);
	if (a < xf.n) memcpy(f, xf.s + a, (z < xf.n ? z : xf.n) - a);
}

/* a line for node id: indented, its first words in their face */
static int xline(int id, int ind, const char *s, int face)
{
	static const char sp[] = "                                                                ";
	if ((nxl == capxl && !(xl = realloc(xl, (capxl = capxl ? 2 * capxl : 256) * sizeof *xl))) || xput(sp, (size_t)(ind < 64 ? ind : 64), FACE_NONE) || xput(s, strlen(s), face)) return -1;
	xl[nxl++] = id;
	return 0;
}

/* node i's icon and a blank (Davy 2026-12-21: "good informative icons in
   the object explorer"): Nerd Font glyphs, as oil's column; the server's
   product, folders shut or open (SSMS's yellow), and an object's kind */
static int xicon(size_t i, char folder)
{
	static const char k[] = "sPO2CDYdctvpf";
	static const char *const g[] = {   /* SQL Server (a blue cylinder, as Davy drew it 2026-12-21), PostgreSQL's elephant, Oracle's red O, Db2 for i's machine (green, as its 5250 screens), ClickHouse's columns (yellow, its logo's), a folder, the system databases', a database, a schema, a table, view, procedure, function */
		"\xee\x9c\x86 ", "\xee\x9d\xae ", "\xf3\xb0\xab\xbc ", "\xf3\xb0\x92\x8b ", "\xf3\xb0\x84\xa8 ", "\xf3\xb0\x89\x8b ", "\xf3\xb1\x81\xbf ", "\xf3\xb0\x86\xbc ", "\xf3\xb0\x99\x85 ",
		"\xf3\xb0\x93\xab ", "\xf3\xb1\x82\x94 ", "\xf3\xb0\xaf\x82 ", "\xf3\xb0\xa1\xb1 ",
	};
	static const unsigned char f[] = { FACE_FUNCTION, FACE_FUNCTION, FACE_VARIABLE_BUILTIN, FACE_STRING, FACE_TYPE, FACE_TYPE, FACE_TYPE, FACE_CONSTANT, FACE_MODULE, FACE_STRING, FACE_CONSTANT_BUILTIN, FACE_KEYWORD, FACE_FUNCTION };
	char kind = X[i].kind == 'o' ? X[i].ch && strchr("PF", folder) ? "vt"[folder == 'F'] : (char)tolower((unsigned char)folder) : strchr("TVPF", X[i].kind) ? 'D' : X[i].kind != 's' ? X[i].kind : X[i].pg ? 'P' : X[i].ora ? 'O' : X[i].db2 ? '2' : X[i].ch ? 'C' : 's';
	size_t j = (size_t)(strchr(k, kind) - k);   /* every kind but a group's, which xshow draws itself */
	const char *c = kind == 'D' && X[i].open ? "\xf3\xb0\x9d\xb0 " : g[j];   /* a folder open */
	return xput(c, strlen(c), f[j]);
}

/* The tree drawn again (Neovim's nvim-tree redraw): a node shows when its
   ancestors are open; the cursor stays on its node, or the nearest one
   above that is left */
static void xshow(void)
{
	Buf *b = xbuf ? core_buf_find(E, xbuf) : NULL;
	if (!b) return;
	if (!xcur) xcur = xon();
	long cur = xat(xcur);
	xcur = 0;
	size_t line = 0;
	int r = 0, shut = INT_MAX;
	char d[NAME + 64], folder = 0;   /* the last folder of objects: an object's kind (xup would make 10,000 tables quadratic) */
	xt.n = xf.n = nxl = 0;
	for (size_t i = 0; !r && i < nX; i++) {
		Node *x = &X[i];
		if (x->depth > shut) continue;
		shut = x->kind == 'g' || x->open ? INT_MAX : x->depth;
		if ((long)i <= cur) line = nxl;
		if (x->kind == 'g') { r = xline(x->id, 0, "", 0) || xword(xname(i), FACE_MARKUP_HEADING) || xput("\n", 1, 0); continue; }
		int ind = 2 * (x->depth - 1);
		if (strchr("TVPF", x->kind)) folder = x->kind;
		char n[32] = "";
		if (strchr("TVPF", x->kind) || (x->kind == 'D' && (x->st == 2 || x->n))) snprintf(n, sizeof n, " (%d)", x->n);
		const char *nm = xname(i), *dot = x->kind == 'o' ? strchr(nm, '.') : NULL;
		r = xline(x->id, ind, xleaf(i) ? "  " : x->open ? "\xe2\x96\xbe " : "\xe2\x96\xb8 ", FACE_COMMENT) || xicon(i, folder)
			|| (dot && xput(nm, (size_t)(dot + 1 - nm), FACE_COMMENT))
			|| xword(dot ? dot + 1 : nm, x->kind == 's' ? COLOR[(int)x->color].dot : FACE_NONE)
			|| (x->kind == 's' && (xput("  ", 2, 0) || xword(about(nm + strlen(nm) + 1, nm, d, sizeof d, 0), FACE_COMMENT)))
			|| xput(n, strlen(n), FACE_NUMBER) || xput("\n", 1, 0);
		if (!r && x->st < 0) r = xline(x->id, ind + 2, "\xe2\x9c\x97 ", FACE_DIAG_ERROR) || xword(xs.s + x->err, FACE_DIAG_ERROR) || xput("\n", 1, 0);
		else if (!r && x->open && (x->st == 1 || x->st == 3)) r = xline(x->id, ind + 2, "\xe2\x80\xa6 loading\n", FACE_COMMENT);
	}
	if (r) { xt.n = xf.n = nxl = 0; core_msg(E, "sql: out of memory"); }
	core_buf_fill(E, b, xt.s ? xt.s : "", xt.n, line);
}

/* The servers as the connections file has them now, under its groups,
   each with its Databases folder; a server whose line is as it was keeps
   its subtree and connections (pgAdmin's tree lives for the run), one
   whose line changed or went loses them.  Read at each F8 that opens the
   explorer and on R on a group or a server. */
static int xroots(void)
{
	Str names = { 0 };
	Node *old = X;
	size_t no = nX;
	int r = 0, first = xid;
	X = NULL, nX = capX = 0;
	lookup("", NULL, NULL, &names);
	for (const char *a = names.s, *z = a + names.n; !r && a < z; a = nxt(a)) {
		const char *nm = a + 1, *rec = nm + strlen(nm) + 1;
		size_t j = 0, e;
		if (*a == 'g') { r = xadd(nX, 0, 'g', nm, 0, 2); continue; }
		while (j < no && (old[j].kind != 's' || old[j].color != *a - '0' || strcmp(xs.s + old[j].name, nm) || strcmp(xs.s + old[j].name + strlen(nm) + 1, rec))) j++;
		for (e = j + 1; e < no && old[e].depth > 1; e++) ;
		if (j < no) { if (!(r = xgrow(e - j))) memcpy(X + nX, old + j, (e - j) * sizeof *X), nX += e - j; continue; }
		r = xadd(nX, 1, 's', nm, 1, 2) || str_add(&xs, rec, strlen(rec) + 1) || xadd(nX, 2, 'D', strchr("od", *rec) ? "Schemas" : "Databases", 0, 0);
		for (size_t k = nX - 2; !r && k < nX; k++) X[k].pg = *rec == 'p', X[k].ora = *rec == 'o', X[k].db2 = *rec == 'd', X[k].ch = *rec == 'c', X[k].color = (char)(*a - '0');
	}
	free(old), str_free(&names);
	for (Xc *c = XC, *nc; c; c = nc) {   /* a connection whose server was not kept */
		size_t sn = strcspn(c->key, "/"), j = 0;
		nc = c->next;
		while (j < nX && (X[j].kind != 's' || X[j].id > first || strlen(xname(j)) != sn || strncmp(xname(j), c->key, sn))) j++;
		if (j == nX) xclose(c);
	}
	return r;
}

/* R on node i: read again, the nodes open below it opened again as they
   come; a read still logging in or out for it is dropped, its connection
   dialled anew (a server that never answers: SqlExplore.tla's Fresh) */
static void xrefresh(size_t i)
{
	char k[NAME];
	xkeep.n = 0;
	for (size_t j = i + 1, e = xend(i); j < e; j++) if (X[j].open && (xpath(j) || str_add(&xkeep, xp.s, xp.n))) break;
	xkey(i, k);
	Xc *c = xconn(k);
	if (c && (!c->ready || c->id == X[i].id)) xclose(c);   /* the nodes it was to read stay asked */
	xprune(i), X[i].st = 0;   /* its count stays until the read gives it */
	xask(i, 1);
}

/* F8: the explorer shown docked left (SSMS's), its window entered when
   shown elsewhere, closed when it is the current one */
static int xtoggle(Editor *e)
{
	long w = xbuf ? core_buf_shown(e, xbuf) : 0;
	if (w && e->buf->nr == xbuf)   /* core_close() goes back to the window F8 came from */
		return e->wins->next ? core_close(e, 0) : (core_msg(e, "sql: the explorer is the only window"), 0);
	if (w) return core_win_goto(e, 'w', w);
	if (xroots()) return core_msg(e, "sql: out of memory"), -1;
	static ToolPane pane = { .how = 'H', .usual = 40 };
	if (core_pane(e, &xbuf, &pane, 1)) return -1;
	e->buf->nonumber = e->buf->nomodifiable = e->buf->nofile = 1;
	e->buf->faces = xfaces, e->buf->status = "Objects";
	xshow();
	return 0;
}

/* a key in the explorer: l and Enter open, h closes or goes up, Enter
   closes an open node, R reads again (an object: its folder; the system
   databases: the databases; a server: the file, then its databases; a
   group: the file) */
static int xkeyed(Editor *e, int key)
{
	long i = xat(xon()), p = i >= 0 ? xup((size_t)i, 0) : -1;
	if (i < 0) return 1;
	Node *x = &X[i];
	xcur = x->id;
	long sv;
	if (key == 'R') xhere.n = 0;   /* an older R's place goes */
	if (key == 'R' && (sv = xup((size_t)i, 's')) >= 0) reread(xname((size_t)sv));
	if (key == 'R' && (x->kind == 'g' || x->kind == 's')) {   /* the cursor on the line of that name, made anew */
		char k = x->kind;
		size_t o = x->name;   /* xs only grows */
		if (xroots()) core_msg(e, "sql: out of memory");
		for (i = 0; i < (long)nX && (X[i].kind != k || strcmp(xname((size_t)i), xs.s + o)); i++) ;
		if (i < (long)nX && (xcur = X[i].id, k == 's')) xrefresh((size_t)i + 1);   /* its databases */
	} else if (key == 'R' && (x->kind == 'o' || x->kind == 'Y')) {   /* its parent read, the cursor there until it comes back */
		if (!xpath((size_t)i) && !str_add(&xhere, xp.s, xp.n)) xcur = X[p].id;
		xrefresh((size_t)p);
	} else if (key == 'R') xrefresh((size_t)i);
	else if (key == 'h' && (!x->open || xleaf((size_t)i))) xcur = p >= 0 ? X[p].id : xcur;
	else if (key == 'h' || (key == KEY_ENTER && x->open)) x->open = 0;
	else if (!xleaf((size_t)i)) {
		x->open = 1;
		if (!x->st || x->st < 0) xask((size_t)i, 1);
	}
	xshow();
	return 1;
}

/* node i's place to query, as :Connect names it: its server and, on a
   database or below one, that database; its length, -1 none (a group) */
static int xwhere(long i, char nm[NAME])
{
	long s = i >= 0 ? xup((size_t)i, 's') : -1, d = s >= 0 && !X[i].ora && !X[i].db2 ? xup((size_t)i, 'd') : -1;   /* Oracle's and Db2 for i's are schemas of one database */
	int n = s < 0 ? -1 : snprintf(nm, NAME, "%s%s%s", xname((size_t)s), d >= 0 ? "/" : "", d >= 0 ? xname((size_t)d) : "");
	return n < NAME ? n : NAME - 1;   /* cut as written */
}

/* F5 on a selection in the explorer: the query in the window F8 came from
   compared (:Compare) on the servers and databases the selected lines are
   on, each once (Davy 2026-12-21: "Starting a compare from the explorer") */
static void xcompare(Editor *e)
{
	size_t a, z;
	char nm[NAME + 1];
	Str v = { 0 };
	size_t last = 0;   /* the last name's start: a node's lines are together, so one name comes once */
	core_visual(e, &a, &z);
	keys_feed(e, KEY_ESC, 0);
	for (size_t l = text_line_of(e->buf->text, a), lz = text_line_of(e->buf->text, z ? z - 1 : 0); l <= lz && l < nxl; l++) {
		int w = xwhere(xat(xl[l]), nm + 1);
		if (w < 0) continue;
		size_t n = (size_t)w + 1;
		*nm = ' ';
		if (v.n - last == n && !memcmp(v.s + last, nm, n)) continue;
		if (last = v.n, str_add(&v, nm, n)) { core_msg(e, "sql: out of memory"); str_free(&v); return; }
	}
	if (str_add(&v, "", 1)) core_msg(e, "sql: out of memory");
	else if (core_win_goto(e, 'p', 1)) core_msg(e, "sql: F5 in the explorer compares the query of the window F8 came from: there is none");
	else sql_compare(e, v.s + (v.n > 1));
	str_free(&v);
}

/* a query buffer for an explorer key on node i: path (NULL: SSMS's next
   SQLQueryN.sql, unsaved as SSMS's) holding text, on i's server and the
   database it is in, in the window F8 came from or a split beside it
   when that is the explorer or results (left to show).  0 made, 1 path
   was there (opened as it is), -1 none (Davy 2026-12-21: "a key for new
   query") */
static int xopen(Editor *e, long i, const char *path, const char *text)
{
	char nm[NAME], q[32];
	struct stat st;
	if (xwhere(i, nm) < 0) return core_msg(e, "sql: New Query opens on a server: the cursor on one, or below it"), -1;
	for (int k = 1; !path; k++) snprintf(q, sizeof q, "SQLQuery%d.sql", k), path = core_buf_path(e, q) || !stat(q, &st) ? NULL : q;
	Buf *b = core_buf_path(e, path);
	int there = (b && core_buf_find(e, b->nr)) || !stat(path, &st);   /* one :bd deleted (nodef's) is made anew */
	if (((void)core_win_goto(e, 'p', 1), (xsplit = e->buf->nonumber) && core_new(e, 1)) || core_edit_file(e, path, 0)) return -1;
	if (there) return core_msg(e, "sql: %s is there already: opened, not replaced", path), 1;
	if (*text) core_buf_fill(e, e->buf, text, strlen(text), 0);
	return sql_connect(e, nm) ? -1 : 0;
}

static int xsel;   /* the object s's menu is for */
/* a table's, view's, procedure's and function's scripts, by scr's index; Oracle's table's, view's, package's and routine's; Db2 for i's; ClickHouse's table's, view's, materialized view's and dictionary's */
static const char *const xmenu[] = { "12346", "016", "056", "06", "012346", "016", "06", "056", "012346", "016", "056", "056", "012346", "016", "016", "016" };
static const char *xitems(size_t f) { return xmenu[strchr("TVPF", X[f].kind) - "TVPF" + 4 * (X[f].ora + 2 * X[f].db2 + 3 * X[f].ch)]; }   /* folder f's */

/* script c of scr for object i in a query buffer of its own whose text
   becomes it, in place of the object's name: CREATE OR ALTER's named for
   the object, as gd in a query names one; the others SSMS's SQLQueryN */
static void xscript(Editor *e, long i, int c)
{
	const char *q = xname((size_t)i) + strlen(xname((size_t)i)) + 1;
	char path[PATH_MAX], t[NAME + 2];
	Sess *s;
	if (!c) defpath(path, NULL, q);
	snprintf(t, sizeof t, "%s\n", q);   /* a line, as a file's (core_buf_fill) */
	if (!xopen(e, i, c ? NULL : path, t) && (s = sess(e->buf->nr, 0)) && (askof = X[xup((size_t)i, 0)].kind, !ask(s, e->buf, 0, strlen(q), scr[c][1], scr[c][2], scr[c][3], scr[c][4], scr[c][5], 1))) s->into = 1 + xsplit;   /* the whole name (a function's arguments too) */
}

static void xpicked(Editor *e, int k)   /* item k of s's menu */
{
	long i = xat(xsel);
	E = e;
	if (i >= 0) xscript(e, i, xitems((size_t)xup((size_t)i, 0))[k] - '0');
}

/* a key on an object in the explorer, an SSMS menu item each (the SQL
   plan's PR 3): Enter on a table or view runs its first 1000 rows
   (Select Top 1000 Rows), K describes it (sp_help), gd opens a view's,
   procedure's or function's definition to edit (Modify), s offers its
   scripts (Script As), each in a query buffer of its own on its
   database; Enter elsewhere is the tree's.  The name as its server
   quotes it (xread) */
static int xact(Editor *e, int key)
{
	long i = xat(xon()), f = i >= 0 && X[i].kind == 'o' ? xup((size_t)i, 0) : -1;
	const char *q = f >= 0 ? xname((size_t)i) + strlen(xname((size_t)i)) + 1 : "", *m = f >= 0 ? xitems((size_t)f) : "", *v[8];
	char t[NAME + 48];
	int n = 0;
	if (key == KEY_ENTER && (f < 0 || !strchr(X[i].ch ? "TVPF" : "TV", X[f].kind))) return xkeyed(e, key);
	snprintf(t, sizeof t, key != KEY_ENTER ? "%s\n" : X[i].pg || X[i].ch ? "SELECT * FROM %s LIMIT 1000;\n" : X[i].ora || X[i].db2 ? "SELECT * FROM %s FETCH FIRST 1000 ROWS ONLY;\n" : "SELECT TOP (1000) * FROM %s;\n", q);
	if (key == 'K' && f >= 0 && X[i].pg && strchr("PF", X[f].kind)) return core_msg(e, "sql: K describes PostgreSQL's tables and views (as psql's \\d); gd opens a function's or procedure's definition"), 1;
	if (f < 0 || (key == 'g' && *m != '0'))   /* a table's on Oracle too, as in a query */
		return core_msg(e, key == 'K' ? "sql: K describes a table, view, procedure or function: the cursor on one" : key == 's' ? "sql: s scripts a table, view, procedure or function: the cursor on one"
			: "sql: gd opens a view's, procedure's or function's definition: the cursor on one"), 1;
	if (key == 'g') return xscript(e, i, 0), 1;
	if (key != 's') return xopen(e, i, NULL, t) || (askof = key == 'K' ? X[f].kind : 0, 0) || sql_key(e, key == 'K' ? 'K' : KEY_F5);
	while (m[n]) v[n] = scr[m[n] - '0'][0], n++;
	snprintf(t, sizeof t, "Script %s as", xname((size_t)i));
	xsel = X[i].id;
	return tools_select(e, t, v, n, xpicked), 1;
}

/* Ctrl-C in the explorer: every read under way ends, its nodes failed */
static int xstop(void)
{
	int n = 0;
	for (Xc *c = XC, *nc; c; c = nc) nc = c->next, n += !c->ready || c->id ? (xdrop(c, NULL), 1) : 0;
	if (n) xshow();
	return n;
}
