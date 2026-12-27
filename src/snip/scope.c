/* The names an SQL text's places take (scope.h).  A statement's tokens are
   read once, left to right, into its query blocks, the tables of each
   block's FROM and its common table expressions, with a stack of the
   parentheses open; what the cursor sees follows from where its block is
   in the ones around it, as SQL's scope rules say (tests/snip_scope.txt:
   the servers' own answers).  Broken text only leaves things out. */
#include "scope.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "core.h"
#include "sql.h"
#include "sqlfmt.h"
#include "str.h"
#include "tsql.h"
#include "words.h"
#include "../src/words.h"   /* Bombus's words, from beside its include folder */

#define NONE ((size_t)-1)
#define AT(T, v, i) (((T *)(void *)(v).s)[i])
#define COUNT(T, v) ((int)((v).n / sizeof(T)))

/* the words each dialect reserves: 1 SQL Server (Oracle and Db2 too),
   2 Oracle and Db2 alone; pg: Postgres (Bombus's columns) */
static const struct Word { const char *w; char any, pg; } res[] = {   /* sorted */
#define R 1
#define D 2
#define X 0
#define P 1
#define _ 0
#define N 0
#define W(w, r, p) { #w, r, p },
	WORDS
#undef N
#undef R
#undef D
#undef X
#undef P
#undef _
#undef W
};

/* what Bombus's table has not and Oracle 23 and Postgres 16 refuse as a
   bare column (every word tried, tests/snip_words.txt); sorted */
static const char *const ora_too[] = {
	"access", "audit", "char", "cluster", "comment", "compress", "date", "decimal", "exclusive", "float", "identified", "immediate", "increment",
	"initial", "integer", "level", "localtimestamp", "lock", "long", "maxextents", "minus", "mlslabel", "mode", "modify", "noaudit", "nocompress",
	"nowait", "number", "offline", "online", "pctfree", "prior", "raw", "rename", "resource", "row", "rownum", "rows", "session", "share", "size",
	"smallint", "start", "successful", "synonym", "sysdate", "uid", "validate", "varchar", "varchar2", "whenever"
}, *const pg_too[] = { "binary", "isnull", "notnull" };

/* the words the reading stops at; those before K_SOFT are never names */
enum {
	K_NO, K_ALL, K_ALTER, K_APPLY, K_AS, K_BEGIN, K_BY, K_CASE, K_CREATE, K_DECLARE, K_DISTINCT, K_DROP, K_ELSE, K_END, K_EXEC, K_FOR, K_FROM,
	K_FUNCTION, K_GROUP, K_INSERT, K_INTO, K_JOIN, K_LATERAL, K_LEFT, K_LOGIC, K_MERGE, K_ON, K_ORDER, K_OUTPUT, K_PIVOT, K_PROC, K_REFERENCES, K_RETURNING,
	K_SELECT, K_SET, K_STMT, K_TABLE, K_TAIL, K_THEN, K_TOP, K_TRIGGER, K_TRUNCATE, K_UNION, K_UPDATE, K_DELETE, K_USE, K_USING, K_VALUES, K_VIEW, K_WHERE, K_WITH, K_KEY,
	K_EXISTS, K_IF,
	K_SOFT, K_CAST, K_CONFLICT, K_DATABASE, K_GO, K_INDEX, K_NEXT, K_ONLY, K_PACKAGE, K_RECURSIVE, K_SEQUENCE, K_SYNONYM, K_TYPE, K_VALUE,
};
/* in: a word of T-SQL only (t), of the others only (o) */
static const struct Kw { const char *w; int k; char in; } kws[] = {   /* sorted */
	{ "all", K_ALL, 0 }, { "alter", K_ALTER, 0 }, { "and", K_LOGIC, 0 }, { "apply", K_APPLY, 't' }, { "as", K_AS, 0 }, { "begin", K_BEGIN, 0 }, { "between", K_LOGIC, 0 },
	{ "by", K_BY, 0 }, { "call", K_EXEC, 'o' }, { "case", K_CASE, 0 }, { "cast", K_CAST, 0 }, { "check", K_KEY, 0 }, { "commit", K_STMT, 0 }, { "conflict", K_CONFLICT, 0 },
	{ "constraint", K_KEY, 0 }, { "create", K_CREATE, 0 }, { "cross", K_LEFT, 0 }, { "database", K_DATABASE, 0 }, { "declare", K_DECLARE, 0 }, { "delete", K_DELETE, 0 },
	{ "distinct", K_DISTINCT, 0 }, { "drop", K_DROP, 0 }, { "else", K_ELSE, 0 }, { "end", K_END, 0 }, { "except", K_UNION, 0 }, { "exec", K_EXEC, 't' },
	{ "execute", K_EXEC, 0 }, { "exists", K_EXISTS, 0 }, { "fetch", K_TAIL, 0 }, { "for", K_FOR, 0 }, { "foreign", K_KEY, 0 }, { "from", K_FROM, 0 }, { "full", K_LEFT, 0 },
	{ "function", K_FUNCTION, 0 }, { "go", K_GO, 't' }, { "grant", K_STMT, 0 }, { "group", K_GROUP, 0 }, { "having", K_WHERE, 0 }, { "if", K_IF, 0 }, { "in", K_LOGIC, 0 },
	{ "index", K_INDEX, 0 }, { "inner", K_LEFT, 0 }, { "insert", K_INSERT, 0 }, { "intersect", K_UNION, 0 }, { "into", K_INTO, 0 }, { "join", K_JOIN, 0 },
	{ "lateral", K_LATERAL, 'o' }, { "left", K_LEFT, 0 }, { "like", K_LOGIC, 0 }, { "limit", K_TAIL, 'o' }, { "merge", K_MERGE, 0 }, { "minus", K_UNION, 'o' },
	{ "natural", K_LEFT, 'o' }, { "next", K_NEXT, 0 }, { "not", K_LOGIC, 0 }, { "offset", K_TAIL, 0 }, { "on", K_ON, 0 }, { "only", K_ONLY, 0 }, { "option", K_TAIL, 't' },
	{ "or", K_LOGIC, 0 }, { "order", K_ORDER, 0 }, { "outer", K_LEFT, 0 }, { "output", K_OUTPUT, 't' }, { "package", K_PACKAGE, 0 }, { "pivot", K_PIVOT, 0 }, { "primary", K_KEY, 0 },
	{ "print", K_STMT, 't' }, { "proc", K_PROC, 't' }, { "procedure", K_PROC, 0 }, { "raiserror", K_STMT, 't' }, { "recursive", K_RECURSIVE, 0 },
	{ "references", K_REFERENCES, 0 }, { "return", K_STMT, 0 }, { "returning", K_RETURNING, 'o' }, { "right", K_LEFT, 0 }, { "rollback", K_STMT, 0 },
	{ "select", K_SELECT, 0 }, { "sequence", K_SEQUENCE, 0 }, { "set", K_SET, 0 }, { "synonym", K_SYNONYM, 0 }, { "table", K_TABLE, 0 }, { "then", K_THEN, 0 },
	{ "top", K_TOP, 't' }, { "trigger", K_TRIGGER, 0 }, { "truncate", K_TRUNCATE, 0 }, { "try_cast", K_CAST, 0 }, { "type", K_TYPE, 0 }, { "union", K_UNION, 0 },
	{ "unique", K_KEY, 0 }, { "unpivot", K_PIVOT, 0 }, { "update", K_UPDATE, 0 }, { "use", K_USE, 't' }, { "using", K_USING, 0 }, { "value", K_VALUE, 0 }, { "values", K_VALUES, 0 },
	{ "view", K_VIEW, 0 }, { "when", K_LOGIC, 0 }, { "where", K_WHERE, 0 }, { "while", K_STMT, 0 }, { "window", K_TAIL, 'o' }, { "with", K_WITH, 0 },
};

static int alpha(char c) { return ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '_' || (unsigned char)c > 127; }
static int digit(char c) { return c >= '0' && c <= '9'; }
static int by_word(const void *w, const void *r) { return strcasecmp(w, *(const char *const *)r); }   /* a Word's or a Kw's first member */

static int reserved(const char *w, int d)
{
	const struct Word *r = bsearch(w, res, sizeof res / sizeof *res, sizeof *res, by_word);
	if (r && (d == 'p' ? r->pg : d ? r->any : r->any == 1)) return 1;
	return d == 'p' ? !!bsearch(w, pg_too, sizeof pg_too / sizeof *pg_too, sizeof *pg_too, by_word) : d == 'o' && bsearch(w, ora_too, sizeof ora_too / sizeof *ora_too, sizeof *ora_too, by_word);
}

/* [x] or "x" (shorter than o) as x, its doubled closing marks single; w itself without them */
static const char *bare(char o[SCOPE_NAME], const char *w)
{
	size_t n = strlen(w), k = 0;
	char z = *w == '[' ? ']' : '"';
	if (n < 2 || (*w != '[' && *w != '"') || w[n - 1] != z) return w;
	for (size_t i = 1; i + 1 < n; i++) o[k++] = w[i], i += w[i] == z && w[i + 1] == z;
	o[k] = 0;
	return o;
}

/* reserved, or a character no bare name has (or none starts with), or
   letters the server would fold (Postgres to small ones, Oracle and Db2 to
   capitals); "" when it does not fit: no name is better than half of one */
const char *scope_quote(char o[SCOPE_NAME], const char *w, int d)
{
	size_t k = 0;
	const char *more = d == 'p' ? "$" : d == 'o' ? "$#" : "#@$";   /* in names beside letters, digits and _ */
	int ok = ((*w == '_' ? !d || d == 'p' : alpha(*w)) || (*w && strchr(d == 'd' ? more : d ? "" : "#", *w))) && !reserved(w, d);
	for (const char *p = w; *p; p++)
		ok &= (alpha(*p) || digit(*p) || strchr(more, *p)) && !(d == 'p' ? *p >= 'A' && *p <= 'Z' : d && *p >= 'a' && *p <= 'z');
	if (ok || !*w) return w;
	o[k++] = d ? '"' : '[';
	for (char z = d ? '"' : ']'; *w && k < SCOPE_NAME - 3; w++) if ((o[k++] = *w) == z) o[k++] = z;
	o[k++] = d ? '"' : ']', o[*w ? 0 : k] = 0;
	return o;
}

/* ---- a statement read ---- */

