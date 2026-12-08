/* SQL Server's showplan XML as a tree of operators, one a line (plan.h).
   Only the elements and attributes the tree needs are read: an element's
   name and its attributes, in order, with no DTD, CDATA or comments, which
   the server's showplan never holds. */
#include <stdlib.h>
#include <string.h>
#include "json.h"
#include "plan.h"

typedef struct { const char *p; size_t n; } Sv;

typedef struct {
	int parent, act;          /* act: actual rows came (SET STATISTICS XML) */
	unsigned depth;
	double est, sub, rows;    /* estimated rows of all executions, the subtree's cost, actual rows */
	Sv op, lop, tab, ix, warn;
} Node;

static int is(Sv s, const char *z) { return s.n == strlen(z) && !memcmp(s.p, z, s.n); }
static double num(Sv v) { return v.p ? strtod(v.p, NULL) : 0; }   /* a value ends at its quote */

/* attribute a's value in the tag t[0, n) (its name, then its attributes);
   no p when it has none.  A value holds no '"' (XML writes &quot;), so
   ' a="' is an attribute's start wherever it is */
static Sv attr(const char *t, size_t n, const char *a)
{
	size_t k = strlen(a);
	for (size_t i = 0; i + k + 2 < n; i++)
		if (t[i] == ' ' && !memcmp(t + i + 1, a, k) && t[i + k + 1] == '=' && t[i + k + 2] == '"') {
			const char *v = t + i + k + 3, *e = memchr(v, '"', (size_t)(t + n - v));
			if (e) return (Sv){ v, (size_t)(e - v) };
		}
	return (Sv){ NULL, 0 };
}

/* v with its entities undone (the five, and &#xA; the server writes for a
   line break); how 1: its first line, the breaks before it skipped; 2 and
   3: the same, as it is (Postgres's JSON, decoded already) */
static int text(Str *o, Sv v, int how)
{
	static const char *const ent[][2] = { { "&lt;", "<" }, { "&gt;", ">" }, { "&amp;", "&" }, { "&quot;", "\"" }, { "&apos;", "'" } };
	size_t at = o->n;
	for (size_t i = 0, k; i < v.n; i += k) {
		char c = v.p[i];
		k = 1;
		for (size_t j = 0; j < sizeof ent / sizeof *ent && k == 1 && how < 2; j++) {
			size_t m = strlen(ent[j][0]);
			if (m <= v.n - i && !memcmp(v.p + i, ent[j][0], m)) c = *ent[j][1], k = m;
		}
		if (how < 2 && k == 1 && c == '&' && v.n - i > 3 && v.p[i + 1] == '#' && (v.p[i + 2] == 'x' || v.p[i + 2] == 'X')) {
			static const char hx[] = "0123456789abcdef0123456789ABCDEF";
			const char *f;
			size_t j = i + 3;
			unsigned h = 0;
			while (j < v.n && h < 128 && (f = memchr(hx, v.p[j], 32))) h = 16 * h + (unsigned)((f - hx) % 16), j++;
			if (j < v.n && v.p[j] == ';' && h < 128) c = (char)h, k = j + 1 - i;
		}
		if (how % 2 && (c == '\n' || c == '\r' || ((c == ' ' || c == '\t') && o->n == at))) {
			if (o->n > at && c != ' ' && c != '\t') break;
			continue;
		}
		if (str_add(o, &c, 1)) return -1;
	}
	return 0;
}

static int rows(Str *o, double v)   /* a row count as Plan Explorer prints it: whole, or one decimal under 100 */
{
	return str_addf(o, v < 100 && v != (double)(long long)v ? "%8.1f" : "%8.0f", v);
}

