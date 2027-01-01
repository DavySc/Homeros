/* Row counts inside a query (flow.h): the clauses found in the lexer's
   tokens (tsql.h), and the text up to the end of each one counted. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "flow.h"
#include "grid.h"
#include "net.h"
#include "tsql.h"

typedef struct {
	TsqlRd r;
	int kind;
	const char *why;
	Str *q, *v;
	size_t w0, w1;       /* the WITH before the SELECT being read, none when equal */
	size_t p, e, end;    /* the token read, the end of the one before it */
	int k;
	char w[16];          /* a word's text ("" for a longer one, or none) */
	int from, was;       /* the token before is FROM, JOIN or APPLY; DISTINCT */
	int trim;            /* 1 after TRIM, 2 in its brackets before their FROM, more in brackets there */
	int var, bad;        /* it reads a table variable; no memory */
	int two;             /* not one whole statement: a word that starts another (until), a quote or bracket left open */
	int acts;            /* it takes a sequence's next number, or sends a query to another server */
} Flow;

static int punct(Flow *f, int c) { return f->k == TQ_PUNCT && tsql_byte(&f->r, f->p) == c; }

static int is(const Flow *f, const char *w) { return !strcasecmp(f->w, w); }

/* the word is one of l's, each between blanks */
static int in(const Flow *f, const char *l)
{
	size_t n = strlen(f->w);
	for (const char *p = l; n && (p = strchr(p, ' ')) && *++p;) if (!strncasecmp(p, f->w, n) && p[n] == ' ') return 1;
	return 0;
}

/* the end of PostgreSQL's $tag$..$tag$ string at p, 0 when none is there */
static size_t dollar(Flow *f, size_t p, size_t z)
{
	size_t n = 1, k;
	if (f->kind != 'p' || tsql_byte(&f->r, p) != '$') return 0;
	for (int c; p + n < z && (c = tsql_byte(&f->r, p + n)) != '$'; n++) if (c < 0x80 && !isalnum(c) && c != '_') return 0;
	n++;
	for (size_t e = p + n; e + n <= z; e++) {
		for (k = 0; k < n && tsql_byte(&f->r, e + k) == tsql_byte(&f->r, p + k); k++) {}
		if (k == n) return e + n;
	}
	return 0;
}

/* the next token before z that is no blank or comment; 0 none */
static int get(Flow *f, size_t z)
{
	int from = f->from, was = f->k == TQ_WORD && is(f, "distinct"), next = is(f, "next");
	for (f->end = f->e;; ) {
		size_t p = f->e;
		if (p >= z || (f->e = tsql_token(&f->r, p, &f->k)) <= p) return f->e = f->end, 0;
		f->two |= f->r.open || f->e > z;   /* a string left open runs on past it */
		if (f->k == TQ_SPACE || f->k == TQ_COMMENT) continue;
		size_t s = dollar(f, p, z);
		if (s) f->e = s, f->k = TQ_STRING;
		size_t n = f->k == TQ_WORD && f->e - p < sizeof f->w ? f->e - p : 0;
		f->p = p;
		text_read(f->r.t, p, f->w, n), f->w[n] = 0;
		/* @t's rows are its batch's; @x.nodes() is a value's */
		f->var |= from && f->k == TQ_VAR && tsql_byte(&f->r, p) == '@' && tsql_byte(&f->r, f->e) != '.';
		f->acts |= (next && is(f, "value")) || in(f, " nextval openquery openrowset opendatasource ");
		f->was = was, f->from = !was && f->trim != 2 && in(f, " from join apply ");
		f->trim = is(f, "trim") ? 1 : f->trim == 1 ? 2 * punct(f, '(') : !f->trim || in(f, " select from ") ? 0 : f->trim + punct(f, '(') - punct(f, ')');
		return 1;
	}
}

/* past the ')' of the '(' just read */
static void close(Flow *f, size_t z)
{
	int d = 1;
	while (d && get(f, z)) d += punct(f, '(') - punct(f, ')');
	f->two |= d;
}

/* FOR is a table's FOR SYSTEM_TIME AS OF */
static int as_of(Flow f, size_t z) { return get(&f, z) && is(&f, "system_time"); }