typedef struct { int k, kw, m, res; size_t s, w; } Tk;   /* kind (tsql.h), word, reserved, a parenthesis's other one (-1 none), start, text without its quotes (in nm) */
/* A query block: a SELECT (S), or an INSERT, UPDATE, DELETE or MERGE (its
   first letter).  up, pos, item: the block around it, where in it, and
   which of its tables it sees from there (Lvl). */
typedef struct { int b, pos, item; } Lvl;
typedef struct { Lvl up; int first, sel, selz, tgt; char kind; } Blk;   /* first: the block whose names a UNION has; its select list's tokens; the table it changes */
/* A table of a FROM: name, schema, database (offsets, NONE); at and end:
   its tokens; q: a subquery's block; cola: the names in parentheses after
   its alias; fn: called; item: the commas before it;
   piv: the ( of its PIVOT, of table q */
typedef struct { size_t part[3], as; int b, at, end, q, cola, fn, item, drop, piv; } Src;
typedef struct { size_t name; int z, q, cola, end; } Cte;   /* end: known after it, its ), or its name when it may read itself; z: until */
enum { C_NO, C_LIST, C_FROM, C_TARGET, C_ON, C_SET, C_EXPR, C_ORDER, C_GROUP, C_INTO, C_COLS, C_EXEC, C_DDL, C_DECL, C_BACK };   /* the clause; BACK: RETURNING, ON CONFLICT */
enum { R_EXPR, R_QUERY, R_DERIVED, R_JOIN, R_CTE, R_SKIP };   /* what a parenthesis holds */
typedef struct {
	Lvl up;                   /* its place in the block around it */
	int own, first, role, clause, st, src, with, cte, ctes, item, lat, cs, ins, open, of, rec;
	/* own: the block it is in the middle of; st, in a FROM: 0 a table comes, 1 after its name, 2 after its AS, 3 after its alias;
	   rec: its common table expressions may read themselves; with: 1 a common table expression's name comes, 2 its AS, 3 after it; ctes: its first; cs: CASEs open; ins: its INSERT; open: its (; of: the table or common table expression a query in it is */
} Fr;
typedef struct { size_t w, of; int b, pos, item; } Use;   /* a name used as a column, of Q (NONE: bare) */
typedef struct { size_t w, of, sc, ty; int seg, b; char kind; } Fact;
typedef struct { Str t, nm, b, s, c, f, u, v; int cur, n; Fr at; size_t ddl[2]; } Q;   /* v: the names it gives, as Facts over nm; cur: the token the cursor is before; ddl: the name a CREATE makes */
#define TK(q, i) (&AT(Tk, (q)->t, i))
#define NM(q, w) ((q)->nm.s + (w))

static int dia;   /* the text's dialect (scope_dialect) */
int scope_dialect(const Text *t) { int d = sql_dialect(t); return d == 't' ? 0 : d; }
static int small, low;   /* the statement read last, and the cursor's, writes small letters */

static size_t intern(Str *to, const char *w, size_t n)
{
	size_t at = to->n;
	return str_add(to, w, n) || str_add(to, "", 1) ? NONE : at;
}
static int push(Str *to, const void *x, size_t n) { return str_add(to, x, n) ? -1 : (int)(to->n / n) - 1; }

static int is(const Q *q, int i, char c) { return i >= 0 && i < q->n && TK(q, i)->k == TQ_PUNCT && *NM(q, TK(q, i)->w) == c; }
static int op(const Q *q, int i, char c) { return i >= 0 && i < q->n && TK(q, i)->k == TQ_OP && !strcmp(NM(q, TK(q, i)->w), (char[]){ c, 0 }); }
static int cast(const Q *q, int i) { return dia == 'p' && i >= 0 && i < q->n && !strcmp(NM(q, TK(q, i)->w), "::"); }   /* x::type */
static int kw(const Q *q, int i) { return i >= 0 && i < q->n ? TK(q, i)->kw : K_NO; }
static int isname(const Q *q, int i)
{
	if (i < 0 || i >= q->n) return 0;
	const Tk *t = TK(q, i);
	return t->k == TQ_IDENT || t->k == TQ_VAR || (t->k == TQ_WORD && (is(q, i - 1, '.') || ((!t->kw || t->kw > K_SOFT) && !t->res)));
}

/* the tokens of [p, z) but the word at [a, e): 0 when a is in a comment or
   a string */
static int lex(Q *q, const Text *t, size_t p, size_t z, size_t a, size_t e)
{
	TsqlRd rd = { .t = t };
	int k, open = -1;
	q->t.n = q->nm.n = 0, q->n = 0;
	for (size_t end; p < z && (end = tsql_token(&rd, p, &k)) > p; p = end) {
		if ((k == TQ_COMMENT || k == TQ_STRING) && p < a && a < end) return 0;
		if (k == TQ_SPACE || k == TQ_COMMENT || (end > a && p < e)) continue;
		char b[SCOPE_NAME], x[SCOPE_NAME];
		size_t d = end - p < SCOPE_NAME ? end - p : k == TQ_WORD || k == TQ_IDENT ? 0 : SCOPE_NAME - 1;
		b[text_read(t, p, b, d)] = 0;
		const struct Kw *kw = k == TQ_WORD ? bsearch(b, kws, sizeof kws / sizeof *kws, sizeof *kws, by_word) : NULL;
		/* a name as its server keeps it: Postgres in small letters, Oracle and Db2 in capitals, but in "" */
		for (char *c = b; k == TQ_WORD && *c; c++) small |= *c >= 'a' && *c <= 'z', *c = (char)(dia == 'p' ? tolower((unsigned char)*c) : dia ? toupper((unsigned char)*c) : *c);
		const char *w = k == TQ_IDENT ? bare(x, b) : b;
		Tk y = { k, kw && (!kw->in || (kw->in == 't') == !dia) ? kw->k : K_NO, -1, k == TQ_WORD && reserved(b, dia), p, intern(&q->nm, w, strlen(w)) };
		int i = COUNT(Tk, q->t);
		if (y.w == NONE || push(&q->t, &y, sizeof y) < 0) break;
		q->n = i + 1;
		if (is(q, i, '(')) TK(q, i)->m = open, open = i;   /* the open ones linked through m until closed */
		else if (is(q, i, ')') && open >= 0) {
			int o = open;
			open = TK(q, o)->m, TK(q, o)->m = i, TK(q, i)->m = o;
		}
	}
	for (int o; open >= 0; open = o) o = TK(q, open)->m, TK(q, open)->m = q->n;
	return 1;
}

/* the name ending at token i, read backwards into part (name, schema,
   database); the token before it */
static int chain(const Q *q, int i, size_t part[3])
{
	part[0] = part[1] = part[2] = NONE;
	for (int k = 0; k < 3 && isname(q, i); k++, i--) {
		part[k] = TK(q, i)->w;
		if (!is(q, --i, '.')) return i;
		if (is(q, i - 1, '.')) i--, k++;   /* db..t */
	}
	return i;
}

static int holds_query(const Q *q, int i)   /* the ( before i */
{
	while (is(q, i, '(')) i++;
	return kw(q, i) == K_SELECT || kw(q, i) == K_WITH || kw(q, i) == K_VALUES;
}

static void give(Q *q, char kind, size_t w, size_t of, size_t sc, const char *type, int b)
{
	Fact f = { w, of, sc, type ? intern(&q->nm, type, strlen(type)) : NONE, -1, b, kind };
	if (w != NONE) push(&q->v, &f, sizeof f);
}

/* the type after a name: its words up to a comma, with (...) */
static const char *type_at(const Q *q, int i)
{
	static char o[SCOPE_NAME];
	size_t n = *o = 0;
	if (kw(q, i) == K_AS) i++;
	if (i >= q->n || (TK(q, i)->k != TQ_WORD && TK(q, i)->k != TQ_IDENT) || (TK(q, i)->kw && TK(q, i)->kw < K_SOFT)) return NULL;
	for (int z = i + 1; i < q->n && n + strlen(NM(q, TK(q, i)->w)) + 1 < sizeof o; i++) {
		if (is(q, i, '.') || is(q, i - 1, '.')) z = i + 1;
		else if (is(q, i, '(')) z = TK(q, i)->m + 1;
		if (i >= z) break;
		n += (size_t)snprintf(o + n, sizeof o - n, "%s", NM(q, TK(q, i)->w));
	}
	return o;
}

/* a CREATE TABLE's list from token i: its columns */
static void ddl_cols(Q *q, int i, size_t of, size_t sc)
{
	for (int z = TK(q, i - 1)->m, start = 1; i < z; i++) {
		if (start && isname(q, i) && !(kw(q, i) == K_INDEX && TK(q, i)->k == TQ_WORD)) give(q, 'D', TK(q, i)->w, of, sc, type_at(q, i + 1), 0);
		start = is(q, i, ',');
		if (is(q, i, '(')) i = TK(q, i)->m;
	}
}

static Fr *top(Q *q) { return &AT(Fr, q->f, COUNT(Fr, q->f) - 1); }
static Blk *blk(Q *q, int b) { return &AT(Blk, q->b, b); }
static Src *src(Q *q, int s) { return &AT(Src, q->s, s); }

/* where a parenthesis opened at token i of frame f is in f's block: all of
   its tables (pos past the end), or in its FROM those before it that an ON,
   a call or LATERAL sees */
static Lvl place(Q *q, const Fr *f, int i, int lat)
{
	if (f->own < 0) return f->up;
	if (blk(q, f->own)->kind == 'I' && f->clause != C_BACK) return (Lvl){ f->own, 0, -2 };   /* an INSERT's values see no table of its own */
	if (f->clause == C_FROM || f->clause == C_TARGET) return (Lvl){ f->own, i, !lat ? -2 : dia ? -1 : f->item };   /* T-SQL's APPLY sees none before a comma */
	if (f->clause == C_ON) return (Lvl){ f->own, i, f->item };
	return (Lvl){ f->own, 1 << 30, -1 };
}

/* the common table expressions from c on known until token i */
static void ctes_end(Q *q, int c, int i)
{
	for (; c < COUNT(Cte, q->c); c++) if (AT(Cte, q->c, c).z > i) AT(Cte, q->c, c).z = i;
}

static void start(Q *q, Fr *f, char kind, int i)
{
	Blk b = { f->up, -1, i + 1, -1, -1, kind };
	int k = COUNT(Blk, q->b), cont = f->own >= 0 && kw(q, i - 1 - (kw(q, i - 1) == K_ALL || kw(q, i - 1) == K_DISTINCT)) == K_UNION;
	b.first = cont ? blk(q, f->own)->first : k;
	if (push(&q->b, &b, sizeof b) < 0) return;
	f->own = k;
	if (!cont) f->first = k;
	if (!cont && f->ins < 0 && f->with != 3) ctes_end(q, f->ctes, i);   /* the statement before's */
	if (f->with == 3) f->with = 0;
	f->clause = kind == 'S' ? C_LIST : C_TARGET, f->st = 0, f->item = f->lat = 0;
	if (kind == 'I') f->ins = k;
}

