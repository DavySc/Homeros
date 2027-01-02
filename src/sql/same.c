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
	char f;              /* n number, s string, t date, h time, b bit, g GUID, o its usual values only, x only NULL */
	size_t len;          /* a string's most characters */
	double hi;           /* a number's most, and -hi its least (a tinyint's 0) */
	Str own, any;        /* its values (size_t, into Same.v): the constants compared with a column of its name; common ones, then every constant */
	size_t usual;        /* how many of any are the common ones */
} Col;
typedef struct { long long id; int t, to, nulls, n, col[KEY], ref[KEY]; } Key;   /* to: the table a foreign key is to, -1 a unique key; nulls: two NULLs are one value */
struct Same {
	int kind, nt, nc, nk;
	Text *q[2];
	Str decl, ans, h, id, c, k;   /* the answer, cut into the names below; FlowTable, its id, Col, Key */
	Str v, cell;                  /* the values' text, each NUL-ended, 0 NULL; a database's, ROWS a column */
	int *rows, cols[2];           /* cols: the columns of a query whose names a FROM does not take, else 0 */
	int ok[2];                    /* the query gave its rows on some database */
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

static int over(Same *m, int i, const char *made, int n, Str *q) { return flow_over(m->q[i], 0, text_len(m->q[i]), m->kind, made, H(m), (size_t)n, m->cols[i], q); }

static int quoted(Str *q, const char *open, const char *s, char close)
{
	int bad = str_addz(q, open);
	for (; *s && !bad; s++) bad = str_add(q, s, 1) || (*s == close && str_add(q, s, 1));
	return bad || str_add(q, &close, 1);
}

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
	for (int i = 0; i < 2 && !r && !m->kind; i++) {   /* TOP with ORDER BY goes in a FROM, which wants each column named once */
		size_t n = text_len(m->q[i]);
		char *b = malloc(n + 1);
		w.n = 0;
		r = !b || (text_read(m->q[i], 0, b, n), b[n] = 0, str_add(&w, m->decl.s, m->decl.n) || str_addz(&w, b)) || str_addz(q, ";\nSELECT 5, 0, ")
			|| str_addf(q, "%d, '', CASE WHEN COUNT(DISTINCT name) < COUNT(*) THEN COUNT(*) ELSE 0 END, 0 FROM sys.dm_exec_describe_first_result_set(", i) || quoted(q, "N'", w.s, '\'')
			|| str_addz(q, ", NULL, 0) WHERE is_hidden = 0 AND error_number IS NULL") ? -1 : 0;
		free(b);
	}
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
	char b[80];
	int n = snprintf(b, sizeof b, "%.*f", c->dec < 38 ? c->dec : 38, v), neg = *b == '-' && strtod(b, NULL) == 0;   /* -0 is 0 */
	return v <= c->hi && v >= (c->hi == 255 ? 0 : -c->hi) && value(m, l, b + neg, (size_t)(n - neg));
}

/* s as a time of day, equal ones as equal text, into b; 0 when it is none */
static int clock_of(const char *s, char b[16])
{
	int h, o, d = 0, k = 0;
	if (sscanf(s, "%2d:%2d%n:%2d%n", &h, &o, &k, &d, &k) < 2 || h < 0 || h > 23 || o < 0 || o > 59 || d < 0 || d > 59) return 0;
	size_t n = s[k] == '.' ? 1 + strspn(s + k + 1, "0123456789") : 0;
	if (s[k + (int)n]) return 0;
	return snprintf(b, 16, "%02d:%02d:%02d%.*s", h, o, d, n == strspn(s + k, ".0") ? 0 : 4, s + k);   /* datetime takes three digits */
}

/* a constant of the queries (str: a string) and its neighbours, as far as
   column c can hold them, into l: equal ones as equal text, for the keys */
