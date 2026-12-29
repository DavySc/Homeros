/* Is it still the same query? (same.h): tiny databases made of the queries'
   own constants, each sent as WITH queries in the place of the tables, so
   nothing is made on the server. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "db.h"
#include "flow.h"
#include "names.h"
#include "net.h"
#include "same.h"
#include "tsql.h"

enum { ROWS = 12, KEY = 32 };   /* the most rows of a table; columns of a key, both servers' most */
typedef struct {
	long long id;
	const char *name, *type;
	int t, null, dec;    /* dec: digits after the point */
	char f;              /* n number, s string, t date, h time, b bit, g GUID, x only NULL */
	size_t len;          /* a string's most bytes */
	double hi;           /* a number's most, and -hi its least (a tinyint's 0) */
	Str own, any;        /* its values (size_t, into Same.v): the constants compared with a column of its name; common ones, then every constant */
	size_t usual;        /* how many of any are the common ones */
} Col;
typedef struct { long long id; int t, to, n, col[KEY], ref[KEY]; } Key;   /* to: the table a foreign key is to, -1 a unique key */
struct Same {
	int kind, nt, nc, nk;
	Text *q[2];
	Str decl, ans, h, id, c, k;   /* the answer, cut into the names below; FlowTable, its id, Col, Key */
	Str v, cell;                  /* the values' text, each NUL-ended, 0 NULL; a database's, ROWS a column */
	int *rows;
	unsigned r;
};
#define H(m) ((FlowTable *)(void *)(m)->h.s)
#define C(m) ((Col *)(void *)(m)->c.s)
#define K(m) ((Key *)(void *)(m)->k.s)
#define V(m, c, i) (((size_t *)(void *)(m)->cell.s)[(c) * ROWS + (i)])

Same *same_new(int kind, Text *old, Text *now, const char *decl)
{
	Same *m = old && now ? calloc(1, sizeof *m) : NULL;
	if (m && !str_addz(&m->decl, decl) && !str_add(&m->v, "", 1)) return m->kind = kind, m->q[0] = old, m->q[1] = now, m;
	if (m) str_free(&m->decl), free(m);
	if (old) text_free(old);
	if (now) text_free(now);
	return NULL;
}

void same_free(Same *m)
{
	if (!m) return;
	for (int i = 0; i < m->nc; i++) str_free(&C(m)[i].own), str_free(&C(m)[i].any);
	for (int i = 0; i < 2; i++) text_free(m->q[i]);
	Str *s[] = { &m->decl, &m->ans, &m->h, &m->id, &m->c, &m->k, &m->v, &m->cell };
	for (size_t i = 0; i < sizeof s / sizeof *s; i++) str_free(s[i]);
	free(m->rows), free(m);
}

static int over(Same *m, int i, const char *made, int n, Str *q) { return flow_over(m->q[i], 0, text_len(m->q[i]), m->kind, made, H(m), (size_t)n, q); }

int same_ask(Same *m, Str *q)
{
	Str w = { 0 };
	int r = 0, k;
	for (int i = 0; i < 2 && !r; i++) {
		TsqlRd d = { .t = m->q[i] };
		if ((r = over(m, i, "", 0, &w))) break;
		w.n = 0;
		for (size_t p = 0, e; !r && (e = tsql_token(&d, p, &k)) > p; p = e) {
			if ((k != TQ_WORD && k != TQ_IDENT) || e - p > 130) continue;
			r = str_addz(q, q->n ? ", " : "") || str_addz(q, m->kind ? "'" : "N'");
			for (size_t j = p + (k == TQ_IDENT); !r && j < e - (k == TQ_IDENT); j++) {
				char c = (char)tsql_byte(&d, j);
				if (k == TQ_WORD && m->kind && c >= 'A' && c <= 'Z') c = (char)(c + 32);   /* PostgreSQL's names */
				r = str_add(q, "''", c == '\'') || str_add(q, &c, c != '\'');
			}
			r = r || str_add(q, "'", 1) ? -1 : 0;
		}
	}
	str_free(&w), w = *q, *q = (Str){ 0 };
	const char *x = names_keys[m->kind ? DB_PG : DB_TDS], *at = strstr(x, "%s");
	if (!r && (str_add(q, x, (size_t)(at - x)) || str_add(q, w.s, w.n) || str_addz(q, at + 2))) r = -1;
	str_free(&w);
	return r;
}