/* one statement's lines: its query line, its first line, its operators */
typedef struct { Sv txt, type, warn; double cost, est; int act, raw; } Stmt;   /* raw: text() as it is */
static int stmt(Str *o, int q, double batch, const Stmt *st, const Node *nd, int nn, const Str *mi)
{
	double top = st->cost;   /* the costliest subtree: a Postgres child may cost more than its parent, a LIMIT stopping it early (PEV2's maxTotalCost) */
	for (int i = 0; i < nn; i++) if (nd[i].sub > top) top = nd[i].sub;
	int x = 2 * st->raw, act = st->act, r = (batch < 0 ? str_addf(o, "Query %d: Total cost %.2f\n", q, st->cost)   /* Postgres's: one statement a plan (pgAdmin's total) */
		: str_addf(o, "Query %d: Query cost (relative to the batch): %.0f%%\n", q, batch > 0 ? 100 * st->cost / batch : 100))
		|| text(o, st->txt, 1 + x) || str_addf(o, "\nCost  Est rows%s  Operator\n", act ? "  Act rows" : "")
		|| str_add(o, "  0%  ", 6) || rows(o, st->est) || (act && str_add(o, "          ", 10)) || str_add(o, "  ", 2)
		|| str_add(o, st->warn.p ? "! " : "", st->warn.p ? 2 : 0) || text(o, st->type, x)
		|| (st->warn.p && (str_add(o, "   ", 3) || text(o, st->warn, x))) || str_add(o, "\n", 1);
	for (int i = 0; i < nn && !r; i++) {
		const Node *d = &nd[i];
		double own = d->sub;   /* the subtree's cost less its children's (SSMS's operator cost) */
		for (int j = i + 1; j < nn; j++) if (nd[j].parent == i) own -= nd[j].sub;
		double hi = d->rows > d->est ? d->rows : d->est, lo = d->rows > d->est ? d->est : d->rows;
		int off = d->act && hi >= 10 * (lo > 1 ? lo : 1);
		r = str_addf(o, "%3.0f%%  ", own > 0 ? 100 * own / top : 0) || rows(o, d->est)
			|| (act && (str_add(o, "  ", 2) || (d->act ? rows(o, d->rows) : str_add(o, "        ", 8))))
			|| str_addf(o, "  %*s%s", (int)(2 * d->depth), "", d->warn.p || off ? "! " : "") || text(o, d->op, x)
			|| (d->lop.p && !(d->lop.n == d->op.n && (!d->op.n || !memcmp(d->lop.p, d->op.p, d->op.n))) && (str_add(o, " (", 2) || text(o, d->lop, x) || str_add(o, ")", 1)))
			|| (d->tab.p && (str_add(o, "  ", 2) || text(o, d->tab, x) || (d->ix.p && (str_add(o, ".", 1) || text(o, d->ix, x)))))
			|| (d->warn.p ? str_add(o, "   ", 3) || text(o, d->warn, x) : off && str_addf(o, "   estimate off by %.0fx", hi / (lo > 1 ? lo : 1)))
			|| str_add(o, "\n", 1);
	}
	return r || str_add(o, mi->s, mi->n) || str_add(o, "\n", 1);
}

static int list(Str *l, Sv v)   /* a column into a missing index's list */
{
	return (l->n && str_add(l, ",", 1)) || text(l, v, 0);   /* SSMS writes [a],[b] */
}