/* a statement's end inside a script's: nothing of it goes on */
static void reset(Q *q, Fr *f, int i)
{
	ctes_end(q, f->ctes, i);
	f->own = f->first = f->src = f->ins = f->cte = -1, f->clause = C_NO, f->st = f->with = f->item = f->lat = f->cs = 0, f->ctes = COUNT(Cte, q->c);
}

static void select_end(Q *q, Fr *f, int i)
{
	if (f->own >= 0 && blk(q, f->own)->selz < 0 && (f->clause == C_LIST || f->clause == C_INTO || f->clause == C_BACK)) blk(q, f->own)->selz = i;
}

/* a table's name at token i in a FROM (or after UPDATE...): the parts, an
   alias, or nothing; 1 taken */
static int table_token(Q *q, Fr *f, int i)
{
	Src *s = f->src >= 0 ? src(q, f->src) : NULL;
	if (is(q, i, '.') && f->st == 1) return 1;
	if (!isname(q, i)) return 0;
	size_t w = TK(q, i)->w;
	if (f->st == 1 && is(q, i - 1, '.')) {
		if (is(q, i - 2, '.')) s->part[2] = s->part[0], s->part[1] = NONE;
		else s->part[2] = s->part[1], s->part[1] = s->part[0];
		s->part[0] = w, s->end = i + 1;
		return 1;
	}
	if (!f->st) {
		if (kw(q, i) == K_ONLY) return 1;
		Src n = { { w, NONE, NONE }, NONE, f->own, i, i + 1, -1, 0, 0, f->item, 0, 0 };
		if ((f->src = push(&q->s, &n, sizeof n)) < 0) return 1;
		if (f->clause == C_TARGET) blk(q, f->own)->tgt = f->src;
		f->st = 1;
		return 1;
	}
	if (f->st == 3 || TK(q, i)->k == TQ_VAR) return 0;
	s->as = w, s->end = i + 1, f->st = 3;
	return 1;
}

static void open_paren(Q *q, int i)
{
	Fr *f = top(q), g = { .own = -1, .first = -1, .src = -1, .ins = -1, .cte = -1, .ctes = COUNT(Cte, q->c), .clause = C_EXPR, .open = i };
	int sub = holds_query(q, i + 1), tables = f->own >= 0 && (f->clause == C_FROM || f->clause == C_TARGET);
	g.up = place(q, f, i, f->lat);
	if (f->with == 1 && f->cte >= 0) AT(Cte, q->c, f->cte).cola = i + 1, g.role = R_SKIP;
	else if (f->with == 2) g.role = R_CTE, g.of = f->cte, g.up = f->up, f->with = 3;
	else if (tables && !f->st) {
		if (sub) {
			Src n = { { NONE, NONE, NONE }, NONE, f->own, i, 1 << 30, -1, 0, 0, f->item, 0, 0 };
			g.role = R_DERIVED, g.of = f->src = push(&q->s, &n, sizeof n), f->st = 2;
		} else g.role = R_JOIN, g.own = f->own, g.clause = C_FROM, g.item = f->item, g.up = f->up, f->st = 3;
	} else if (tables && f->src >= 0 && f->st == 1 && f->clause == C_TARGET && isname(q, i - 1) && !sub) g.clause = C_COLS;   /* INSERT INTO t ( */
	else if (tables && f->src >= 0 && f->st == 1 && isname(q, i - 1)) {
		src(q, f->src)->fn = 1, src(q, f->src)->end = TK(q, i)->m + 1, f->st = 2;
		g.up = place(q, f, i, f->lat || dia);   /* Postgres's functions see the tables before them, T-SQL's after APPLY */
	} else if (tables && f->src >= 0 && kw(q, i - 1) == K_PIVOT) {
		Src n = { { NONE, NONE, NONE }, NONE, f->own, i, TK(q, i)->m + 1, f->src, 0, 0, f->item, 0, i };
		src(q, f->src)->drop = 1, f->src = push(&q->s, &n, sizeof n), f->st = 2;
	} else if (tables && f->src >= 0 && f->st == 3 && isname(q, i - 1)) src(q, f->src)->cola = i + 1, src(q, f->src)->end = TK(q, i)->m + 1, g.role = R_SKIP;
	else if (tables && f->src >= 0 && kw(q, i - 1) == K_WITH) {
		if (src(q, f->src)->fn) src(q, f->src)->cola = i + 1;   /* OPENJSON (...) WITH (its columns) */
		src(q, f->src)->end = TK(q, i)->m + 1;
	} else if (f->clause == C_INTO && f->own >= 0 && !sub) g.clause = C_COLS;   /* MERGE's INSERT ( */
	else if (f->clause == C_SET && (is(q, i - 1, ',') || kw(q, i - 1) == K_SET)) g.clause = C_SET, g.own = f->own;   /* SET (a, b) = */
	else if (f->clause == C_DDL && q->ddl[0] != NONE && !sub) {
		ddl_cols(q, i + 1, q->ddl[0], q->ddl[1]);
		g.clause = C_DDL, g.st = 1;
	} else if (f->clause == C_DDL && !sub) g.clause = C_DDL, g.st = 1;
	else if (sub) g.role = R_QUERY;
	push(&q->f, &g, sizeof g);
}

static void close_paren(Q *q, int i)
{
	if (COUNT(Fr, q->f) < 2) return;
	Fr g = *top(q);
	q->f.n -= sizeof(Fr);
	Fr *f = top(q);
	select_end(q, &g, i);
	ctes_end(q, g.ctes, i);
	if (g.role == R_DERIVED && g.of >= 0) src(q, g.of)->q = g.first, src(q, g.of)->end = i + 1;
	else if (g.role == R_CTE && g.of >= 0) AT(Cte, q->c, g.of).q = g.first, AT(Cte, q->c, g.of).end = AT(Cte, q->c, g.of).end < i ? AT(Cte, q->c, g.of).end : i;
	else if (g.role == R_QUERY && f->own < 0) f->own = f->first = g.first;   /* ((SELECT ...) UNION ...) */
}

/* a column's name used at token i: for tables no one defines */
static void use(Q *q, Fr *f, int i)
{
	Use u = { TK(q, i)->w, NONE, 0, 0, 0 };
	size_t id = 0;
	int p = kw(q, i - 1);
	if (is(q, i + 1, '.') || is(q, i + 1, '(') || TK(q, i)->k == TQ_VAR || cast(q, i - 1)) return;
	if (is(q, i - 1, '.')) {
		if (!isname(q, i - 2) || is(q, i - 3, '.') || TK(q, i)->res) return;   /* res: SELECT c. FROM t */
		u.of = TK(q, i - 2)->w;
	} else {
		if (p == K_AS || isname(q, i - 1) || is(q, i - 1, ')')) return;
		if (f->clause == C_LIST && op(q, i + 1, '=')) return;   /* SELECT y = x */
		if (TK(q, i)->k == TQ_WORD) tsql_word(NM(q, u.w), strlen(NM(q, u.w)), &id);
		/* a T-SQL word only where a column goes (after a comma, an operator,
		   SELECT, WHERE, BY...): not NOLOCK in WITH (NOLOCK), int in
		   CONVERT(int, NEXT in FETCH NEXT, OFFSET after DESC */
		if (id && !is(q, i - 1, ',') && TK(q, i - 1 < 0 ? 0 : i - 1)->k != TQ_OP && p != K_SELECT && p != K_WHERE && p != K_ON && p != K_BY && p != K_SET && p != K_THEN && p != K_ELSE && p != K_LOGIC) return;
	}
	Lvl l = place(q, f, i, 1);
	u.b = l.b, u.pos = l.pos, u.item = l.item;
	push(&q->u, &u, sizeof u);
}