/* s[0, n) as a value of column c, into l */
static int value(Same *m, Str *l, const char *s, size_t n)
{
	size_t at = m->v.n;
	return str_add(&m->v, s, n) || str_add(&m->v, "", 1) || str_add(l, (const char *)&at, sizeof at);
}

static int number(Same *m, const Col *c, Str *l, double v)
{
	char b[400];
	return v <= c->hi && v >= (c->hi == 255 ? 0 : -c->hi) && value(m, l, b, (size_t)snprintf(b, sizeof b, "%.*f", c->dec, v));
}

/* a constant of the queries (str: a string) and its neighbours, as far as
   column c can hold them, into l */
static int constant(Same *m, const Col *c, Str *l, const char *s, int str)
{
	size_t n = strlen(s);
	char *z, b[16];
	int y, o, d;
	double v = strtod(s, &z);
	if (c->f == 'n') return n && !*z && (number(m, c, l, v - 1) || number(m, c, l, v) || number(m, c, l, v + 1));
	if (c->f == 's') {
		char x[260];
		int k = snprintf(x, sizeof x, "%sx", s);
		return n < sizeof x - 1 && (value(m, l, s, n < c->len ? n : c->len) || (str && n < c->len && value(m, l, x, (size_t)k)));
	}
	if (c->f == 't' && !str) return v > 1900 && v < 2100 && value(m, l, b, (size_t)snprintf(b, sizeof b, "%04d0615", (int)v));   /* year(d) = 2026 */
	if (c->f == 't' && (sscanf(s, "%4d-%2d-%2d", &y, &o, &d) == 3 || sscanf(s, "%4d%2d%2d", &y, &o, &d) == 3)) {
		if (value(m, l, s, n)) return 1;
		for (int i = -1; i < 2; i += 2)
			if (y > 1753 && y < 9999 && o > 0 && o < 13 && d + i > 0 && d + i < 29 && value(m, l, b, (size_t)snprintf(b, sizeof b, "%04d%02d%02d", y, o, d + i))) return 1;
		return 0;
	}
	return ((c->f == 'h' && sscanf(s, "%2d:%2d", &y, &o) == 2) || (c->f == 'g' && n == 36)) && value(m, l, s, n);
}

/* what column c's type (names_keys) can hold, and values any query may meet */
static int typed(Same *m, Col *c)
{
	static const struct { const char *w; char f; double hi; } T[] = {
		{ "tinyint", 'n', 255 }, { "smallint", 'n', 32767 }, { "int", 'n', 2147483647 }, { "integer", 'n', 2147483647 }, { "bigint", 'n', 1e15 },
		{ "decimal", 'n', 1e9 }, { "numeric", 'n', 1e9 }, { "money", 'n', 1e9 }, { "smallmoney", 'n', 2e5 }, { "float", 'n', 1e9 }, { "real", 'n', 1e6 }, { "double", 'n', 1e9 },
		{ "boolean", 'b', 0 }, { "bit", 'b', 0 }, { "char", 's', 0 }, { "character", 's', 0 }, { "varchar", 's', 0 }, { "nchar", 's', 0 }, { "nvarchar", 's', 0 }, { "text", 's', 0 }, { "ntext", 's', 0 }, { "sysname", 's', 0 }, { "citext", 's', 0 }, { "name", 's', 0 },
		{ "datetime", 't', 0 }, { "datetime2", 't', 0 }, { "datetimeoffset", 't', 0 }, { "date", 't', 0 }, { "smalldatetime", 't', 0 }, { "timestamp", 't', 0 }, { "time", 'h', 0 }, { "uniqueidentifier", 'g', 0 }, { "uuid", 'g', 0 } };
	static const char *const usual[] = { ['s'] = "a b c 1 2", ['t'] = "20260101 20260102 20260201", ['h'] = "08:00 12:00", ['b'] = "0 1",
		['g'] = "00000000-0000-0000-0000-000000000001 00000000-0000-0000-0000-000000000002 00000000-0000-0000-0000-000000000003" };
	char *nn = strstr(c->type, " not null"), *b = strchr(c->type, '(');
	if (nn) *nn = 0;
	size_t n = strcspn(c->type, " (");
	c->null = !nn, c->f = 'x', c->len = (size_t)-1;
	for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (n == strlen(T[i].w) && !strncasecmp(c->type, T[i].w, n)) { c->f = T[i].f, c->hi = T[i].hi; break; }
	if (strchr(c->type, '[') || (m->kind ? !strncmp(c->type, "bit", 3) : !strcasecmp(c->type, "timestamp"))) c->f = 'x';   /* an array; bit(8); a rowversion */
	int p = 0, s = 0, k = b ? sscanf(b, "(%d,%d", &p, &s) : 0;
	if (c->f == 's' && k) c->len = (size_t)p;
	if (c->f == 'n' && c->hi != 255 && c->hi != 32767 && c->hi != 2147483647 && c->hi != 1e15) c->dec = b ? (s < 0 ? 0 : s) : 2;   /* its fraction */
	if (c->f == 'n' && b) for (c->hi = 1, p -= c->dec; p > 0 && c->hi < 1e9; p--) c->hi *= 10;
	if (c->f == 'n' && b) c->hi -= c->dec ? .5 : 1;
	int bad = 0;
	for (int i = 0; c->f == 'n' && i <= ROWS; i++) bad |= number(m, c, &c->any, i);
	if (c->f == 'n' && c->dec) bad |= number(m, c, &c->any, .5);
	for (const char *w = c->f != 'n' && c->f != 'x' ? usual[(int)c->f] : ""; *w; w += strcspn(w, " "), w += *w == ' ') bad |= value(m, &c->any, w, strcspn(w, " "));
	return c->usual = c->any.n / sizeof(size_t), bad;
}