static void put(Flow *f, const char *s) { f->bad |= str_addz(f->q, s); }

static void bytes(Flow *f, size_t a, size_t z)
{
	char b[4096];
	for (size_t n; a < z && !f->bad; a += n) n = text_read(f->r.t, a, b, z - a < sizeof b ? z - a : sizeof b), f->bad |= !n || str_add(f->q, b, n);
}

/* are the tables the condition why names (a name before a dot) all in the
   text [a, z), and its brackets and quotes closed */
static int joined(const Flow *f, size_t a, size_t z)
{
	Text *y = text_new(f->why, strlen(f->why));
	int all = 1, d = 0, k, l;
	if (!y) return -1;
	TsqlRd r = { .t = y }, s = { .t = f->r.t };
	for (size_t p = 0, e; all && (e = tsql_token(&r, p, &k)) > p; p = e) {
		if (k == TQ_PUNCT) d += (tsql_byte(&r, p) == '(') - (tsql_byte(&r, p) == ')'), all = d >= 0;
		d += r.open;
		if ((k != TQ_WORD && k != TQ_IDENT && k != TQ_VAR) || tsql_byte(&r, e) != '.' || (p && tsql_byte(&r, p - 1) == '.')) continue;
		char m[256], o[256];
		size_t n = e - p, b = a, c;
		all = 0;
		if (n > sizeof m) break;
		text_read(y, p, m, n);
		for (; !all && b < z && (c = tsql_token(&s, b, &l)) > b; b = c)
			all = c - b == n && l == k && (text_read(f->r.t, b, o, n), !strncasecmp(m, o, n));
	}
	text_free(y);
	return all && !d;
}

/* A SELECT being read: where its list, FROM and the clauses after it start
   (0: not there), where FROM ends, HAVING itself; the steps and q as they
   were before it and before its WHERE; or: an OR in that WHERE;
   read: its SELECT is */
typedef struct { size_t list, from, fz, where, group, hp, having, v0, wv, wq; int or, read; } Sel;

/* the step that ends at at, in the statement that starts at q0 of q: its
   number and its rows, from the clauses read so far */
static void step(Flow *f, const Sel *s, size_t q0, size_t at)
{
	size_t n = f->v->n / sizeof(FlowStep), fz = s->fz ? s->fz : at, hz = s->having ? s->hp : at;
	int all = *f->why ? joined(f, s->from, fz) : 1, groups = s->group || s->having, row = *f->why && !groups;
	if (all < 0) f->bad = 1;
	if (all < 1) return;
	if (f->q->n > q0) put(f, " union all ");
	else bytes(f, f->w0, f->w1), put(f, "\n");
	f->bad |= str_addf(f->q, "%sselect %zu n, count(*) c ", f->kind ? "" : "(", n);   /* alone in its brackets, which hold no other statement */
	/* SQL Server takes no column without a name here, and its GROUP BY
	   none by the list's number or name, as the others' may */
	if (groups) put(f, "from ("), f->kind ? bytes(f, s->list, s->from) : put(f, "select 1 x ");
	bytes(f, s->from, fz);
	if (row || s->where) put(f, "\n where ");
	if (row) put(f, "("), put(f, f->why), put(f, s->where ? "\n) and " : "\n)");
	if (s->where) put(f, "("), bytes(f, s->where, s->group ? s->group : hz), put(f, "\n)");
	if (s->group) put(f, " "), bytes(f, s->group, hz);
	/* the groups the row is in, each still made of all its rows */
	if (groups && *f->why) put(f, "\n having sum(case when "), put(f, f->why), put(f, "\n then 1 else 0 end) > 0");
	if (s->having) put(f, groups && *f->why ? " and (" : "\n having ("), bytes(f, s->having, at), put(f, "\n)");
	if (groups) put(f, "\n) q");
	if (!f->kind) put(f, "\n)");
	FlowStep v = { at, f->v->n == s->v0, groups };
	f->bad |= str_add(f->v, (const char *)&v, sizeof v);
}