/* the tokens into blocks, tables and names given */
static void parse(Q *q, int cur)
{
	Fr base = { .role = R_QUERY, .own = -1, .first = -1, .src = -1, .ins = -1, .cte = -1, .up = { -1, 0, 0 }, .open = -1 };
	q->b.n = q->s.n = q->c.n = q->f.n = q->u.n = q->v.n = 0, q->cur = cur, q->ddl[0] = q->ddl[1] = NONE;
	if (push(&q->f, &base, sizeof base) < 0) return;
	for (int i = 0; i <= q->n; i++) {
		Fr *f = top(q);
		if (i == cur) q->at = *f;
		if (i == q->n) break;
		const Tk *t = TK(q, i);
		int k = t->kw, p = kw(q, i - 1), dml = p != K_FOR && p != K_ON && p != K_THEN && p != K_LOGIC && !is(q, i - 1, ',') && (p || !isname(q, i - 1));
		if (t->k == TQ_VAR && NM(q, t->w)[1] != '@') {
			give(q, *NM(q, t->w) == '@' ? 'V' : 'T', t->w, NONE, NONE, *NM(q, t->w) == '@' ? type_at(q, i + 1) : NULL, 0);
			t = TK(q, i);
		}
		if (is(q, i, '(')) { open_paren(q, i); continue; }
		if (is(q, i, ')')) { close_paren(q, i); continue; }
		if (is(q, i, ';') || (k == K_GO && (!i || !op(q, i - 1, '=')) && !is(q, i - 1, '.') && !is(q, i - 1, ',') && p < K_NO + 1 && !isname(q, i + 1) && f->clause != C_LIST)) {
			for (; COUNT(Fr, q->f) > 1; f = top(q)) close_paren(q, i);
			select_end(q, f, i), reset(q, f, i);
			q->ddl[0] = NONE;
			continue;
		}
		if (f->role == R_SKIP) continue;
		if (is(q, i - 1, '.') && f->st != 1) k = K_NO;
		if (f->with == 1 && f->cte < 0) {
			if (k == K_RECURSIVE) continue;
			Cte c = { t->w, 1 << 30, -1, 0, f->rec ? i : 1 << 30 };
			if (isname(q, i) && (f->cte = push(&q->c, &c, sizeof c)) >= 0) continue;
			f->with = 0;
		}
		if (f->with == 1 && k == K_AS) { f->with = 2; continue; }
		if (f->with == 2) continue;   /* MATERIALIZED */
		if (f->with == 3 && is(q, i, ',')) { f->with = 1, f->cte = -1; continue; }
		int query = f->role != R_EXPR || f->own >= 0;
		if (k == K_CASE) f->cs++;
		else if (k == K_END && f->cs) { f->cs--; continue; }
		if (f->cs) k = K_NO;
		if (query) switch (k) {
		case K_WITH: {
			int j = i + 1 + (kw(q, i + 1) == K_RECURSIVE), l = is(q, j + 1, '(') ? TK(q, j + 1)->m + 1 : j + 1;
			if (isname(q, j) && kw(q, l) == K_AS && !is(q, i - 1, ')') && (f->own < 0 || f->clause != C_FROM)) f->with = 1, f->cte = -1, f->rec = dia != 'p' || kw(q, i + 1) == K_RECURSIVE;
			continue;
		}
		case K_SELECT: select_end(q, f, i), start(q, f, 'S', i); continue;
		case K_INSERT:
			if (p == K_THEN) { f->clause = C_INTO, f->st = 3; continue; }
			/* fall through */
		case K_UPDATE: case K_DELETE: case K_MERGE:
			if (f->clause == C_BACK && dia == 'p') continue;   /* ON CONFLICT DO UPDATE */
			if (dml) select_end(q, f, i), start(q, f, (char)(*NM(q, t->w) & ~32), i);
			continue;
		case K_TOP: case K_DISTINCT: case K_ALL: case K_BY: continue;
		case K_INTO:
			if (f->clause == C_LIST) {
				select_end(q, f, i), f->clause = C_INTO, f->st = 0;
				size_t part[3];
				int j = i + 1;
				if (kw(q, j) == K_TABLE) j++;
				while (is(q, j + 1, '.')) j += 2;
				if (isname(q, j) && (TK(q, j)->k != TQ_VAR || *NM(q, TK(q, j)->w) == '#') && (chain(q, j, part), part[0] != NONE)) give(q, 'I', part[0], NONE, part[1], NULL, f->first);
			}
			continue;
		case K_LEFT: if (is(q, i + 1, '(')) continue;   /* LEFT(x, 1) */
			if (f->clause == C_ON) f->clause = C_FROM;
			f->st = 3;
			continue;
		case K_JOIN: if (f->clause == C_ON || f->clause == C_FROM) f->clause = C_FROM, f->st = 0, f->lat = 0; continue;
		case K_APPLY: f->clause = C_FROM, f->st = 0, f->lat = 1; continue;
		case K_LATERAL: f->lat = 1; continue;
		case K_FROM:
			if (p == K_DISTINCT || f->own < 0 || (f->clause == C_TARGET && !f->st)) continue;
			select_end(q, f, i), f->clause = C_FROM, f->st = f->lat = 0, f->item++;
			continue;
		case K_ON:
			if (kw(q, i + 1) == K_CONFLICT && f->ins >= 0) f->own = f->ins, f->clause = C_BACK;
			else if (f->clause == C_FROM) f->clause = C_ON;
			continue;
		case K_USING:
			if (f->own < 0) continue;
			if (f->clause == C_TARGET) f->clause = C_FROM, f->st = f->lat = 0, f->item = blk(q, f->own)->kind != 'M';
			else if (f->clause == C_FROM) {   /* JOIN ... USING (a, b): one a, one b */
				for (int j = i + 2, z = is(q, i + 1, '(') ? TK(q, i + 1)->m : 0; j < z && j < q->n; j++) if (isname(q, j)) give(q, 'J', TK(q, j)->w, NONE, NONE, NULL, f->own);
			}
			continue;
		case K_SET:
			if (f->own >= 0 && blk(q, f->own)->kind != 'S') { if (f->clause != C_BACK || dia == 'p') f->clause = C_SET; }
			else reset(q, f, i), f->clause = C_EXPR;
			continue;
		case K_WHERE: case K_TAIL: case K_VALUES: case K_LOGIC:
			if (k == K_LOGIC && f->clause != C_FROM && f->clause != C_TARGET && f->clause != C_SET) continue;
			if (f->clause == C_BACK) continue;
			if (k != K_LOGIC || !strcasecmp(NM(q, t->w), "when")) select_end(q, f, i), f->clause = f->own >= 0 || k == K_VALUES ? C_EXPR : f->clause;
			continue;
		case K_GROUP: select_end(q, f, i), f->clause = C_GROUP; continue;
		case K_ORDER: select_end(q, f, i), f->clause = C_ORDER; continue;
		case K_OUTPUT: case K_RETURNING:
			if (f->ins >= 0) f->own = f->ins;
			if (f->own < 0) continue;
			f->clause = C_BACK, f->first = f->own, blk(q, f->own)->sel = i + 1, blk(q, f->own)->selz = -1;
			continue;
		case K_UNION: select_end(q, f, i), f->clause = C_NO; continue;
		case K_FOR: if (f->clause == C_FROM || f->clause == C_EXPR || f->clause == C_ORDER) f->clause = C_EXPR; continue;
		case K_EXEC:
			if (p == K_AS || (f->clause == C_DDL && p != K_AS)) continue;
			if (f->ins < 0) select_end(q, f, i), reset(q, f, i);
			f->clause = C_EXEC, f->open = i;
			continue;
		case K_AS: case K_BEGIN: case K_ELSE: case K_END: case K_IF: case K_STMT: case K_USE: case K_CREATE: case K_ALTER: case K_DROP: case K_TRUNCATE: case K_DECLARE:
			if (k == K_AS && f->clause != C_DDL) { if (f->st == 1) f->st = 2; if (f->clause == C_NO) reset(q, f, i); continue; }
			if (f->own < 0 && f->clause == C_DDL && k != K_AS && p != K_AS && !(k == K_BEGIN || k == K_DECLARE || k == K_CREATE || k == K_TRUNCATE)) continue;   /* ALTER TABLE t DROP COLUMN */
			select_end(q, f, i), reset(q, f, i);
			if (k == K_CREATE || k == K_ALTER || k == K_DROP || k == K_TRUNCATE || (k == K_STMT && !strcasecmp(NM(q, t->w), "grant"))) f->clause = C_DDL, q->ddl[0] = q->ddl[1] = NONE;
			else if (k == K_DECLARE) f->clause = C_DECL;
			else if (k != K_AS) f->clause = C_EXPR;
			continue;
		default: break;
		}
		if (f->clause == C_DDL && (k == K_TABLE || k == K_VIEW || k == K_TYPE || k == K_TRIGGER) && !f->st) {
			int j = i + 1;
			size_t part[3];
			if (kw(q, j) == K_IF) j += 2 + (kw(q, j + 1) == K_LOGIC);
			while (is(q, j + 1, '.')) j += 2;
			chain(q, j, part);
			q->ddl[0] = part[0], q->ddl[1] = part[1];
			if (part[0] != NONE && k != K_TYPE && k != K_TRIGGER) {
				give(q, 'T', part[0], NONE, part[1], NULL, 0);
				/* CREATE VIEW v AS SELECT, CREATE TABLE t AS SELECT: the query's names */
				give(q, 'I', part[0], NONE, part[1], NULL, COUNT(Blk, q->b));
			}
			if (k == K_TRIGGER) {
				for (j++; j < q->n && kw(q, j) != K_ON && kw(q, j) != K_AS; j++);
				if (kw(q, j) == K_ON) {
					for (j++; is(q, j + 1, '.'); j += 2);
					if (chain(q, j, part), part[0] != NONE) give(q, 'R', part[0], NONE, part[1], NULL, 0);
				}
				q->ddl[0] = NONE;
			}
			f->st = 1;
			i = isname(q, j) && j < cur ? j : i;
			continue;
		}
		if (f->clause == C_DECL && k == K_TABLE && TK(q, i ? i - 1 : 0)->k == TQ_VAR) {   /* DECLARE @t TABLE ( */
			if (is(q, i + 1, '(')) ddl_cols(q, i + 2, TK(q, i - 1)->w, NONE);
			give(q, 'T', TK(q, i - 1)->w, NONE, NONE, NULL, 0);
			continue;
		}
		if ((f->clause == C_FROM || f->clause == C_TARGET) && f->own >= 0) {
			if (is(q, i, ',')) f->clause = C_FROM, f->st = f->lat = 0, f->item++;
			else table_token(q, f, i);
			continue;
		}
		if (f->clause == C_ON && is(q, i, ',')) { f->clause = C_FROM, f->st = f->lat = 0, f->item++; continue; }
		if (isname(q, i) && f->clause != C_DDL && f->clause != C_EXEC && f->clause != C_INTO && f->clause != C_NO && f->clause != C_DECL) {
			int in = COUNT(Fr, q->f) > 1 ? AT(Fr, q->f, COUNT(Fr, q->f) - 2).src : -1;
			if (f->clause != C_COLS) use(q, f, i);
			else if (in >= 0 && !is(q, i - 1, '.')) give(q, 'G', t->w, src(q, in)->part[0], src(q, in)->part[1], NULL, 0);
		}
	}
	/* UPDATE o SET ... FROM t o: o is the FROM's table */
	for (int b = 0; b < COUNT(Blk, q->b); b++) {
		int g = blk(q, b)->tgt;
		for (int s = 0; g >= 0 && s < COUNT(Src, q->s); s++) {
			const Src *x = src(q, s);
			size_t w = x->as != NONE ? x->as : x->part[0];
			if (s == g || x->b != b || w == NONE || strcasecmp(NM(q, w), NM(q, src(q, g)->part[0]))) continue;
			src(q, g)->drop = 1, blk(q, b)->tgt = s;
			break;
		}
	}
}

/* ---- what a block sees ---- */

static int sees(Q *q, int s, Lvl l)
{
	const Src *x = src(q, s);
	return x->b == l.b && !x->drop && l.item != -2 && (l.pos >= 1 << 30 || (x->end <= l.pos && (l.item < 0 || x->item == l.item)));
}
static int out(Q *q, Lvl *l) { return l->b >= 0 && (*l = blk(q, l->b)->up, l->b >= 0); }

/* the common table expression x names, -1 none */
static int cte_of(Q *q, const Src *x)
{
	int r = -1;
	for (int c = 0; x->part[0] != NONE && x->part[1] == NONE && c < COUNT(Cte, q->c); c++) {
		const Cte *y = &AT(Cte, q->c, c);
		if (y->end < x->at && x->at < y->z && !strcasecmp(NM(q, y->name), NM(q, x->part[0]))) r = c;
	}
	return r;
}