/* the constants of t to the columns they may be values of */
static int constants(Same *m, const Text *t)
{
	TsqlRd r = { .t = t };
	char s[256];
	const char *w = "";   /* the column named last */
	int k, bad = 0;
	for (size_t p = 0, e; !bad && (e = tsql_token(&r, p, &k)) > p; p = e) {
		int id = k == TQ_WORD || k == TQ_IDENT;
		if (!id && k != TQ_STRING && k != TQ_NUMBER) continue;
		size_t a = p, z = e, n = 0;
		while (!id && k == TQ_STRING && tsql_byte(&r, a) != '\'') a++;   /* N'..' */
		if (k != TQ_WORD && k != TQ_NUMBER) a++, z--;
		for (; a < z && n < sizeof s - 1; a++) if ((s[n++] = (char)tsql_byte(&r, a)) == '\'') a++;   /* '' */
		s[n] = 0;
		for (int i = 0; id && i < m->nc; i++) if (!strcasecmp(C(m)[i].name, s)) { w = C(m)[i].name; break; }
		for (int i = 0; !id && a >= z && i < m->nc && !bad; i++) {
			Col *c = &C(m)[i];
			bad = constant(m, c, &c->any, s, k == TQ_STRING) || (!strcasecmp(c->name, w) && constant(m, c, &c->own, s, k == TQ_STRING));
		}
	}
	return bad;
}

static int table(const Same *m, long long id)
{
	for (int i = 0; i < m->nt; i++) if (((const long long *)(const void *)m->id.s)[i] == id) return i;
	return -1;
}
static int column(const Same *m, int t, long long id)
{
	for (int i = 0; i < m->nc; i++) if (C(m)[i].t == t && C(m)[i].id == id) return i;
	return -1;
}