static int constant(Same *m, const Col *c, Str *l, const char *s, int str)
{
	size_t n = strlen(s), i = 0, k = 0;
	char *z, b[32], t[16] = "";
	int y, o, d, e;
	double v = strtod(s, &z);
	if (c->f == 'n') return n && !*z && (number(m, c, l, v - 1) || number(m, c, l, v) || number(m, c, l, v + 1));
	if (c->f == 's') {
		char x[260];
		int j = snprintf(x, sizeof x, "%sx", s);
		for (; s[i]; i++) if ((s[i] & 0xC0) != 0x80 && k++ == c->len) break;
		return n < sizeof x - 1 && (value(m, l, s, i) || (str && k < c->len && value(m, l, x, (size_t)j)));
	}
	if (c->f == 'h') return (d = clock_of(s, t)) && value(m, l, t, (size_t)d);
	if (c->f == 'g') return n == 36 && strspn(s, "0123456789abcdefABCDEF-") == n && value(m, l, s, n);
	if (c->f != 't') return 0;
	if (!str) return v > 1900 && v < 2079 && value(m, l, b, (size_t)snprintf(b, sizeof b, "%04d0615", (int)v));   /* year(d) = 2026 */
	if (sscanf(s, "%4d-%2d-%2d%n", &y, &o, &d, &e) < 3 && sscanf(s, "%4d%2d%2d%n", &y, &o, &d, &e) < 3) return 0;
	if (y < (c->hi < 9999 ? 1900 : 1753) || y > c->hi || o < 1 || o > 12 || (s[e] && ((s[e] != ' ' && s[e] != 'T') || !clock_of(s + e + 1, t)))) return 0;
	int last = o == 2 ? 28 + (y % 4 == 0 && (y % 100 || y % 400 == 0)) : 30 + (o + o / 8) % 2;
	if (!strcmp(c->type, "date") || !strcmp(t, "00:00:00")) *t = 0;
	for (int j = -1; j < 2; j++)
		if (d + j > 0 && d + j <= last && value(m, l, b, (size_t)snprintf(b, sizeof b, "%04d%02d%02d%s%s", y, o, d + j, *t && !j ? " " : "", j ? "" : t))) return 1;
	return 0;
}

/* what column c's type (names_keys) can hold, and values any query may meet;
   labels: an enum's */