/* the table w (or schema.w) names from l: the innermost, -1 none */
static int find(Q *q, Lvl l, const char *schema, const char *w)
{
	do {
		for (int s = 0; s < COUNT(Src, q->s); s++) {
			const Src *x = src(q, s);
			size_t n = x->as != NONE ? x->as : x->part[0];
			if (sees(q, s, l) && n != NONE && !strcasecmp(NM(q, n), w) && (!schema || (x->as == NONE && x->part[1] != NONE && !strcasecmp(NM(q, x->part[1]), schema)))) return s;
		}
	} while (out(q, &l));
	return -1;
}

/* the uses of columns whose table nothing here defines: Q.name of Q's
   table (Q an alias or a table), a bare name of the only table seen (SQL's
   own rule: an unqualified column needs no qualifier only then) */
static void guess(Q *q)
{
	for (int i = 0; i < COUNT(Src, q->s); i++) {
		const Src *x = src(q, i);
		if (x->part[0] != NONE && x->part[2] == NONE && !x->fn && cte_of(q, x) < 0) give(q, 'N', x->part[0], NONE, x->part[1], NULL, 0);
	}
	for (int i = 0; i < COUNT(Use, q->u); i++) {
		Use u = AT(Use, q->u, i);
		int s = -1, n = 0;
		Lvl l = { u.b, u.pos, u.item };
		if (u.of != NONE) s = find(q, l, NULL, NM(q, u.of)), n = 1;
		else do for (int j = 0; j < COUNT(Src, q->s); j++) if (sees(q, j, l)) s = j, n++; while (out(q, &l));
		if (n != 1) continue;
		if (s < 0) give(q, 'G', u.w, u.of, NONE, NULL, 0);
		else if (src(q, s)->part[0] != NONE && !src(q, s)->fn && !src(q, s)->cola && cte_of(q, src(q, s)) < 0) give(q, 'G', u.w, src(q, s)->part[0], src(q, s)->part[1], NULL, 0);
	}
}

/* ---- the file's index ---- */

/* The statements start at the offsets of at (sqlfmt_units', each up to the
   next: what no unit holds, a CREATE's head, goes with the one before) */
static struct { const Buf *b; int nr, stale, dia; size_t len; Str at, nm, f; unsigned char seen[2048]; } I;   /* seen: T-SQL's words the file uses, by id */
static Q qs[4];   /* the statement at the cursor, and those its tables come from */
static int lv;
#define NSEG ((int)(I.at.n / sizeof(size_t)))

static size_t seg(int i, const Text *t) { return i < NSEG ? AT(size_t, I.at, i) : text_len(t); }

static void words_seen(const Q *q)
{
	size_t id;
	for (int i = 0; i < q->n; i++)
		if (TK(q, i)->k == TQ_WORD && tsql_word(NM(q, TK(q, i)->w), strlen(NM(q, TK(q, i)->w)), &id) && id < sizeof I.seen) I.seen[id] = 1;
}

static void index_all(const Buf *b, size_t a, size_t z)
{
	const Text *t = b->text;
	size_t (*u)[2], nu = sqlfmt_units(b->path, t, &u), zero = 0;
	dia = scope_dialect(t);
	I.b = NULL, I.at.n = I.nm.n = I.f.n = 0, memset(I.seen, 0, sizeof I.seen);
	if (!nu || u[0][0]) push(&I.at, &zero, sizeof zero);
	for (size_t i = 0; i < nu; i++) if (push(&I.at, &u[i][0], sizeof u[i][0]) < 0) return;
	for (int i = 0; i < NSEG; i++) {
		Q *q = &qs[0];
		lex(q, t, seg(i, t), seg(i + 1, t), a, z), parse(q, -1), guess(q), words_seen(q);
		size_t at = I.nm.n;
		if (str_add(&I.nm, q->nm.s, q->nm.n)) return;
		for (int j = 0; j < COUNT(Fact, q->v); j++) {
			Fact f = AT(Fact, q->v, j);
			f.w += at, f.of += f.of == NONE ? 0 : at, f.sc += f.sc == NONE ? 0 : at, f.ty += f.ty == NONE ? 0 : at, f.seg = i;
			if (push(&I.f, &f, sizeof f) < 0) return;
		}
	}
	I.b = b, I.nr = b->nr, I.len = text_len(t), I.dia = dia, I.stale = 0;
}
void scope_index(const Buf *b) { index_all(b, NONE, NONE); }

static int fits(const Buf *b) { return I.b == b && I.nr == b->nr && I.len == text_len(b->text); }
int scope_indexed(const Buf *b) { return fits(b) ? 2 - I.stale : 0; }

int scope_edit(const Buf *b, size_t pos, size_t ndel, size_t nins)
{
	if (b != I.b) return 0;
	for (int i = 0; i < NSEG; i++) {
		size_t *k = &AT(size_t, I.at, i);
		if (*k > pos + ndel) *k = *k - ndel + nins;
		else if (*k >= pos) *k = pos;
	}
	I.len += nins - ndel, I.stale = 1;
	return 1;
}

/* ---- the columns of a table ---- */

typedef void (*ColFn)(void *ctx, const char *name, const char *type);
static Editor *E;
static int wait;            /* a server's names are on their way */
static int left;            /* tables columns() may still read: a * of a * of three doubles them at each step */
static char home[8][SCOPE_NAME];   /* the schemas a bare name is looked up in, theirs first */
static int nhome;

static int at_home(const char *schema)
{
	for (int i = 0; i < nhome; i++) if (!strcasecmp(home[i], schema)) return 1;
	return 0;
}
static int system_schema(const char *s) { return !strcasecmp(s, "sys") || !strcasecmp(s, "pg_catalog") || !strcasecmp(s, "information_schema"); }

static int catalog(const char *db, const char *name, void (*fn)(void *, const SqlName *), void *ctx)
{
	int n = sql_catalog(E, E->buf, db, name, fn, ctx);
	wait |= n < 0;
	return n > 0;
}

/* the object a query means by a name: in the schema it says, else the
   first of a bare name's; its parts of kind part to fn */
typedef struct { const char *schema, *kinds; char part, in[SCOPE_NAME], to[SCOPE_NAME]; int best, pass, on, n; ColFn fn; void *ctx; } Look;
static void look1(void *ctx, const SqlName *o)
{
	Look *l = ctx;
	if (o->part) {
		if (l->on && l->pass && o->pkind == l->part) l->fn(l->ctx, o->part, o->type), l->n++;
		return;
	}
	int r = l->schema ? strcasecmp(l->schema, o->schema) ? 9 : 0 : at_home(o->schema) ? 1 : system_schema(o->schema) ? 3 : 2;
	l->on = r < 9 && (o->kind == 'Y' || strchr(l->kinds, o->kind)) && (!l->pass || !strcmp(l->in, o->schema));
	if (!l->on || l->pass || r >= l->best) return;
	l->best = r, snprintf(l->in, sizeof l->in, "%s", o->schema), snprintf(l->to, sizeof l->to, "%s", o->kind == 'Y' ? o->type : "");
}
static int look(const char *db, const char *schema, const char *name, const char *kinds, char part, ColFn fn, void *ctx, int depth)
{
	Look l = { .schema = schema, .kinds = kinds, .part = part, .best = 9, .fn = fn, .ctx = ctx };
	char b[SCOPE_NAME];
	if (!catalog(db, name, look1, &l) || l.best == 9) return 0;
	if (*l.to && depth < 4) {   /* a synonym: what it stands for */
		char *v[3] = { "", "", "" }, x[3][SCOPE_NAME];
		int n = 0;
		for (char *p = l.to; *p && n < 3; n++) {
			char z = *p == '[' ? ']' : *p == '"' ? '"' : '.', *q = p + (z != '.');
			while (*q && (*q != z || (z != '.' && q[1] == z && q++))) q++;
			q += *q && z != '.';
			char c = *q;
			*q = 0, snprintf(x[n], sizeof x[n], "%s", bare(b, p)), v[n] = x[n];
			p = q + (c != 0);
		}
		return n && look(n == 3 ? v[0] : db, n > 1 && *v[n - 2] ? v[n - 2] : NULL, v[n - 1], kinds, part, fn, ctx, depth + 1);
	}
	l.pass = 1;
	catalog(db, name, look1, &l);
	return 1;
}

static void columns(Q *q, int s, ColFn fn, void *ctx, int depth);
static int find_word(const Q *q, int a, int z, const char *w)   /* a name in tokens [a, z) */
{
	for (; a < z && a < q->n; a++) if (isname(q, a) && !strcasecmp(NM(q, TK(q, a)->w), w)) return 1;
	return 0;
}

static void listed(Q *q, int j, ColFn fn, void *ctx)   /* (a, b int) */
{
	for (int z = TK(q, j - 1)->m, start = 1; j < z && j < q->n; j++) {
		if (start && isname(q, j)) fn(ctx, NM(q, TK(q, j)->w), type_at(q, j + 1));
		start = is(q, j, ',');
		if (is(q, j, '(')) j = TK(q, j)->m;
	}
}