int same_tables(Same *m, const Str *o)
{
	if (str_add(&m->ans, o->s, o->n)) return -1;
	int bad = 0;
	for (char *p = m->ans.s, *end = p + m->ans.n, *z; !bad && p < end && (z = memchr(p, '\n', (size_t)(end - p))); p = z + 1) {
		char *f[6];
		int n = 0;
		*z = 0;
		if ((unsigned char)*p != 0xFF) continue;
		for (char *q = p + 1; n < 6 && q; n++) f[n] = q, q = strchr(q, '\t'), q ? *q++ = 0 : 0;
		if (n < 6) continue;
		for (int i = 3; i < 6; i++) f[i][net_unesc(f[i], strlen(f[i]))] = 0;
		int k = atoi(f[0]), t = table(m, atoll(f[1]));
		long long id = atoll(k == 1 ? f[1] : f[2]);
		if (k == 1) {
			bad = str_add(&m->h, (const char *)&(FlowTable){ f[3], f[4], atoi(f[5]), 0 }, sizeof(FlowTable)) || str_add(&m->id, (const char *)&id, sizeof id), m->nt += !bad;
		} else if (t < 0) continue;
		else if (k == 2) {
			Col c = { .id = id, .t = t, .name = f[3], .type = f[4] };
			bad = typed(m, &c) || str_add(&m->c, (const char *)&c, sizeof c), m->nc += !bad;
		} else {
			int to = k == 4 ? table(m, atoll(f[4])) : -1, c = column(m, t, atoll(f[3])), r = k == 4 ? column(m, to, atoll(f[5])) : -1;
			if (c < 0 || (k == 4 && r < 0)) continue;
			Key *l = m->nk ? &K(m)[m->nk - 1] : NULL;
			if (!l || l->id != id || l->t != t || l->to != to) {   /* an index and a foreign key may have one number */
				bad = str_add(&m->k, (const char *)&(Key){ .id = id, .t = t, .to = to }, sizeof(Key)), m->nk += !bad;
				if (bad) break;
				l = &K(m)[m->nk - 1];
			}
			if (l->n < KEY) l->col[l->n] = c, l->ref[l->n++] = r;
		}
	}
	Text *d = text_new(m->decl.s, m->decl.n);
	bad = bad || !d || constants(m, m->q[0]) || constants(m, m->q[1]) || constants(m, d);
	if (d) text_free(d);
	size_t no = 0;
	for (int i = 0; i < m->nc * ROWS && !bad; i++) bad = str_add(&m->cell, (const char *)&no, sizeof no);
	if (bad || !(m->rows = calloc((size_t)m->nt + 1, sizeof *m->rows))) return -1;
	Str q = { 0 };
	int r = over(m, 0, "", m->nt, &q), used = 0;
	r = r ? r : over(m, 1, "", m->nt, &q);
	str_free(&q);
	for (int i = 0; i < m->nt && !r; i++) {
		used += H(m)[i].used;
		for (int j = 0; j < i; j++) if (H(m)[i].used && H(m)[j].used && !strcasecmp(H(m)[i].name, H(m)[j].name)) r = -5;
	}
	return r ? r : used;
}

static int rnd(Same *m, size_t n) { m->r ^= m->r << 13, m->r ^= m->r >> 17, m->r ^= m->r << 5; return (int)(m->r % n); }   /* xorshift32 */

static void cut(Same *m, int t, int i)   /* row i of t gone, the last in its place */
{
	m->rows[t]--;
	for (int c = 0; c < m->nc; c++) if (C(m)[c].t == t) V(m, c, i) = V(m, c, m->rows[t]);
}

/* row i of k's table against row j's of its key's: 1 the same, 0 not, -1 it has a NULL */
static int match(const Same *m, const Key *k, int i, int j)
{
	int all = 1;
	for (int x = 0; x < k->n; x++) {
		size_t a = V(m, k->col[x], i), b = V(m, k->to < 0 ? k->col[x] : k->ref[x], j);
		if (!a && (k->to >= 0 || m->kind)) return -1;   /* two NULLs are one key to SQL Server's index */
		all = all && !strcasecmp(m->v.s + a, m->v.s + b);
	}
	return all;
}

/* database d's rows: random, each foreign key then pointed at a row that is
   there, and what still breaks a key left out */
static void made(Same *m, int d)
{
	m->r = STR_HASH_STEP(STR_HASH0, d + 1) | 1;
	for (int t = 0; t < m->nt; t++) m->rows[t] = H(m)[t].used ? rnd(m, rnd(m, 2) ? ROWS + 1 : 5) : 0;
	for (int c = 0; c < m->nc; c++) {
		const Col *x = &C(m)[c];
		const size_t *own = (const size_t *)(void *)x->own.s, *any = (const size_t *)(void *)x->any.s;
		size_t no = x->own.n / sizeof *own, na = x->any.n / sizeof *any;
		int like = rnd(m, 2);   /* a row then often has another one's value: groups, and rows alike */
		for (int i = 0; i < m->rows[x->t]; i++)
			V(m, c, i) = i && like && rnd(m, 4) ? V(m, c, rnd(m, (size_t)i)) : !na || (x->null && !rnd(m, 4)) ? 0 : no && rnd(m, 2) ? own[rnd(m, no)] : any[rnd(m, rnd(m, 2) ? x->usual : na)];
	}
	for (int pass = 0; pass < 4; pass++)   /* a key to a key to a key */
		for (int l = 0; l < m->nk; l++) {
			Key *k = &K(m)[l];
			if (k->to < 0 || !m->rows[k->to]) continue;
			for (int i = 0; i < m->rows[k->t]; i++) {
				int p = rnd(m, (size_t)m->rows[k->to]);
				if (!match(m, k, i, p)) for (int x = 0; x < k->n; x++) V(m, k->col[x], i) = V(m, k->ref[x], p);
			}
		}
	for (int more = 1; more;) {   /* each turn leaves out a row or a value */
		more = 0;
		for (int l = 0; l < m->nk; l++) {
			Key *k = &K(m)[l];
			for (int i = m->rows[k->t] - 1; i >= 0 && (k->to < 0 || H(m)[k->to].used); i--) {
				int n = k->to < 0 ? i : m->rows[k->to], j = 0, null = -1;
				while (j < n && !match(m, k, i, j)) j++;
				if (k->to < 0 ? j == n || match(m, k, i, j) < 0 : j < n || match(m, k, i, 0) < 0) continue;
				for (int x = 0; x < k->n; x++) if (C(m)[k->col[x]].null) null = k->col[x];
				if (k->to >= 0 && null >= 0) V(m, null, i) = 0; else cut(m, k->t, i);
				more = 1;
			}
		}
	}
}