/* the end of the counts from q0 of q on, with the query's OPTION (..), if any */
static void finish(Flow *f, size_t q0, size_t opt, size_t oz)
{
	if (f->q->n == q0) return;
	if (oz) put(f, " "), bytes(f, opt, oz);
	put(f, ";\n");
}

/* the steps of the SELECT from f->e to z, or of each side of a UNION, in
   one statement; and those of a SELECT after it with no ; between, in one
   of its own */
static void selects(Flow *f, size_t z)
{
	enum { NONE, LIST, FROM, WHERE, GROUP, HAVING };
	Sel s = { .v0 = f->v->n };
	/* run: where the words before JOIN start; opt: OPTION (MAXRECURSION 0) */
	size_t q0 = f->q->n, run = 0, opt = 0, oz = 0;
	/* on: JOINs without their ON yet; how: a CROSS or NATURAL (1), an
	   OUTER (2) among run's words */
	int st = NONE, cases = 0, between = 0, on = 0, how = 0, dot = 0, more;
	do {
		more = get(f, z);
		int key = more && f->k == TQ_WORD && !dot;
		size_t at = f->end;
		dot = more && punct(f, '.');
		if (more && punct(f, '(')) { close(f, z), run = 0; continue; }
		if (key && (cases || is(f, "case"))) { cases += is(f, "case") - is(f, "end"); continue; }
		int side = key && in(f, " union except intersect minus "), to = st;
		if (more && punct(f, ';')) more = 0;
		int again = key && s.read && is(f, "select");   /* another statement, with no ; between */
		if (!more || side || again) to = NONE;
		else if (key && st == LIST) to = is(f, "from") && !f->was ? FROM : LIST;   /* not IS DISTINCT FROM's */
		else if (key && st > LIST)
			to = in(f, " order limit offset fetch window option ") || (f->kind == 'o' && st != FROM && in(f, " start connect "))   /* right after FROM they are part of it */
				|| (is(f, "for") && !as_of(*f, z)) ? NONE
				: is(f, "where") ? WHERE : is(f, "group") ? GROUP : is(f, "having") ? HAVING : st;
		if (key && !f->kind && is(f, "option")) {
			Flow g = *f;
			if (get(&g, z) && punct(&g, '(')) close(&g, z), opt = f->p, oz = g.e;
		}
		if (to != st || again) {
			if (st == WHERE && s.or) f->q->n = s.wq, f->v->n = s.wv;   /* one condition, whole */
			if (st > LIST) step(f, &s, q0, at);
			if (st == FROM) s.fz = at;
			if (to == FROM) s.from = f->p;
			if (to == WHERE) s.where = f->e, s.wv = f->v->n, s.wq = f->q->n;
			if (to == GROUP) s.group = f->p;
			if (to == HAVING) s.hp = f->p, s.having = f->e;
			if (side || again) s = (Sel){ .v0 = f->v->n };
			st = to, run = 0;
			if (!again) continue;
			finish(f, q0, opt, oz), q0 = f->q->n, opt = oz = 0;
			f->w0 = f->w1;
		}
		if (key && st == NONE && is(f, "select")) st = LIST, s.list = f->p, s.read = 1;
		if (key && st == WHERE) {
			if (is(f, "between")) between++;
			else if (is(f, "or")) s.or = 1;
			else if (is(f, "and") && between) between--;
			else if (is(f, "and")) step(f, &s, q0, at);
		}
		if (st != FROM) continue;
		if (key && in(f, " inner left right full cross natural outer loop hash merge remote exception ")) {
			if (!run) run = at, how = 0;
			how |= is(f, "cross") || is(f, "natural") ? 1 : is(f, "outer") ? 2 : 0;
			continue;
		}
		int join = key && is(f, "join"), apply = key && run && how && is(f, "apply");
		/* a table ends once each JOIN has its ON (a JOIN b JOIN c ON .. ON ..) */
		if ((join || apply || punct(f, ',')) && !on) step(f, &s, q0, run ? run : at);
		f->from |= punct(f, ',');
		on += join && !(run && how & 1);
		on -= on && key && (is(f, "on") || is(f, "using"));
		run = 0;
	} while (more);
	finish(f, q0, opt, oz);
}