/* the names the query of block b gives, its * and t.* too */
static void outputs(Q *q, int b, ColFn fn, void *ctx, int depth)
{
	if (b < 0 || b >= COUNT(Blk, q->b) || depth > 40) return;
	b = blk(q, b)->first >= 0 ? blk(q, b)->first : b;
	int i = blk(q, b)->sel, z = blk(q, b)->selz < 0 ? q->n : blk(q, b)->selz;
	if (kw(q, i) == K_ALL) i++;
	else if (kw(q, i) == K_DISTINCT) i++, i = kw(q, i) == K_ON && is(q, i + 1, '(') ? TK(q, i + 1)->m + 1 : i;
	if (kw(q, i) == K_TOP) {
		i = is(q, i + 1, '(') ? TK(q, i + 1)->m + 1 : i + 2;
		if (i < z && !strcasecmp(NM(q, TK(q, i)->w), "percent")) i++;
		if (kw(q, i) == K_WITH) i += 2;
	}
	for (int a = i, e; a < z; a = e + 1) {
		for (e = a; e < z && !is(q, e, ','); e++) if (is(q, e, '(')) e = TK(q, e)->m;
		if (e > z) e = z;
		int l = e - 1;
		if (l < a) continue;
		for (int t; t = is(q, l, ')') ? TK(q, l)->m - 1 : l, t - 1 > a && cast(q, t - 1); ) l = t - 2;   /* x::varchar(9): x */
		if (op(q, l, '*') && (l == a || is(q, l - 1, '.'))) {
			size_t part[3] = { NONE, NONE, NONE };
			if (l > a) chain(q, l - 2 - is(q, l - 2, ')'), part);   /* (t).* is Postgres's t.* */
			int g = blk(q, b)->tgt;
			if (part[0] != NONE && g >= 0 && (!strcasecmp(NM(q, part[0]), "inserted") || !strcasecmp(NM(q, part[0]), "deleted"))) columns(q, g, fn, ctx, depth + 1);
			else for (int s = 0; s < COUNT(Src, q->s); s++) {
				Lvl lv0 = { b, 1 << 30, -1 };
				const Src *x = src(q, s);
				size_t n = x->as != NONE ? x->as : x->part[0];
				if (sees(q, s, lv0) && (l == a || (part[0] != NONE && n != NONE && !strcasecmp(NM(q, n), NM(q, part[0]))))) columns(q, s, fn, ctx, depth + 1);
			}
		} else if (!dia && op(q, a + 1, '=') && isname(q, a)) {   /* y = x */
			if (TK(q, a)->k != TQ_VAR) fn(ctx, NM(q, TK(q, a)->w), NULL);
		} else if (isname(q, l) && TK(q, l)->k != TQ_VAR && (l == a || TK(q, l - 1)->k != TQ_OP)) fn(ctx, NM(q, TK(q, l)->w), NULL);
		else if (!dia && TK(q, l)->k == TQ_STRING && kw(q, l - 1) == K_AS) {   /* AS 'x' */
			char o[SCOPE_NAME];
			size_t n = strcspn(NM(q, TK(q, l)->w) + 1, "'");
			snprintf(o, sizeof o, "%.*s", (int)(n < SCOPE_NAME ? n : SCOPE_NAME - 1), NM(q, TK(q, l)->w) + 1), fn(ctx, o, NULL);
		} else if (dia == 'p' && is(q, l, ')') && isname(q, TK(q, l)->m - 1) && chain(q, TK(q, l)->m - 1, (size_t[3]){ 0 }) < a) fn(ctx, NM(q, TK(q, TK(q, l)->m - 1)->w), NULL);   /* f(x): f */
	}
}

typedef struct { ColFn fn; void *ctx; Str got; int n; } Once;
static void once(void *ctx, const char *name, const char *type)
{
	Once *o = ctx;
	o->n++, intern(&o->got, name, strlen(name)), o->fn(o->ctx, name, type);
}

/* the file's facts of kind k about table name: declared columns not in o
   yet, the query that makes it (the last), or used columns.  how: 0 of the
   schema said, a table with none being in the home schema, 1 also where one
   of the two has none; how many */
static int facts(Q *q, char k, const char *schema, const char *name, int how, Once *o, int depth)
{
	int n = 0;
	Fact last = { .w = NONE };
	for (int part = 0; part < 2; part++) {
		const Str *f = part ? &q->v : &I.f;
		for (int i = 0; i < COUNT(Fact, *f); i++) {
			const Fact *x = &AT(Fact, *f, i);
			const char *p = part ? q->nm.s : I.nm.s, *sc = x->sc == NONE ? NULL : p + x->sc;
			size_t of = k == 'I' || k == 'R' ? x->w : x->of;
			if (x->kind != k || of == NONE || strcasecmp(p + of, name) || !(schema && sc ? !strcasecmp(sc, schema) : how || (sc || schema ? at_home(sc ? sc : schema) : 1))) continue;
			n++;
			if (k == 'I') { last = *x; continue; }
			int had = 0;
			for (size_t g = 0; k == 'D' && g < o->got.n && !had; g += strlen(o->got.s + g) + 1) had = !strcasecmp(o->got.s + g, p + x->w);
			if (!had) o->n++, o->fn(o->ctx, p + x->w, x->ty == NONE ? NULL : p + x->ty);
		}
	}
	if (last.w == NONE) return n;
	int was = o->n;
	if (last.seg < 0) outputs(q, last.b, once, o, depth + 1);
	else if (lv + 1 < (int)(sizeof qs / sizeof *qs)) {   /* read again: its columns are its query's */
		Q *r = &qs[++lv];
		const Text *t = E->buf->text;
		if (lex(r, t, seg(last.seg, t), seg(last.seg + 1, t), NONE, NONE)) parse(r, -1), outputs(r, last.b, once, o, depth + 1);
		lv--;
	}
	return o->n - was;
}

static void table_columns(Q *q, const char *db, const char *schema, const char *name, ColFn fn, void *ctx, int depth)
{
	Once o = { .fn = fn, .ctx = ctx };
	if (depth > 40) return;
	if (*name != '#' && *name != '@') look(db, schema, name, "TVF", 'c', once, &o, 0);
	if (!*db)
		for (int how = 0; how < 2; how++) {
			int had = o.n;
			if (!facts(q, 'D', schema, name, how, &o, depth) && !had) facts(q, 'I', schema, name, how, &o, depth);
			if (o.n) break;
		}
	for (int how = 0; !*db && !o.n && how < 2; how++) facts(q, 'G', schema, name, how, &o, depth);
	str_free(&o.got);
}

/* inserted and deleted in a trigger: its table, from the last trigger's
   head before the cursor */
static int trigger(Q *q, const char *name, ColFn fn, void *ctx, int depth)
{
	if (dia || (strcasecmp(name, "inserted") && strcasecmp(name, "deleted"))) return 0;
	const Fact *r = NULL;
	for (int i = 0; i < COUNT(Fact, I.f); i++) if (AT(Fact, I.f, i).kind == 'R' && seg(AT(Fact, I.f, i).seg, E->buf->text) <= (q->n ? TK(q, 0)->s : 0)) r = &AT(Fact, I.f, i);
	if (!r) return 0;
	table_columns(q, "", r->sc == NONE ? NULL : I.nm.s + r->sc, I.nm.s + r->w, fn, ctx, depth + 1);
	return 1;
}

/* PIVOT (sum(x) FOR y IN (a, b)): the table before's columns but x and y,
   then a and b; UNPIVOT (x FOR y IN (a, b)): but a and b, then x and y */
typedef struct { const Q *q; int a, z; ColFn fn; void *ctx; } Piv;
static void not_in(void *ctx, const char *w, const char *type) { const Piv *p = ctx; if (!find_word(p->q, p->a, p->z, w)) p->fn(p->ctx, w, type); }
static void pivot(Q *q, int s, ColFn fn, void *ctx, int depth)
{
	int a = src(q, s)->piv + 1, z = TK(q, a - 1)->m, in = a;
	while (in < z && !(kw(q, in - 1) == K_LOGIC && is(q, in, '('))) in += in > a && is(q, in, '(') ? TK(q, in)->m - in + 1 : 1;
	Piv p = { q, a, z, fn, ctx };
	columns(q, src(q, s)->q, not_in, &p, depth + 1);
	if (in >= z) return;   /* not written yet */
	if (!is(q, a + 1, '(')) fn(ctx, NM(q, TK(q, a)->w), NULL), fn(ctx, NM(q, TK(q, in - 2)->w), NULL);
	else for (int i = in + 1; i < z; i++) if (isname(q, i) && (is(q, i + 1, ',') || is(q, i + 1, ')'))) fn(ctx, NM(q, TK(q, i)->w), NULL);
}

static const char *part(const Q *q, const Src *x, int k) { return x->part[k] == NONE ? NULL : NM(q, x->part[k]); }

/* T-SQL's functions with columns no catalog names */
static const char *const tvf[][3] = { { "string_split", "value" }, { "generate_series", "value" }, { "openjson", "key", "value" }, { "openjson", "type" } };

static void columns(Q *q, int s, ColFn fn, void *ctx, int depth)
{
	const Src x = *src(q, s);
	int c = cte_of(q, &x);
	if (depth > 40 || !left) return;
	left--;
	if (x.piv) pivot(q, s, fn, ctx, depth);
	else if (x.cola) listed(q, x.cola, fn, ctx);
	else if (x.q >= 0) outputs(q, x.q, fn, ctx, depth);
	else if (c >= 0) {
		const Cte y = AT(Cte, q->c, c);
		if (y.cola) listed(q, y.cola, fn, ctx);
		else outputs(q, y.q, fn, ctx, depth + 1);
	} else if (x.part[0] != NONE && !trigger(q, NM(q, x.part[0]), fn, ctx, depth)) {
		int own = 0;
		for (size_t i = 0; x.fn && !dia && i < sizeof tvf / sizeof *tvf; i++)
			if (!strcasecmp(NM(q, x.part[0]), tvf[i][0])) for (int k = 1; k < 3 && tvf[i][k]; k++) fn(ctx, tvf[i][k], NULL), own = 1;
		if (own) return;
		Once o = { .fn = fn, .ctx = ctx };
		const char *db = part(q, &x, 2);
		table_columns(q, db ? db : "", part(q, &x, 1), NM(q, x.part[0]), once, &o, depth);
		if (!o.n && x.fn && dia == 'p') fn(ctx, NM(q, x.as != NONE ? x.as : x.part[0]), NULL);   /* a function's one value */
		str_free(&o.got);
	}
}

/* ---- the names a place takes ---- */

typedef struct { int i, pri; size_t w, menu; const char *kind; } Name;
static Str names, nn;   /* what is given, as Names; their texts */

static void name(const char *w, const char *kind, const char *menu, int pri)
{
	char s[2 * SCOPE_NAME];
	if (low && *kind != 'K') {   /* an unquoted name of Oracle's or Db2's, as the statement writes its own */
		int q = 0;
		snprintf(s, sizeof s, "%s", w), w = s;
		for (char *c = s; *c; c++) q ^= *c == '"', *c = (char)(q ? *c : tolower((unsigned char)*c));
	}
	Name n = { COUNT(Name, names), pri, intern(&nn, w, strlen(w)), menu && *menu ? intern(&nn, menu, strlen(menu)) : NONE, kind };
	if (n.w != NONE && *w && *w != '.' && w[strlen(w) - 1] != '.') push(&names, &n, sizeof n);
}
static void quoted(const char *w, const char *kind, const char *menu, int pri)
{
	char o[SCOPE_NAME];
	name(scope_quote(o, w, dia), kind, menu, pri);
}
static void column(void *ctx, const char *w, const char *type) { quoted(w, "Column", type, *(int *)ctx); }
static void parameter(void *ctx, const char *w, const char *type)
{
	char o[SCOPE_NAME], b[SCOPE_NAME + 4];
	(void)ctx;
	snprintf(b, sizeof b, dia ? "%s => " : "%s", *w == '@' ? w : scope_quote(o, w, dia)), name(b, "Parameter", type, -1);
}