static int quoted(Str *q, const char *open, const char *s, char close)
{
	int bad = str_addz(q, open);
	for (; *s && !bad; s++) bad = str_add(q, s, 1) || (*s == close && str_add(q, s, 1));
	return bad || str_add(q, &close, 1);
}

/* the database's tables as WITH's queries, into q */
static int with(Same *m, Str *q)
{
	const char *o = m->kind ? "\"" : "[";
	char c = m->kind ? '"' : ']';
	int bad = 0;
	for (int t = 0; t < m->nt; t++) {
		if (!H(m)[t].used) continue;
		bad |= str_addz(q, q->n ? ", " : "") || quoted(q, o, H(m)[t].name, c);
		for (int part = 0; part < 3; part++) {   /* its columns, their values' types, the names of the values */
			const char *sep = part == 1 ? " as (select " : "(";
			if (part == 2) {
				bad |= str_addz(q, " from (values ");
				for (int i = 0; i < m->rows[t] || !i; i++, sep = ", (") {
					sep = i ? ", (" : "(";
					for (int j = 0; j < m->nc; j++) {
						if (C(m)[j].t != t) continue;
						size_t v = m->rows[t] ? V(m, j, i) : 0;
						bad |= str_addz(q, sep) || (v ? quoted(q, m->kind ? "'" : "N'", m->v.s + v, '\'') : str_addz(q, i ? "null" : "cast(null as varchar(9))")), sep = ", ";
					}
					bad |= str_addz(q, ")");
				}
				bad |= str_addz(q, ") v"), sep = "(";
			}
			for (int j = 0; j < m->nc; j++) {
				const Col *x = &C(m)[j];
				if (x->t != t) continue;
				bad |= str_addz(q, sep), sep = ", ";
				bad |= part == 0 ? quoted(q, o, x->name, c) : part == 2 ? str_addf(q, "c%d", j) : x->f == 'x' ? str_addf(q, "cast(null as %s)", x->type) : str_addf(q, "cast(c%d as %s)", j, x->type);
			}
			if (part != 1) bad |= str_addz(q, ")");
		}
		bad |= str_addz(q, m->rows[t] ? ")" : " where 1 = 0)");
	}
	return bad;
}

#define MARK "homeros_db"   /* the set before a database's two */

int same_db(Same *m, int d, Str *q)
{
	Str w = { 0 };
	if (d >= 0) made(m, d);
	int bad = (d >= 0 && with(m, &w)) || str_addf(q, "%sselect %d " MARK ";\n", m->kind ? "set transaction read only;\n" : "", d);
	for (int i = 0; i < 2 && !bad; i++) bad = over(m, i, w.n ? w.s : "", d < 0 ? 0 : m->nt, q) || str_addz(q, ";\n");
	str_free(&w);
	return bad ? -1 : 0;
}

typedef struct { const char *p; size_t n; int new; } Line;
static int byrow(const void *x, const void *y)
{
	const Line *a = x, *b = y;
	int c = memcmp(a->p, b->p, a->n < b->n ? a->n : b->n);
	return c ? c : a->n != b->n ? (a->n < b->n ? -1 : 1) : a->new - b->new;
}