/* are the names [a, z) and [b, y) the same, each in [..] or "..", or not */
static int same(Flow *f, size_t a, size_t z, size_t b, size_t y)
{
	int c = tsql_byte(&f->r, a), d = tsql_byte(&f->r, b);
	if (c == '[' || c == '"') a++, z--;
	if (d == '[' || d == '"') b++, y--;
	if (z <= a || y <= b || z - a != y - b) return 0;
	for (; a < z; a++, b++) if (tolower(tsql_byte(&f->r, a)) != tolower(tsql_byte(&f->r, b))) return 0;
	return 1;
}

/* the query [a, z) of a WITH, named [n, nz), reads its own rows (never
   PostgreSQL's without RECURSIVE), or has a WITH of its own */
static int own(Flow f, size_t n, size_t nz, size_t a, size_t z)
{
	f.e = a;
	int more = get(&f, z);
	if (more && is(&f, "with")) return 1;
	for (; more && f.kind != 'p'; more = get(&f, z)) if ((f.k == TQ_WORD || f.k == TQ_IDENT) && same(&f, n, nz, f.p, f.e)) return 1;
	return 0;
}

long flow(const Text *t, size_t a, size_t z, int kind, const char *why, Str *q, Str *v)
{
	Flow f = { .r = { .t = t }, .kind = kind, .why = why, .q = q, .v = v, .w0 = a, .w1 = a, .e = a };
	int with = 0, all = 0;
	v->n = 0;
	/* past what is before the query (INSERT INTO t, CREATE VIEW v AS); a
	   table's hints are WITH (..) */
	while (!with && get(&f, z) && !is(&f, "select")) {
		if (punct(&f, '(')) close(&f, z);
		if (!is(&f, "with")) continue;
		Flow g = f;
		with = get(&g, z) && !punct(&g, '(');
	}
	f.e = with ? f.e : a, f.w0 = f.w1 = with ? f.p : a;
	/* WITH name (columns) AS MATERIALIZED (query), ..: each query with the
	   ones before it only, since its own name may be a table's in it; none of
	   one that reads its own rows: PostgreSQL's say RECURSIVE */
	for (; with && !f.bad; with = punct(&f, ',')) {
		if (get(&f, z) && kind == 'p' && is(&f, "recursive")) all = 1, get(&f, z);
		size_t n = f.p, nz = f.e;
		if (get(&f, z) && punct(&f, '(')) close(&f, z), get(&f, z);
		while (get(&f, z) && !punct(&f, '(')) f.two |= !kind;
		Flow g = f;
		close(&f, z);
		if (!all && !own(g, n, nz, g.e, f.p)) selects(&g, f.p), f.bad = g.bad;
		f.w1 = f.e;
		if (!get(&f, z)) break;
	}
	f.e = f.w1;
	selects(&f, z);
	if (f.two) q->n = v->n = 0;
	return f.bad ? -1 : f.var ? -2 : (long)(v->n / sizeof(FlowStep));
}

/* the word is one of l's; RETURNING and USING are names on SQL Server */
static int stop(const Flow *f, const char *l) { return in(f, l) && (f->kind || !in(f, " returning using ")); }

/* from the token just read to the next of the words l outside brackets, or
   to the statement's end: 0 there; with ",..", to a comma too; two when
   another statement of SQL Server's with a FROM or WHERE of its own, which
   needs no ; before it, starts before it (any other the server refuses,
   inside the preview's brackets) */
static int until(Flow *f, size_t z, int more, const char *l)
{
	for (int dot = 0; more && !punct(f, ';') && !(*l == ',' && punct(f, ',')) && (dot || f->was || f->k != TQ_WORD || !stop(f, l)); more = get(f, z)) {
		f->two |= !dot && !f->kind && f->k == TQ_WORD && in(f, " select insert update delete merge create alter ");
		dot = punct(f, '.');
		if (punct(f, '(')) close(f, z);
	}
	return more && !punct(f, ';');
}

typedef struct { size_t a, z, last; } Name;   /* a name's text; its last part's start */