static int typed(Same *m, Col *c, const char *labels)
{
#define TEXT "a|b|c|1|2"
#define DATE "20260101|20260102|20260201"
#define GUID "00000000-0000-0000-0000-000000000001|00000000-0000-0000-0000-000000000002|00000000-0000-0000-0000-000000000003"
#define JSON "{}|[1]"
#define HOST "10.0.0.1|10.0.0.2"
#define SHAPE "POINT(1 1)|POINT(2 2)"
	static const struct { const char *w; char f; double hi; const char *usual; } T[] = {
		{ "tinyint", 'n', 255, "" }, { "smallint", 'n', 32767, "" }, { "int", 'n', 2147483647, "" }, { "integer", 'n', 2147483647, "" }, { "oid", 'n', 2147483647, "" }, { "bigint", 'n', 1e15, "" },
		{ "decimal", 'n', 1e9, "" }, { "numeric", 'n', 1e9, "" }, { "money", 'n', 1e9, "" }, { "smallmoney", 'n', 2e5, "" }, { "float", 'n', 1e9, "" }, { "real", 'n', 1e6, "" }, { "double", 'n', 1e9, "" },
		{ "boolean", 'b', 0, "0|1" }, { "bit", 'b', 0, "0|1" }, { "char", 's', 0, TEXT }, { "character", 's', 0, TEXT }, { "varchar", 's', 0, TEXT }, { "nchar", 's', 0, TEXT }, { "nvarchar", 's', 0, TEXT }, { "text", 's', 0, TEXT }, { "ntext", 's', 0, TEXT }, { "sysname", 's', 0, TEXT }, { "citext", 's', 0, TEXT }, { "name", 's', 0, TEXT },
		{ "datetime", 't', 9999, DATE }, { "datetime2", 't', 9999, DATE }, { "datetimeoffset", 't', 9999, DATE }, { "date", 't', 9999, DATE }, { "smalldatetime", 't', 2078, DATE }, { "timestamp", 't', 9999, DATE }, { "time", 'h', 0, "08:00:00|12:00:00" }, { "uniqueidentifier", 'g', 0, GUID }, { "uuid", 'g', 0, GUID },
		{ "json", 'o', 0, JSON }, { "jsonb", 'o', 0, JSON }, { "xml", 'o', 0, "<a/>|<b/>" }, { "bytea", 'o', 0, TEXT }, { "binary", 'o', 0, TEXT }, { "varbinary", 'o', 0, TEXT }, { "sql_variant", 'o', 0, TEXT }, { "interval", 'o', 0, "01:00|02:00" }, { "inet", 'o', 0, HOST }, { "cidr", 'o', 0, HOST },
		{ "hierarchyid", 'o', 0, "/1/|/2/" }, { "geometry", 'o', 0, SHAPE }, { "geography", 'o', 0, SHAPE } };
	char *nn = strstr(c->type, " not null"), *b = strchr(c->type, '(');
	const char *w = "";
	if (nn) *nn = 0;
	size_t n = strcspn(c->type, " (");
	c->null = !nn, c->f = 'x', c->len = (size_t)-1;
	for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (n == strlen(T[i].w) && !strncasecmp(c->type, T[i].w, n)) { c->f = T[i].f, c->hi = T[i].hi, w = T[i].usual; break; }
	if (strchr(c->type, '[')) c->f = 'o', w = "{}";   /* an array */
	if (*labels) c->f = 'o', w = labels;
	int p = 0, s = 0, k = b ? sscanf(b, "(%d,%d", &p, &s) : 0;
	if (c->f == 's' && k) c->len = (size_t)p;
	if (c->f == 'n' && c->hi != 255 && c->hi != 32767 && c->hi != 2147483647 && c->hi != 1e15) c->dec = b ? (s < 0 ? 0 : s) : 2;   /* its fraction */
	if (c->f == 'n' && b) {
		for (c->hi = 1, p -= c->dec; p > 0 && c->hi < 1e9; p--) c->hi *= 10;
		c->hi = p < 0 ? 0 : c->hi - (c->dec ? .5 : 1);   /* numeric(3, 5): PostgreSQL's, under 0.01 */
	}
	int bad = 0;
	for (int i = 0; c->f == 'n' && i <= ROWS; i++) bad |= number(m, c, &c->any, i);
	if (c->f == 'n' && c->dec) bad |= number(m, c, &c->any, .5);
	for (; *w; w += strcspn(w, "|"), w += *w == '|') bad |= value(m, &c->any, w, strcspn(w, "|"));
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
		if (k == 5) { m->cols[id != 0] = atoi(f[4]); continue; }
		if (k == 1) {
			bad = str_add(&m->h, (const char *)&(FlowTable){ f[3], f[4], atoi(f[5]), 0 }, sizeof(FlowTable)) || str_add(&m->id, (const char *)&id, sizeof id), m->nt += !bad;
		} else if (t < 0) continue;
		else if (k == 2) {
			Col c = { .id = id, .t = t, .name = f[3], .type = f[4] };
			bad = typed(m, &c, m->kind ? f[5] : "") || str_add(&m->c, (const char *)&c, sizeof c), m->nc += !bad;
		} else {
			int to = k == 4 ? table(m, atoll(f[4])) : -1, c = column(m, t, atoll(f[3])), r = k == 4 ? column(m, to, atoll(f[5])) : -1;
			if (c < 0 || (k == 4 && r < 0)) continue;
			Key *l = m->nk ? &K(m)[m->nk - 1] : NULL;
			if (!l || l->id != id || l->t != t || l->to != to) {   /* an index and a foreign key may have one number */
				bad = str_add(&m->k, (const char *)&(Key){ .id = id, .t = t, .to = to, .nulls = k == 3 && *f[5] == '1' }, sizeof(Key)), m->nk += !bad;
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
		if (!a && !k->nulls) return -1;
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
				int p = rnd(m, (size_t)m->rows[k->to]), hole = 0;
				for (int x = 0; x < k->n; x++) hole |= !V(m, k->ref[x], p) && !C(m)[k->col[x]].null;
				if (!hole && !match(m, k, i, p)) for (int x = 0; x < k->n; x++) V(m, k->col[x], i) = V(m, k->ref[x], p);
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
						bad |= str_addz(q, sep) || (v ? quoted(q, m->kind ? "'" : "N'", m->v.s + v, '\'') : str_addz(q, "null")), sep = ", ";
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

#define MARK "homeros_db"   /* the set before each query: twice the database's number, one more for now's */

int same_db(Same *m, int d, Str *q)
{
	Str w = { 0 };
	if (d >= 0) made(m, d);
	int bad = (d >= 0 && with(m, &w)) || (m->kind && str_addz(q, "set transaction read only;\n"));
	for (int k = 0; k < 2 && !bad; k++) {   /* an error can end the batch, so each goes first on every other one */
		int i = k ^ (d > 0 && d % 2);
		bad = str_addf(q, "select %d " MARK ";\n", 2 * d + i) || over(m, i, w.n ? w.s : "", d < 0 ? 0 : m->nt, q) || str_addz(q, ";\n");
	}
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

typedef struct { int d, ok[2], hn; const char *head; Str l; } Part;   /* ok: 1 the query gave its rows, -1 an error, 0 it did not run; head: the longer of the two, else the first query's; l: Line */

/* One database's part of an answer, from its first MARK at p or after it,
   an error as its query's one row; the part's end */
static const char *part(const char *p, const char *end, Part *a, int *bad)
{
	const char *at = NULL, *err = NULL;   /* a MARK whose number is next; an error's line */
	int now = -1;
	a->l.n = 0, a->hn = a->ok[0] = a->ok[1] = 0, a->head = "";
	for (const char *e; p < end && (e = memchr(p, '\n', (size_t)(end - p))); p = e + 1) {
		size_t n = (size_t)(e - p);
		const char *z = memchr(p, NET_ERR[0], n);
		if (n == sizeof MARK && !memcmp(p, NET_HEAD MARK, n)) at = p;
		else if (at && *p == NET_ROW[0]) {
			int k = atoi(p + 1), d = (k - (k & 1)) / 2;
			if (now >= 0 && d != a->d) return at;
			a->d = d, now = k & 1, at = NULL;
		} else if (now < 0) continue;
		else if (z || err) {
			if (!err) err = z + 1, z = memchr(err, NET_ERR[0], (size_t)(e - err));
			else err = p;   /* its last line is what it says */
			if (!z) continue;
			Line *r = (Line *)(void *)a->l.s;
			size_t k = 0;
			for (size_t i = 0; i < a->l.n / sizeof *r; i++) if (r[i].new != now) r[k++] = r[i];
			if (a->ok[now] >= 0) a->l.n = k * sizeof *r, *bad |= str_add(&a->l, (const char *)&(Line){ err, (size_t)(z - err), now }, sizeof *r);
			a->ok[now] = -1, err = NULL;
		} else if (a->ok[now] < 0) continue;
		else if (*p == NET_HEAD[0]) {
			a->ok[now] = 1;
			if ((int)n - now > a->hn) a->head = p + 1, a->hn = (int)n - 1;
		} else if (*p == NET_ROW[0]) *bad |= str_add(&a->l, (const char *)&(Line){ p + 1, n - 1, now }, sizeof(Line));
	}
	return end;
}

int same_judge(Same *m, const Str *o, Str *show, int *ran, int *some)
{
	enum { ERR = 1 << 24 };   /* rows that differ are shown before an error of one query alone */
	Part a = { 0 };
	const char *end = o->s + o->n, *best = NULL;
	int bad = 0;
	size_t least = 0;
	*ran = *some = 0;
	for (const char *p = o->s, *e; p < end; p = e) {
		e = part(p, end, &a, &bad);
		for (int i = 0; i < 2; i++) m->ok[i] |= a.ok[i] > 0;
		if (!a.ok[0] || !a.ok[1] || a.ok[0] + a.ok[1] < 0) continue;
		size_t n = a.l.n / sizeof(Line), size = n + (a.ok[0] == a.ok[1] ? 0 : ERR);
		if (size < ERR) ++*ran, *some += n > 0;
		if (!odd((Line *)(void *)a.l.s, n, NULL, &bad)) continue;
		if (a.d >= 0) made(m, a.d);
		for (int t = 0; a.d >= 0 && t < m->nt; t++) size += (size_t)m->rows[t];
		if (!best || size < least) best = p, least = size;
	}
	if (least >= ERR && !(m->ok[0] && m->ok[1])) best = NULL;   /* it never ran: a mistake in its text */
	if (best) {
		part(best, end, &a, &bad);
		bad |= (a.d >= 0 && tables(m, a.d, show)) || str_addf(show, NET_HEAD "only in\t%.*s\n", a.hn, a.head);
		odd((Line *)(void *)a.l.s, a.l.n / sizeof(Line), show, &bad);
	}
	str_free(&a.l);
	return bad ? -1 : best != NULL;
}