static const char *kind_name(char k)
{
	switch (k) {
	case 'V': return "View";
	case 'P': return "Procedure";
	case 'F': return "Table function";
	case 'S': return "Scalar function";
	case 'Y': return "Synonym";
	case 'Q': return "Sequence";
	case 'U': return "Type";
	case 'G': return "Package";
	case 'D': return "Database";
	case 'B': case 'f': return "Function";
	default: return "Table";
	}
}

/* the objects of kinds: those of schema, bare; or all as a bare place
   writes them, and the schemas.  schemas: those alone (after a database) */
typedef struct { const char *kinds, *schema; int schemas, bare, n; char last[SCOPE_NAME]; } Objs;
static void obj(void *ctx, const SqlName *o)
{
	Objs *x = ctx;
	char s[SCOPE_NAME], w[SCOPE_NAME], b[2 * SCOPE_NAME];
	x->n++;
	if (*o->schema && !x->schema && o->kind != 'B' && strcmp(x->last, o->schema) && !(dia == 'o' && !x->bare)) {
		snprintf(x->last, sizeof x->last, "%s", o->schema);
		if (x->schemas) quoted(o->schema, "Schema", NULL, 0);
	}
	if (!strchr(x->kinds, o->kind)) return;
	if (x->schema) { if (!strcasecmp(o->schema, x->schema)) quoted(o->name, kind_name(o->kind), o->type, 0); return; }
	if (x->schemas > 1 || (dia == 'o' && strchr("SP", o->kind) && !at_home(o->schema))) return;   /* a package's, after its name and a dot */
	int sys = system_schema(o->schema), free = !*o->schema || (o->kind == 'S' && !dia ? 0 : at_home(o->schema));
	if (sys && !free) {   /* the server's own: bare where a query may, after the others */
		if (!strcasecmp(o->schema, "information_schema") || (!dia && (o->kind != 'P' || strncasecmp(o->name, "sp_", 3)))) return;
		quoted(o->name, kind_name(o->kind), o->type, 2);
	} else if (free) quoted(o->name, kind_name(o->kind), o->type, o->kind == 'D' ? 1 : 0);
	else snprintf(b, sizeof b, "%s.%s", scope_quote(s, o->schema, dia), scope_quote(w, o->name, dia)), name(b, kind_name(o->kind), o->type, 0);
}

static void homes(void *ctx, const SqlName *o)
{
	(void)ctx;
	if (o->kind == 'H' && nhome < 8) snprintf(home[nhome++], sizeof *home, "%s", o->name);
}

/* the names of kinds at a place that says schema and database or not */
static void objects(Q *q, const char *kinds, const char *db, const char *schema)
{
	Objs x = { .kinds = kinds, .schema = schema, .schemas = !schema && *kinds != 'D' };
	int known;
	if (schema && !*db) {
		catalog("", NULL, obj, &x);
		Objs d = { .kinds = "", .schemas = 2 };
		if (!dia) catalog(schema, NULL, obj, &d);   /* after a database its schemas */
	} else catalog(db, NULL, obj, &x);
	known = x.n;
	if (!strpbrk(kinds, "T") || *db) return;
	for (int p = 0; p < 2; p++) {   /* the file's: the ones it makes, and those it only names while no server says better */
		const Str *f = p ? &q->v : &I.f;
		for (int i = 0; i < COUNT(Fact, *f); i++) {
			const Fact *y = &AT(Fact, *f, i);
			const char *b = p ? q->nm.s : I.nm.s, *sc = y->sc == NONE ? NULL : b + y->sc, *w = b + y->w;
			char s[SCOPE_NAME], o[SCOPE_NAME], full[2 * SCOPE_NAME];
			if (!(y->kind == 'T' || (y->kind == 'I' && *w == '#') || (y->kind == 'N' && !known)) || (schema && (!sc || strcasecmp(sc, schema)))) continue;
			if (*w == '@') name(w, "Table", NULL, 0);
			else if (schema || !sc || at_home(sc)) quoted(w, "Table", NULL, 0);
			else snprintf(full, sizeof full, "%s.%s", scope_quote(s, sc, dia), scope_quote(o, w, dia)), name(full, "Table", NULL, 0);
		}
	}
}

/* the columns a bare name can mean, in the order of their tables: one two
   tables have as Q.name; an inner block's hides an outer's */
typedef struct { int i, s, lv; size_t w, ty; } Col;
static Str cols, cn;
static int cs, clv;
static void col(void *ctx, const char *w, const char *type)
{
	Col c = { COUNT(Col, cols), cs, clv, intern(&cn, w, strlen(w)), type ? intern(&cn, type, strlen(type)) : NONE };
	(void)ctx;
	if (c.w != NONE) push(&cols, &c, sizeof c);
}
static int by_col(const void *x, const void *y)
{
	const Col *a = x, *b = y;
	int c = strcasecmp(cn.s + a->w, cn.s + b->w);
	return c ? c : a->lv != b->lv ? a->lv - b->lv : a->i - b->i;
}
static int by_i(const void *x, const void *y) { return *(const int *)x - *(const int *)y; }   /* Cols or Names as given */

static void bare_columns(Q *q, Lvl l, int clause, int own, int pri)
{
	const Lvl from = l;
	cols.n = cn.n = 0, clv = 0;
	if (clause == C_ORDER && own >= 0) cs = -1, outputs(q, own, col, NULL, 0);
	do {
		clv++;
		for (cs = 0; cs < COUNT(Src, q->s); cs++) if (sees(q, cs, l)) {
			columns(q, cs, col, NULL, 0);
			const Src *x = src(q, cs);
			size_t n = x->as != NONE ? x->as : x->part[0];
			if (n != NONE) quoted(NM(q, n), "Alias", x->as != NONE && x->part[0] != NONE ? NM(q, x->part[0]) : NULL, pri);
		}
	} while (out(q, &l));
	if (clause == C_GROUP && dia == 'p' && own >= 0) cs = -1, clv = 1 << 20, outputs(q, own, col, NULL, 0);
	int n = COUNT(Col, cols), k = 0;
	Col *c = (Col *)(void *)cols.s;
	if (n) qsort(c, (size_t)n, sizeof *c, by_col);
	for (int i = 0, j; i < n; i = j) {
		int two = 0, one = 0;
		for (j = i; j < n && !strcasecmp(cn.s + c[j].w, cn.s + c[i].w); j++) two |= c[j].lv == c[i].lv && c[j].s != c[i].s;
		for (int m = 0; two && m < COUNT(Fact, q->v); m++) one |= AT(Fact, q->v, m).kind == 'J' && !strcasecmp(NM(q, AT(Fact, q->v, m).w), cn.s + c[i].w);
		for (int m = i, s = -2; m < j && (two && !one ? 1 : m == i); m++) {
			if (c[m].s == s) continue;
			s = c[m].s, c[k] = c[m], c[k++].lv = two && !one;
		}
	}
	if (k) qsort(c, (size_t)k, sizeof *c, by_i);
	for (int i = 0; i < k; i++) {
		char a[SCOPE_NAME], b[SCOPE_NAME], w[2 * SCOPE_NAME];
		const char *ty = c[i].ty == NONE ? NULL : cn.s + c[i].ty;
		if (!c[i].lv) { quoted(cn.s + c[i].w, "Column", ty, pri); continue; }
		const Src *x = src(q, c[i].s);
		size_t n0 = x->as != NONE ? x->as : x->part[0];
		if (n0 != NONE && find(q, from, NULL, NM(q, n0)) == c[i].s) snprintf(w, sizeof w, "%s.%s", scope_quote(a, NM(q, n0), dia), scope_quote(b, cn.s + c[i].w, dia)), name(w, "Column", ty, pri);
	}
}

/* the dialect's words, the common ones and those the file uses before the
   rest (sel: select before self; int where the file declares one); a
   server's functions come with its names, but those it does not list */
static void list(const char *w, const char *kind, int pri)
{
	char b[64];
	for (size_t n; *w; w += n + (w[n] == ' ')) n = strcspn(w, " "), snprintf(b, sizeof b, "%.*s", (int)n, w), name(b, kind, NULL, pri);
}
static void words(int at)
{
	for (size_t i = 1; !dia && i <= tsql_nwords; i++) {
		const char *w = tsql_name(i);
		int c = tsql_word(w, strlen(w), NULL);
		if (c && (*w == '@') == at) name(w, c & TQ_FUNCTION ? "Function" : "Keyword", NULL, at || !((c & (TQ_RECASE | TQ_FUNCTION)) || (i < sizeof I.seen && I.seen[i])));
	}
	if (at || !dia) return;
	list(dia == 'p' ? pg_words : dia == 'o' ? ora_words : db2_words, "Keyword", 0);
	if (dia == 'p') list(pg_more, "Keyword", 1);
	else list(dia == 'o' ? ora_functions : db2_functions, "Function", 0);
}

static int by_name(const void *x, const void *y)
{
	const Name *a = x, *b = y;
	int c = strcasecmp(nn.s + a->w, nn.s + b->w);
	if (!c) c = strcmp(a->kind, b->kind);
	return c ? c : a->i - b->i;
}