/* the name (dbo.[a b]) at the token just read, and past it: more to read */
static int name(Flow *f, size_t z, Name *m)
{
	int more = 1;
	*m = (Name){ f->p, f->e, f->p };
	while (more && (f->k == TQ_WORD || f->k == TQ_IDENT || f->k == TQ_VAR)) {
		m->last = f->p, m->z = f->e;
		if (!(more = get(f, z)) || !punct(f, '.')) break;
		while ((more = get(f, z)) && punct(f, '.')) {}   /* tempdb..#t */
	}
	return more;
}

/* an [AS] alias at the token just read, into m, and past it: more to read */
static int alias(Flow *f, size_t z, int more, Name *m)
{
	if (more && is(f, "as")) more = get(f, z);
	if (!more || (f->k != TQ_IDENT && (f->k != TQ_WORD || stop(f, " set output from where using option returning with on join inner left right full cross outer natural tablesample pivot unpivot for values ")))) return more;
	*m = (Name){ f->p, f->e, f->p };
	return get(f, z);
}

/* do a and b name one table: 0 no, 1 yes, -1 it depends on more than their
   text (s2.t is not t, which is dbo.t as far as this knows) */
static int one(Flow *f, const Name *a, const Name *b)
{
	const Name *l = a->last > a->a ? a : b, *s = l == a ? b : a;   /* s: the one with no schema, if one has none */
	char q[8] = { 0 };
	size_t n = l->last - l->a;
	if (!same(f, a->last, a->z, b->last, b->z)) return 0;
	if (s->last > s->a) return same(f, a->a, a->z, b->a, b->z) ? 1 : -1;
	if (n < sizeof q) text_read(f->r.t, l->a, q, n);
	return !n || !strcasecmp(q, "dbo.") || !strcasecmp(q, "[dbo].") ? 1 : -1;
}

/* the table the statement changes, named m, in SQL Server's FROM from f->e
   to z: m becomes the name it has there; 0 when it is not there, -1 when it
   may be more than one of them */
static int target(Flow f, size_t z, Name *m)
{
	Name was = *m;
	int found = 0, plain = 0, at = 1;   /* plain: one with no alias; at: a table comes next */
	for (int more = get(&f, z); more;) {
		Flow g = f;
		Name t = { 0 }, as = { 0 };
		int in = punct(&f, '(');
		if (in && at && get(&g, z) && !is(&g, "select") && !is(&g, "values")) { more = get(&f, z); continue; }   /* a join in brackets */
		if (in) close(&f, z);
		if (!at) { at = !in && (f.from || punct(&f, ',')), more = get(&f, z); continue; }
		more = alias(&f, z, in ? get(&f, z) : name(&f, z, &t), &as), at = more && (f.from || punct(&f, ','));
		if (at) more = get(&f, z);
		if (as.z && same(&f, as.a, as.z, was.a, was.z)) return *m = as, 1;
		int k = one(&f, &t, &was);
		if (k > 0 && !as.z) plain = 1, *m = t;
		else if (k) found = found || k < 0 ? -1 : 1, *m = plain ? *m : as.z ? as : t;
	}
	return plain ? 1 : found;
}

/* q: " as " and the name of the column [a, z)'s new value */
static void newname(Flow *f, size_t a, size_t z)
{
	int c = tsql_byte(&f->r, a), in = c == '[' || c == '"', q = f->kind || c == '"';
	put(f, q ? " as \"new " : " as [new "), bytes(f, a + (size_t)in, z - (size_t)in), put(f, q ? "\", " : "], ");
}