int plan_ms(const char *x, size_t n, Str *o)
{
	const char *e = x + n;
	double batch = 0;   /* SSMS's query cost is the statement's share of the batch's */
	for (const char *p = x; (p = memchr(p, '<', (size_t)(e - p))); p++)
		if ((size_t)(e - p) > 12 && !memcmp(p, "<StmtSimple ", 12)) {
			const char *z = memchr(p, '>', (size_t)(e - p));
			batch += num(attr(p + 1, z ? (size_t)(z - p - 1) : 0, "StatementSubTreeCost"));
		}
	Node *nd = NULL;
	Stmt st = { 0 };
	int nn = 0, cn = 0, cur = -1, q = 0, in = 0, warn = 0, mx = 0, use = 0, r = 0;   /* in: a statement open; warn: in a Warnings, 2 and up below its child; mx: in a MissingIndex; use: its ColumnGroup's */
	Sv sch = { 0 }, tab = { 0 }, imp = { 0 };
	Str l[3] = { { 0 } }, mi = { 0 };   /* a missing index's EQUALITY, INEQUALITY and INCLUDE columns; the statement's banners */
	for (const char *p = x, *z; !r && p < e && (p = memchr(p, '<', (size_t)(e - p))) && (z = memchr(p, '>', (size_t)(e - p))); p = z + 1) {
		const char *t = p + 1;
		int close = *t == '/', self = z[-1] == '/';
		t += close;
		size_t tn = (size_t)(z - t), k = 0;
		while (k < tn && t[k] != ' ' && t[k] != '/') k++;
		Sv name = { t, k };
		if (close) {
			if (is(name, "RelOp") && cur >= 0) cur = nd[cur].parent;
			else if (is(name, "Warnings")) warn = 0;
			else if (warn > 1) warn--;
			else if (is(name, "MissingIndex") && mx) {   /* SSMS's green banner, on one line to yank */
				mx = 0;
				r = str_addf(&mi, "Missing Index (Impact %.*s): CREATE NONCLUSTERED INDEX [<Name of Missing Index, sysname,>] ON ", (int)imp.n, imp.p)
					|| text(&mi, sch, 0) || str_add(&mi, ".", 1) || text(&mi, tab, 0) || str_add(&mi, " (", 2)
					|| str_add(&mi, l[0].s, l[0].n) || (l[0].n && l[1].n && str_add(&mi, ",", 1)) || str_add(&mi, l[1].s, l[1].n) || str_add(&mi, ")", 1)
					|| (l[2].n && (str_add(&mi, " INCLUDE (", 10) || str_add(&mi, l[2].s, l[2].n) || str_add(&mi, ")", 1))) || str_add(&mi, "\n", 1);
			} else if (is(name, "StmtSimple") && in) r = stmt(o, ++q, batch, &st, nd, nn, &mi), in = 0;
			continue;
		}
		if (warn) {   /* a warning's element, directly under Warnings: its name is the reason (not a ColumnReference under it) */
			if (warn == 1) { if (cur >= 0) nd[cur].warn = name; else st.warn = name; }
			warn += !self;
		} else if (is(name, "Warnings")) {
			Sv a = { t + k + 1, 0 };   /* <Warnings NoJoinPredicate="true"/>: the first attribute's name */
			while (k < tn && a.p + a.n < z && a.p[a.n] != '=') a.n++;
			if (k < tn && a.n) { if (cur >= 0) nd[cur].warn = a; else st.warn = a; }
			warn = !self;
		} else if (is(name, "StmtSimple")) {
			if (in) r = stmt(o, ++q, batch, &st, nd, nn, &mi);
			in = 1, nn = 0, cur = -1, mi.n = 0;
			st = (Stmt){ attr(t, tn, "StatementText"), attr(t, tn, "StatementType"), { 0 },
				num(attr(t, tn, "StatementSubTreeCost")), num(attr(t, tn, "StatementEstRows")), 0, 0 };
		} else if (is(name, "RelOp") && in) {
			if (nn == cn) {
				Node *m = realloc(nd, (size_t)(cn = cn ? 2 * cn : 16) * sizeof *m);
				if (!m) { r = -1; break; }
				nd = m;
			}
			nd[nn] = (Node){ .parent = cur, .depth = cur >= 0 ? nd[cur].depth + 1 : 1, .op = attr(t, tn, "PhysicalOp"), .lop = attr(t, tn, "LogicalOp"),
				.est = num(attr(t, tn, "EstimateRows")) * (1 + num(attr(t, tn, "EstimateRebinds")) + num(attr(t, tn, "EstimateRewinds"))),
				.sub = num(attr(t, tn, "EstimatedTotalSubtreeCost")) };
			cur = nn++;
		} else if (is(name, "RunTimeCountersPerThread") && cur >= 0)
			nd[cur].rows += num(attr(t, tn, "ActualRows")), nd[cur].act = st.act = 1;
		else if (is(name, "Object") && cur >= 0 && !nd[cur].tab.p)
			nd[cur].tab = attr(t, tn, "Table"), nd[cur].ix = attr(t, tn, "Index");
		else if (is(name, "MissingIndexGroup")) imp = attr(t, tn, "Impact");
		else if (is(name, "MissingIndex"))
			mx = !self, sch = attr(t, tn, "Schema"), tab = attr(t, tn, "Table"), l[0].n = l[1].n = l[2].n = 0;
		else if (is(name, "ColumnGroup") && mx) {
			Sv u = attr(t, tn, "Usage");
			use = is(u, "EQUALITY") ? 0 : is(u, "INEQUALITY") ? 1 : 2;
		} else if (is(name, "Column") && mx) r = list(&l[use], attr(t, tn, "Name"));
	}
	if (!r && in) r = stmt(o, ++q, batch, &st, nd, nn, &mi);
	free(nd), str_free(&l[0]), str_free(&l[1]), str_free(&l[2]), str_free(&mi);
	return r ? -1 : 0;
}

/* a number member of object i, 0 when it has none */
static double jnum(const char *j, const Jtok *t, int i, const char *key)
{
	int k = json_get(j, t, i, key);
	return k >= 0 && t[k].type == 'p' ? strtod(j + t[k].a, NULL) : 0;
}