/* the rows of r that only one query gives, or more often than the other;
   show: the first of them */
static size_t odd(Line *r, size_t n, Str *show, int *bad)
{
	enum { MOST = 100 };
	size_t all = 0;
	if (n) qsort(r, n, sizeof *r, byrow);
	for (size_t i = 0, j, k; i < n; i = j) {
		for (j = i, k = 0; j < n && r[j].n == r[i].n && !memcmp(r[j].p, r[i].p, r[i].n); j++) k += (size_t)r[j].new;
		size_t was = j - i - k, x = was > k ? was - k : k - was;
		for (size_t y = 0; show && y < x && all + y < MOST; y++) *bad |= str_addf(show, NET_ROW "%s\t%.*s\n", was > k ? "before" : "now", (int)r[i].n, r[i].p);
		all += x;
	}
	return all;
}

/* database d as tables, the cells before a row's its table's name */
static int tables(Same *m, int d, Str *show)
{
	int bad = 0;
	for (int t = (made(m, d), 0); t < m->nt; t++)
		for (int i = -1; i < m->rows[t] && H(m)[t].used; i++) {
			bad |= str_addz(show, i < 0 ? NET_HEAD : NET_ROW) || (i < 0 && net_esc(show, H(m)[t].name, strlen(H(m)[t].name)));
			for (int j = 0; j < m->nc; j++) {
				const char *v = C(m)[j].t != t ? NULL : i < 0 ? C(m)[j].name : V(m, j, i) ? m->v.s + V(m, j, i) : "";
				if (v) bad |= str_addz(show, "\t") || (i >= 0 && !V(m, j, i) ? str_addz(show, NET_NULL) : net_esc(show, v, strlen(v)));
			}
			bad |= str_addz(show, "\n");
		}
	return bad;
}

/* One database's part of an answer, from its MARK set at p or after it: its
   number, the queries' rows (Line) into l, the longer of their heads; the
   part's end.  sets: how many came whole, -1 when one failed there. */
static const char *part(const char *p, const char *end, Str *l, int *d, int *sets, const char **head, int *hn, int *bad)
{
	int in = 0;   /* 1 at its MARK, 2 and 3 in the queries' rows */
	l->n = 0, *hn = 0, *sets = 0, *head = "";
	for (const char *e; p < end && (e = memchr(p, '\n', (size_t)(end - p))); p = e + 1) {
		size_t n = (size_t)(e - p);
		if (n == sizeof MARK && !memcmp(p, NET_HEAD MARK, n)) {
			if (in) return p;
			in = 1;
		} else if (!in) continue;
		else if (memchr(p, NET_ERR[0], n)) *sets = -1;
		else if (*p == NET_HEAD[0]) {
			in++, *sets += *sets >= 0;
			if ((int)n - 1 > *hn) *head = p + 1, *hn = (int)n - 1;
		} else if (*p == NET_ROW[0] && in == 1) *d = atoi(p + 1);
		else if (*p == NET_ROW[0]) *bad |= str_add(l, (const char *)&(Line){ p + 1, n - 1, in == 3 }, sizeof(Line));
	}
	return end;
}

int same_judge(Same *m, const Str *o, Str *show, int *ran, int *some)
{
	Str l = { 0 };
	const char *end = o->s + o->n, *best = NULL, *head;
	int bad = 0, d = 0, sets, hn;
	size_t least = 0;
	*ran = *some = 0;
	for (const char *p = o->s, *e; p < end; p = e) {
		e = part(p, end, &l, &d, &sets, &head, &hn, &bad);
		if (sets != 2) continue;
		size_t n = l.n / sizeof(Line), size = n;
		++*ran, *some += n > 0;
		if (!odd((Line *)(void *)l.s, n, NULL, &bad)) continue;
		if (d >= 0) made(m, d);
		for (int t = 0; d >= 0 && t < m->nt; t++) size += (size_t)m->rows[t];
		if (!best || size < least) best = p, least = size;
	}
	if (best) {
		part(best, end, &l, &d, &sets, &head, &hn, &bad);
		bad |= (d >= 0 && tables(m, d, show)) || str_addf(show, NET_HEAD "only in\t%.*s\n", hn, head);
		odd((Line *)(void *)l.s, l.n / sizeof(Line), show, &bad);
	}
	str_free(&l);
	return bad ? -1 : best != NULL;
}