int preview(const Text *t, size_t a, size_t z, int kind, Str *q)
{
	enum { NONE = -3, ODD = -4 };
	Flow f = { .r = { .t = t }, .kind = kind, .q = q, .e = a };
	Name m, by, col;
	size_t top = 0, topz = 0, tz, fa = 0, fz = 0, wa = 0, wz = 0, oa = 0, oz = 0;
	q->n = 0;
	int more = get(&f, z);
	if (more && is(&f, "with")) more = until(&f, z, more, " update delete merge insert select ");
	int joined = 0, upd = more && is(&f, "update");
	if (!upd && !(more && is(&f, "delete"))) return NONE;
	/* SQL Server runs a statement behind another with no ; between: inside
	   brackets there can only be the one query, whatever was copied (a ')' of
	   none in it leaves the batch one too many, or a '(' open: two) */
	bytes(&f, a, f.p), put(&f, kind ? "select " : "(select ");
	more = get(&f, z);
	if (!kind && is(&f, "top")) {
		top = f.p;
		if (!get(&f, z) || (f.k != TQ_NUMBER && f.k != TQ_VAR && !punct(&f, '('))) return ODD;
		if (punct(&f, '(')) close(&f, z);
		topz = f.e, more = get(&f, z);
		if (is(&f, "percent")) topz = f.e, more = get(&f, z);
	}
	if (!upd && more && is(&f, "from")) more = get(&f, z);
	size_t ta = f.p;
	if (kind == 'p' && is(&f, "only")) more = get(&f, z);
	if (!more || (f.k != TQ_WORD && f.k != TQ_IDENT && f.k != TQ_VAR)) return ODD;
	f.var |= tsql_byte(&f.r, f.p) == '@';
	more = name(&f, z, &m), tz = m.z;
	if (!kind && more && is(&f, "with") && get(&f, z) && punct(&f, '(')) close(&f, z), more = get(&f, z);   /* its locks are the change's */
	by = (Name){ 0 };
	if (kind) more = alias(&f, z, more, &by);
	if (by.z) tz = by.z, m = by;
	Flow s = f;   /* at SET */
	if (upd && !(more && is(&f, "set"))) return ODD;
	size_t was = f.p;
	more = until(&f, z, upd ? get(&f, z) : more, " output from using where option returning ");
	if (!upd && f.p != was) return ODD;
	if (more && is(&f, "output")) more = until(&f, z, more, " from where option ");
	if (more && (is(&f, "from") || is(&f, "using"))) {
		fa = f.e;
		Flow g = f;
		more = until(&f, z, get(&f, z), " where option returning "), fz = f.end;
		int there = kind ? 0 : target(g, fz, &m);
		if (there < 0) return ODD;
		if (there) ta = tz = 0;
		for (joined = tz > 0; !joined && get(&g, fz);) joined = in(&g, " join apply ") || punct(&g, ',');
	}
	if (more && is(&f, "where")) {
		wa = f.e, more = get(&f, z);
		if (more && is(&f, "current")) return ODD;   /* a cursor's row */
		more = until(&f, z, more, " option returning "), wz = f.end;
	}
	if (more && is(&f, "option")) {
		oa = f.p;
		if (!get(&f, z) || !punct(&f, '(')) return ODD;
		close(&f, z), oz = f.e, more = get(&f, z);
	}
	if (more && is(&f, "returning")) more = until(&f, z, more, "");
	if (f.two || f.acts || (more && !punct(&f, ';')) || get(&f, z)) return ODD;
	if (top) bytes(&f, top, topz), put(&f, " ");
	if (joined) {   /* one row matched twice gets one of its new values, no telling which */
		put(&f, "count(*) over (partition by "), bytes(&f, m.a, m.z);
		if (kind) put(&f, ".tableoid, "), bytes(&f, m.a, m.z), put(&f, ".ctid) as matches, ");
		else put(&f, ".%%physloc%%) as matches, ");
	}
	for (int on = upd; on; on = punct(&s, ',')) {
		if (!get(&s, z) || tsql_byte(&s.r, s.p) == '@' || !name(&s, z, &col) || s.k != TQ_OP || tsql_byte(&s.r, s.e - 1) != '=') return ODD;   /* (a, b) = .., @v = .., a[1] = .., a.write(..) */
		size_t op = s.p, eq = s.e - 1;
		int more = get(&s, z), n = more && is(&s, "default");
		size_t e = s.p;
		more = until(&s, z, more, ", output from where option returning ");
		bytes(&f, m.a, m.z), put(&f, "."), bytes(&f, col.last, col.z), put(&f, ", ");
		if (n) put(&f, "'DEFAULT'");
		else {
			if (op < eq) bytes(&f, m.a, m.z), put(&f, "."), bytes(&f, col.last, col.z), put(&f, " "), bytes(&f, op, eq), put(&f, " ");
			put(&f, "("), bytes(&f, e, s.end), put(&f, "\n)");
		}
		newname(&f, col.last, col.z);
	}
	bytes(&f, m.a, m.z), put(&f, ".*\nfrom "), bytes(&f, ta, tz);
	if (fa) put(&f, tz ? ", " : ""), bytes(&f, fa, fz);
	if (wa) put(&f, "\nwhere"), bytes(&f, wa, wz);
	if (!kind) put(&f, "\n)");
	if (oa) put(&f, "\n"), bytes(&f, oa, oz);
	return f.bad ? -1 : f.var || s.var ? -2 : 0;
}