/* a string member of object i decoded in place (decoding never grows it) */
static Sv jstr(char *j, const Jtok *t, int i, const char *key)
{
	int k = json_get(j, t, i, key);
	return k >= 0 && t[k].type == 's' ? (Sv){ j + t[k].a, json_str(j, t, k, j + t[k].a) } : (Sv){ NULL, 0 };
}

int plan_pg(char *j, size_t n, int q, const char *sql, size_t sn, Str *o)
{
	Jtok *t = NULL;
	int cap = 0, nt = json_parse(j, n, &t, &cap), nn = 0, cur = -1, r = 0;
	Node *nd = nt > 0 ? malloc((size_t)nt * sizeof *nd) : NULL;
	int *ti = nt > 0 ? malloc((size_t)nt * sizeof *ti) : NULL;   /* a node's object's token */
	double *lp = nt > 0 ? malloc((size_t)nt * sizeof *lp) : NULL;   /* its estimated executions in one process */
	if (nt > 0 && (!nd || !ti || !lp)) r = -1;
	/* the tokens in order: an object with a Node Type is an operator, its
	   parent the nearest open one (no recursion: the depth is the input's).
	   Costs are the server's: a nested loop's holds its inner side's
	   reruns (PEV2's calculateExclusives).  Rows are one execution's:
	   times its executions, SSMS's "for all executions": ANALYZE's loops;
	   estimated, a nested loop's inner side once a row of its outer side
	   (explain.dalibo's rule), but below a Materialize or Memoize as often
	   as the loop around it (the server reruns only what they hold).
	   Under a Gather a process's rows are the total over Postgres's
	   parallel divisor (costsize.c's get_parallel_divisor, the leader
	   taking part): times it, over the processes ANALYZE ran */
	for (int i = 0; !r && i < nt; i++) {
		while (cur >= 0 && i >= t[ti[cur]].end) cur = nd[cur].parent;
		if (t[i].type != 'o' || json_get(j, t, i, "Node Type") < 0) continue;
		int act = json_get(j, t, i, "Actual Rows") >= 0, rel = json_get(j, t, i, "Parent Relationship");
		double g = 1;
		for (int k = cur; k >= 0; k = nd[k].parent)
			if (nd[k].op.n >= 6 && !memcmp(nd[k].op.p, "Gather", 6)) {
				double w = jnum(j, t, ti[k], "Workers Planned"), l = 1 - 0.3 * w;
				g *= (w + (l > 0 ? l : 0)) / (act ? jnum(j, t, ti[k], "Workers Launched") + 1 : 1);
			}
		lp[nn] = cur < 0 ? 1 : (is(nd[cur].op, "Materialize") || is(nd[cur].op, "Memoize")) && nd[cur].parent >= 0 ? lp[nd[cur].parent] : lp[cur];
		if (cur >= 0 && is(nd[cur].op, "Nested Loop") && rel >= 0 && is((Sv){ j + t[rel].a, (size_t)(t[rel].z - t[rel].a) }, "Inner"))
			for (int k = nn - 1; k > cur; k--)   /* its outer side: the child before it (explain.c's ExplainNode lists InitPlans first) */
				if (nd[k].parent == cur) { lp[nn] = nd[k].est / g; break; }
		nd[nn] = (Node){ .parent = cur, .act = act, .depth = cur >= 0 ? nd[cur].depth + 1 : 1, .op = jstr(j, t, i, "Node Type"),
			.lop = jstr(j, t, i, json_get(j, t, i, "Join Type") >= 0 ? "Join Type" : "Operation"), .tab = jstr(j, t, i, "Relation Name"),
			.ix = jstr(j, t, i, "Index Name"), .sub = jnum(j, t, i, "Total Cost"),
			.est = jnum(j, t, i, "Plan Rows") * (act ? jnum(j, t, i, "Actual Loops") : lp[nn]) * g, .rows = jnum(j, t, i, "Actual Rows") * jnum(j, t, i, "Actual Loops") };
		ti[nn] = i, cur = nn++;
	}
	Sv txt = { sql, sn }, type = { sql, 0 };
	while (type.n < sn && sql[type.n] > ' ') type.n++;   /* the statement's first word: SSMS's statement type */
	Stmt st = { txt, type, { 0 }, nn ? nd[0].sub : 0, nn ? nd[0].est : 0, nn && nd[0].act, 1 };
	Str mi = { 0 };
	if (!r) r = nt < 1 ? str_add(o, "sql: not a plan\n", 16) : stmt(o, q, -1, &st, nd, nn, &mi);
	free(t), free(nd), free(ti), free(lp);
	return r ? -1 : 0;
}