int scope_names(Editor *e, size_t a, size_t z, ScopeFn fn, void *ctx)
{
	const Text *t = e->buf->text;
	Q *q = &qs[lv = 0];
	char w[3][SCOPE_NAME], c0 = 0;
	const char *p[3] = { NULL, NULL, NULL };   /* the names before the word's dots, nearest first */
	int np = 0, j = 0, r = SCOPE_NAMES;
	E = e, wait = nhome = 0, left = 20000, names.n = nn.n = 0;
	if (!fits(e->buf) || I.dia != scope_dialect(t)) index_all(e->buf, a, z);
	dia = I.dia;
	while (j < NSEG && seg(j, t) <= a) j++;
	low = small = 0;
	if (!lex(q, t, j ? seg(j - 1, t) : 0, seg(j, t), a, z)) return 0;
	low = small && (dia == 'o' || dia == 'd');
	catalog("", NULL, homes, NULL);
	if (nhome < 8 && !at_home("dbo") && !dia) strcpy(home[nhome++], "dbo");
	if (!nhome && dia == 'p') strcpy(home[nhome++], "public");
	text_read(t, a, &c0, a < z);
	/* the names and dots before the word, taken out: Q. as if it were not
	   there yet */
	int c = 0;
	while (c < q->n && TK(q, c)->s < a) c++;
	int h = c;
	while (np < 3 && is(q, h - 1, '.') && (np || TK(q, h - 1)->s + 1 == a)) {
		int has = h > 1 && (TK(q, h - 2)->k == TQ_WORD || isname(q, h - 2));
		snprintf(w[np], sizeof *w, "%s", has ? NM(q, TK(q, h - 2)->w) : ""), p[np] = w[np], np++, h -= 1 + has;
	}
	if (h < c) {
		memmove(TK(q, h), TK(q, c), (size_t)(q->n - c) * sizeof(Tk));
		q->n -= c - h, q->t.n -= (size_t)(c - h) * sizeof(Tk);
		for (int i = 0; i < q->n; i++) if (TK(q, i)->m >= c) TK(q, i)->m -= c - h;
	}
	parse(q, h), guess(q);
	const Fr *f = &q->at;
	Lvl l = place(q, f, h, f->lat);
	if (f->clause == C_ORDER && f->own >= 0 && blk(q, f->own)->first != f->own) l.b = -1;   /* after a UNION its names alone */
	int k = kw(q, h - 1), k2 = kw(q, h - 2), g = f->own >= 0 ? blk(q, f->own)->tgt : -1, first = -1;
	const char *kinds = NULL;
	if (k == K_EXISTS && f->clause == C_DDL) k = kw(q, h - 3 - (k2 == K_LOGIC));   /* DROP TABLE IF EXISTS */
	if (k == K_EXEC || (op(q, h - 1, '=') && kw(q, h - 3) == K_EXEC && TK(q, h - 2)->k == TQ_VAR)) kinds = "P";
	else if (k == K_FOR && k2 == K_VALUE) kinds = "Q";
	else if (k == K_USE) kinds = "D";
	else if (k == K_REFERENCES || k == K_TABLE) kinds = "T";
	else if (f->clause == C_DDL && k == K_VIEW) kinds = "V";
	else if (f->clause == C_DDL && k == K_PROC) kinds = "P";
	else if (f->clause == C_DDL && k == K_FUNCTION) kinds = "SF";
	else if (f->clause == C_DDL && k == K_SEQUENCE) kinds = "Q";
	else if (f->clause == C_DDL && k == K_SYNONYM) kinds = "Y";
	else if (f->clause == C_DDL && k == K_TYPE) kinds = "U";
	else if (f->clause == C_DDL && k == K_PACKAGE) kinds = "G";
	else if (f->clause == C_DDL && k == K_DATABASE) kinds = "D";
	else if (f->clause == C_DDL && k == K_ON) kinds = "TVPSF";
	else if ((f->clause == C_FROM && !f->st)) kinds = dia ? "TVFYf" : "TVFYD";
	else if ((f->clause == C_TARGET || f->clause == C_INTO) && !f->st) kinds = dia ? "TVY" : "TVYD";
	int type = (k == K_AS && f->open > 0 && kw(q, f->open - 1) == K_CAST) || (f->clause == C_DECL && h && TK(q, h - 1)->k == TQ_VAR) || cast(q, h - 1)
	        || (f->clause == C_DDL && f->st == 1 && f->open >= 0 && isname(q, h - 1) && (is(q, h - 2, '(') || is(q, h - 2, ',')));
	if (c0 == '@') {   /* the variables, and a procedure's parameters */
		if (f->clause == C_EXEC && f->open >= 0) {
			int i = f->open + 1;
			size_t part[3];
			if (op(q, i + 1, '=')) i += 2;
			while (is(q, i + 1, '.')) i += 2;
			chain(q, i, part);
			if (part[0] != NONE && (h - 1 == i || is(q, h - 1, ','))) look(part[2] == NONE ? "" : NM(q, part[2]), part[1] == NONE ? NULL : NM(q, part[1]), NM(q, part[0]), "P", 'p', parameter, NULL, 0);
		}
		for (int s = 0; s < 2; s++) {
			const Str *v = s ? &q->v : &I.f;
			for (int i = 0; i < COUNT(Fact, *v); i++) {
				const Fact *x = &AT(Fact, *v, i);
				const char *b = s ? q->nm.s : I.nm.s;
				if (kinds ? x->kind == 'T' && b[x->w] == '@' : x->kind == 'V') name(b + x->w, kinds ? "Table" : "Variable", x->ty == NONE ? NULL : b + x->ty, 0);
			}
		}
		if (!kinds) words(1);
	} else if (kinds) {
		for (size_t i = 0; !np && !dia && f->clause == C_FROM && i < sizeof tvf / sizeof *tvf; i++) name(tvf[i][0], "Function", NULL, 1);
		if (np < 3) objects(q, kinds, np > 1 ? p[1] : "", np ? *p[0] ? p[0] : "dbo" : NULL);
		for (int i = 0; !np && f->clause == C_FROM && i < COUNT(Cte, q->c); i++) {
			const Cte *y = &AT(Cte, q->c, i);
			if (y->end < h && h <= y->z) quoted(NM(q, y->name), "Table", NULL, 0);
		}
		if (!np && (k == K_DELETE || k == K_MERGE || k == K_INSERT)) words(0), r |= SCOPE_WORDS;
	} else if (type) {
		objects(q, "U", np > 1 ? p[1] : "", np ? p[0] : NULL);
		if (!np) words(0), r |= SCOPE_WORDS;
	} else if (f->clause == C_COLS && !np) {   /* INSERT INTO t (: t's */
		first = l.b >= 0 ? blk(q, l.b)->tgt : -1;
		if (first >= 0) columns(q, first, column, &(int){ 0 }, 0);
	} else if (np) {
		int s = np < 3 ? find(q, l, np > 1 ? p[1] : NULL, p[0]) : -1, no = 0;
		if (np == 1 && f->clause == C_BACK && g >= 0 && (!strcasecmp(p[0], "inserted") || !strcasecmp(p[0], "deleted") || !strcasecmp(p[0], "excluded"))) s = g;
		if (np == 1 && f->clause == C_SET && dia == 'p' && !strcasecmp(p[0], "excluded")) s = g;
		if (s >= 0) columns(q, s, column, &no, 0);
		else if (np == 1 && dia == 'o' && look("", NULL, p[0], "Q", 'c', column, &no, 0)) name("nextval", "Keyword", NULL, 0), name("currval", "Keyword", NULL, 0);
		else if (np < 3) objects(q, dia == 'o' && f->own < 0 ? "SPQ" : dia == 'o' || dia == 'd' ? "SQ" : "S", np > 1 ? p[1] : "", p[0]);
		int from = f->own >= 0 && l.b != f->own;   /* an ORDER BY no table is seen from */
		for (int i = 0; i < COUNT(Src, q->s); i++) from |= src(q, i)->b == l.b;
		if (!names.n && !from) {   /* no FROM yet: Q may be a table's own name */
			Src x = { { NONE, NONE, NONE }, NONE, -1, h, h, -1, 0, 0, 0, 0, 0 };
			for (int i = 0; i < np; i++) if (*p[i]) x.part[i] = intern(&q->nm, p[i], strlen(p[i]));
			if ((s = push(&q->s, &x, sizeof x)) >= 0) columns(q, s, column, &no, 0);
		}
	} else {
		/* a column goes after an operator or a word that takes one; after
		   a name or a value the words come first */
		int here = h && (TK(q, h - 1)->k == TQ_OP || is(q, h - 1, ',') || is(q, h - 1, '(') || k == K_SELECT || k == K_DISTINCT || k == K_WHERE || k == K_LOGIC || k == K_ON || k == K_BY || k == K_THEN || k == K_ELSE || k == K_CASE || k == K_SET || k == K_RETURNING || k == K_OUTPUT);
		if (f->open > 0 && kw(q, f->open - 1) == K_USING) {   /* JOIN t USING (: t's */
			for (int i = 0; i < COUNT(Src, q->s); i++) if (src(q, i)->b == l.b && src(q, i)->at < h) first = i;
			if (first >= 0) columns(q, first, column, &(int){ -1 }, 0);
		} else if (f->clause == C_SET && (k == K_SET || is(q, h - 1, ',')) && g >= 0) columns(q, g, column, &(int){ -1 }, 0);
		else if (f->clause != C_DDL || (f->open < 0 && (q->ddl[0] == NONE || isname(q, h - 1)))) bare_columns(q, l, f->clause, f->own, here ? -1 : 1);
		else {   /* a CREATE TABLE's list, or CREATE INDEX i ON t (, REFERENCES t ( */
			size_t part[3] = { q->ddl[0], q->ddl[1], NONE };
			int o = kw(q, chain(q, f->open - 1, part));
			if (o != K_ON && o != K_REFERENCES) part[0] = q->ddl[0], part[1] = q->ddl[1];
			if (part[0] != NONE) table_columns(q, "", part[1] == NONE ? NULL : NM(q, part[1]), NM(q, part[0]), column, &(int){ -1 }, 0);
		}
		if (dia && f->open > 0 && (is(q, h - 1, '(') || is(q, h - 1, ',')) && isname(q, f->open - 1)) {   /* f(: its parameters */
			size_t part[3];
			chain(q, f->open - 1, part);
			look("", part[1] == NONE ? NULL : NM(q, part[1]), NM(q, part[0]), "PSF", 'p', parameter, NULL, 0);
		}
		if (f->own >= 0 || f->clause == C_EXPR || dia == 'o') objects(q, dia == 'o' ? f->own < 0 ? "SBQGP" : "SBQG" : dia ? "SBf" : "S", "", NULL);   /* PL/SQL calls a procedure by its name */
		words(0), r |= SCOPE_WORDS;
	}
	/* each name once, the first of it (a function that is a keyword too, once) */
	int n = COUNT(Name, names), m = 0;
	Name *v = (Name *)(void *)names.s;
	if (n) qsort(v, (size_t)n, sizeof *v, by_name);
	for (int i = 0; i < n; i++) if (!m || strcasecmp(nn.s + v[m - 1].w, nn.s + v[i].w) || (strcmp(v[m - 1].kind, v[i].kind) && !(!strcmp(v[m - 1].kind, "Function") && *v[i].kind == 'K'))) v[m++] = v[i];
	if (m) qsort(v, (size_t)m, sizeof *v, by_i);
	for (int i = 0; i < m; i++) fn(ctx, nn.s + v[i].w, v[i].kind, v[i].menu == NONE ? NULL : nn.s + v[i].menu, v[i].pri);
	return r | (wait ? SCOPE_WAIT : 0);
}