/* is the name [a, z), in [..] or "..", or not, s */
static int called(Flow *f, size_t a, size_t z, const char *s)
{
	char b[256];
	int c = tsql_byte(&f->r, a);
	size_t in = c == '[' || c == '"', n = strlen(s);
	return z - a == n + 2 * in && n < sizeof b && text_read(f->r.t, a + in, b, n) == n && !strncasecmp(b, s, n);
}

/* [a, z) into q, each dbo.t of h's as t; the tables it names are used */
static void over(Flow f, size_t a, size_t z, FlowTable *h, size_t n)
{
	size_t p = 0, e = 0;
	int c = 0;   /* 1 after a name's first part, 2 after its dot */
	for (f.e = a; get(&f, z);) {
		int id = f.k == TQ_WORD || f.k == TQ_IDENT;
		if (id && c < 3)
			for (size_t i = 0; i < n; i++) {
				if (!called(&f, f.p, f.e, h[i].name) || (c == 2 ? !called(&f, p, e, h[i].schema) : !h[i].bare)) continue;
				h[i].used = 1;
				if (c == 2) bytes(&f, a, p), a = f.p;
			}
		if (id && c < 2) p = f.p, e = f.e;
		c = punct(&f, '.') ? (c == 1 ? 2 : 3) : id && c < 2;   /* 3: after a later dot */
	}
	bytes(&f, a, z);
}

int flow_over(const Text *t, size_t a, size_t z, int kind, const char *made, FlowTable *h, size_t n, int cols, Str *q)
{
	enum { ODD = -3, TAKEN = -4 };
	Flow f = { .r = { .t = t }, .kind = kind, .q = q, .e = a };
	int more = get(&f, z), with = more && is(&f, "with"), own = 0, all = 0, top = 0;
	size_t w = f.e, m = f.p, order = 0, opt = 0, oz = 0;
	/* its own WITH, all of it as the grammar has it: SQL Server would run a statement in it */
	for (int next = with; next; next = punct(&f, ',')) {
		if (get(&f, z) && kind == 'p' && is(&f, "recursive")) all = 1, w = f.e, get(&f, z);
		for (size_t i = 0; i < n; i++) own |= called(&f, f.p, f.e, h[i].name);
		if (get(&f, z) && punct(&f, '(')) close(&f, z), get(&f, z);
		if (!is(&f, "as")) return ODD;
		while ((more = get(&f, z)) && kind && !punct(&f, '(')) {}   /* MATERIALIZED */
		if (!more || !punct(&f, '(')) return ODD;
		close(&f, z), more = get(&f, z), m = f.p;
	}
	if (!more || !(is(&f, "select") || punct(&f, '('))) return ODD;
	size_t end = z;
	for (int dot = 0; more; dot = punct(&f, '.'), more = get(&f, z)) {
		if (punct(&f, '(')) close(&f, z);
		if (punct(&f, ';')) { end = f.end, f.two |= get(&f, z); break; }
		if (dot || f.k != TQ_WORD) continue;
		if (is(&f, "into") || (is(&f, "for") && !as_of(f, z))) return ODD;
		if (is(&f, "order")) order = f.p;
		top |= in(&f, " top offset ");
		if (kind || !is(&f, "option")) continue;
		opt = f.p;
		if (!get(&f, z) || !punct(&f, '(')) return ODD;
		close(&f, z), oz = f.e;
		if (get(&f, z) && (!punct(&f, ';') || get(&f, z))) return ODD;
		break;
	}
	if (f.acts || f.two) return ODD;
	if (own) return TAKEN;
	int cut = !kind && order, sub = cut && top;   /* in brackets ORDER BY goes only with TOP or OFFSET, in a FROM */
	put(&f, with || *made ? all ? "with recursive " : "with " : ""), put(&f, made);
	if (with) put(&f, *made ? ", " : ""), over(f, w, m, h, n);
	put(&f, sub ? "select * from (" : "("), over(f, m, cut && !sub ? order : opt ? opt : end, h, n), put(&f, sub ? "\n) q" : "\n)");
	for (int i = 0; sub && i < cols && !f.bad; i++) f.bad |= str_addf(q, "%sc%d%s", i ? ", " : "(", i + 1, i == cols - 1 ? ")" : "");
	if (opt) put(&f, " "), bytes(&f, opt, oz);
	return f.bad ? -1 : f.var ? -2 : 0;
}

/* n with its thousands apart */
static const char *number(long long n, char b[32])
{
	char d[24];
	int k = snprintf(d, sizeof d, "%lld", n), j = 0;
	for (int i = 0; i < k; i++) {
		if (i && (k - i) % 3 == 0) b[j++] = ',';
		b[j++] = d[i];
	}
	return b[j] = 0, b;
}

int flow_notes(const Text *t, const Str *steps, int why, const char *o, size_t n, Str *v)
{
	enum { FAR = 72 };   /* a wider line's note follows it at once */
	const FlowStep *f = (const FlowStep *)steps->s;
	size_t nf = steps->n / sizeof *f, last = (size_t)-1;
	long long *c = malloc((nf + 1) * sizeof *c), was = 0;
	int wide = 0, far = 0, bad = !c;
	char b[32];
	for (size_t i = 0; !bad && i < nf; i++) c[i] = -1;
	for (const char *p = o, *z = o + n, *e; !bad && p < z && (e = memchr(p, '\n', (size_t)(z - p))); p = e + 1) {
		size_t i;
		long long k;
		if ((unsigned char)*p == 0xFF && sscanf(p + 1, "%zu\t%lld", &i, &k) == 2 && i < nf) c[i] = k;   /* a row */
	}
	for (int draw = 0; draw < 2; draw++)   /* first the widths */
		for (size_t i = 0; !bad && i < nf; i++) {
			if (c[i] < 0) continue;
			size_t l = text_line_of(t, f[i].at - 1), a = text_line_start(t, l), m = text_line_start(t, l + 1) - 1 - a;
			char s[FAR];
			int w = m < FAR ? (int)text_read(t, a, s, m) : 0, k = (int)strlen(number(c[i], b));
			w = w ? grid_width(s, (size_t)w) : 0, w = w < FAR ? w : 0;
			if (!draw) {
				far = w > far ? w : far, wide = k > wide ? k : wide;
				continue;
			}
			FlowNote x = { .line = l, .face = FACE_COMMENT };
			int j = l == last ? snprintf(x.s, sizeof x.s, " \xc2\xb7 %s", b) : snprintf(x.s, sizeof x.s, "%*s%*s", w ? far - w + 2 : 2, "", wide, b);
			char *q = x.s + j;
			size_t r = sizeof x.s - (size_t)j;
			int first = f[i].first || (i && c[i - 1] < 0);
			if (first || f[i].group) j = snprintf(q, r, f[i].group ? " group%s" : " row%s", c[i] == 1 ? "" : "s"), q += j, r -= (size_t)j;
			if (why && !c[i] && (first || was)) snprintf(q, r, first ? "  there is none" : "  lost here"), x.face = FACE_DIAG_ERROR;
			else if (first || (f[i].group && !f[i - 1].group)) {}   /* groups of rows: no rows lost */
			else if (c[i] < was) snprintf(q, r, "  drops %s", number(was - c[i], b));
			else if (c[i] > was && was) snprintf(q, r, "  %.3g for each", (double)c[i] / (double)was), x.face = FACE_DIAG_WARN;
			was = c[i], last = l;
			bad = str_add(v, (const char *)&x, sizeof x);
		}
	free(c);
	return bad ? -1 : 0;
}
