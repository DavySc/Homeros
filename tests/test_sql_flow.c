/* Package 22's row counts (src/sql/flow.h) without a server: where the
   steps of a query are, the queries that count them, and the notes made of
   an answer.  That the counts are right is tests/test_sql_flow.py's, against
   the servers. */
#include <string.h>
#include "check.h"
#include "../src/sql/flow.h"
#include "core.h"
#include "../src/sql/net.h"

/* q with a | where each step's count shows, after a ^ for a SELECT's first
   and a # for groups; and the query that counts them in *o */
static const char *steps(const char *q, int kind, const char *why, Str *o)
{
	static char s[4096];
	size_t n = strlen(q), k = 0, i = 0;
	Text *t = text_new(q, n);
	Str v = {0};
	o->n = 0;
	long nf = flow(t, 0, n, kind, why, o, &v);
	CHECK(t && nf == (long)(v.n / sizeof(FlowStep)) && !str_add(o, "", 1));
	const FlowStep *f = (const FlowStep *)v.s;
	for (size_t p = 0; p <= n; p++) {
		for (; i < (size_t)nf && f[i].at == p; i++) k += (size_t)sprintf(s + k, "%s%s|", f[i].first ? "^" : "", f[i].group ? "#" : "");
		if (p < n) s[k++] = q[p];
	}
	CHECK(i == (size_t)nf);
	text_free(t), str_free(&v);
	return s[k] = 0, s;
}

static void at(const char *want, int kind, const char *why)
{
	static char q[4096];
	Str o = {0};
	size_t n = 0;
	for (const char *p = want; *p; p++) if (!strchr("^#|", *p)) q[n++] = *p;
	q[n] = 0;
	const char *got = steps(q, kind, why, &o);
	if (strcmp(got, want)) fprintf(stderr, "want %s\ngot  %s\n", want, got);
	CHECK(!strcmp(got, want));
	str_free(&o);
}

static void sql(const char *q, int kind, const char *why, const char *want)
{
	Str o = {0};
	steps(q, kind, why, &o);
	if (strcmp(o.s, want)) fprintf(stderr, "want %s\ngot  %s\n", want, o.s);
	CHECK(!strcmp(o.s, want));
	str_free(&o);
}

/* q's preview, or what it returns */
static void pre(const char *q, int kind, int r, const char *want)
{
	Str o = {0};
	Text *t = text_new(q, strlen(q));
	int k = preview(t, 0, strlen(q), kind, &o);
	CHECK(!str_add(&o, "", 1));
	if (k != r || (!r && strcmp(o.s, want))) fprintf(stderr, "%s\nwant %d %s\ngot %d %s\n", q, r, want, k, o.s);
	CHECK(k == r && (r || !strcmp(o.s, want)));
	text_free(t), str_free(&o);
}

/* q's steps with the counts c (-1: no answer): each note as line:face:text */
static void notes(const char *q, const char *why, const long long *c, size_t nc, const char *want)
{
	char a[1024] = NET_HEAD "n\tc\n", got[2048] = "";
	for (size_t i = 0; i < nc; i++) if (c[i] >= 0) sprintf(a + strlen(a), NET_ROW "%zu\t%lld\n", i, c[i]);
	Text *t = text_new(q, strlen(q));
	Str o = {0}, v = {0}, x = {0};
	CHECK(t && flow(t, 0, strlen(q), 0, why, &o, &v) == (long)nc && !flow_notes(t, &v, *why, a, strlen(a), &x));
	const FlowNote *f = (const FlowNote *)x.s;
	for (size_t i = 0; i < x.n / sizeof *f; i++)
		sprintf(got + strlen(got), "%zu%c%s\n", f[i].line, f[i].face == FACE_COMMENT ? ':' : f[i].face == FACE_DIAG_WARN ? '!' : f[i].face == FACE_DIAG_ERROR ? 'X' : '?', f[i].s);
	if (strcmp(got, want)) fprintf(stderr, "want\n%sgot\n%s", want, got);
	CHECK(!strcmp(got, want));
	text_free(t), str_free(&o), str_free(&v), str_free(&x);
}
#define NOTES(q, why, want, ...) notes(q, why, (const long long[]){ __VA_ARGS__ }, sizeof((const long long[]){ __VA_ARGS__ }) / sizeof(long long), want)

int main(void)
{
	/* each table, condition, GROUP BY and HAVING; not what is inside a
	   bracket, a string, a comment, a BETWEEN or a CASE */
	at("select a, (select max(b) from u where c = 1) from t^| join u on t.a = u.a and u.b > 1| where t.c between 1 and 2| and case when a = 1 and b = 2 then 1 end = 1| and 'x and' <> 'y'| group by a#| having count(*) > 1 and max(b) = 2#| order by a;", 0, "");
	/* one condition with an OR */
	at("select * from t^| where a = 1 and b = 2 or c = 3|", 0, "");
	/* the rows of a nested join are one table's; the comma, USING, NATURAL, hints and APPLY */
	at("select * from a^| left join b join c on b.i = c.i on a.i = b.i|, d| natural join e| join f using (i)| inner hash join g on 1 = 1| outer apply h(a.i) h| cross join i|", 'p', "");
	/* a FROM that is no clause, and one table's FOR SYSTEM_TIME; FOR XML ends the query */
	at("select 1 where a is distinct from b", 'p', "");
	at("select extract(year from d), a is not distinct from b x from t^| where b is distinct from c|", 'p', "");
	at("select * from t for system_time all^| where a = 1| for xml path", 0, "");
	/* a clause's word after a dot is a column's name */
	at("select t.from, t.x from t^| where t.group = 1|", 0, "");
	/* each side of a UNION, each WITH, more statements' end */
	at("with x (a) as (select b from t^|), y as materialized (select a from x^| where a > 1|) select * from y^| union all select 2 from z^|; select 3", 'p', "");
	char n[256], w[1200];   /* the longest name kept, bare and in brackets */
	memset(n, 'n', 255), n[255] = 0;
	snprintf(w, sizeof w, "with %s as (select [%s] from t) select 1 from %s^|", n, n, n);
	at(w, 0, "");
	Text *cut = text_new(w, (size_t)snprintf(w, sizeof w, "with \"%s%s", n, n));   /* a quote the range ends behind */
	Str cq = {0}, cv = {0};
	CHECK(cut && !flow(cut, 0, 6, 0, "", &cq, &cv));
	text_free(cut), str_free(&cq), str_free(&cv);
	at("select trim('.' from @s) x from t^| where a = 1|", 0, "");
	at("select trim(char(32) from @s) x from t^|", 0, "");
	/* a WITH that reads its own rows has no steps inside, its reader has; nor
	   has a query with a WITH of its own; PostgreSQL's reads a table unless
	   it says RECURSIVE; what is before a WITH, and a table's hints */
	at("with [r] as (select 1 n union all select n + 1 from R where n < 5) select n from r^| where n > 2|", 0, "");
	at("with recursive a as (select 1 from t), r as (select 1 n union all select n + 1 from r where n < 5) select n from r^| where n > 2|", 'p', "");
	at("with t as (select a from t^| where a = 1|) select a from t^|", 'p', "");
	at("with a as (with c as (select 1 x) select x from c) select x from a^|", 'p', "");
	at("insert into rvt (a) with c as (select a from u^|) select a from c^| where a = 1|", 'p', "");
	at("insert into t with (tablock) select a from u^|", 0, "");
	/* a statement after it with no ; between */
	at("select a from t^| where a = 1| select b from u^| order by b select c from w^|", 0, "");
	/* a table variable's rows are its batch's; a value's nodes() and IS
	   DISTINCT FROM are none */
	Str o = {0}, v = {0};
	static const char *const tv[] = { "select 1 from t join @v v on 1 = 1", "select 1 from t, @v", "select 1 from t where a in (select a from @v)", "with c as (select a from @v) select a from c", "select trim(a) from @v", "select trim from @v", "select trim((select a from @v)) from t", "select trim(char(32) from 'a') from @v" };
	for (size_t i = 0; i < sizeof tv / sizeof *tv; i++) {
		Text *t = text_new(tv[i], strlen(tv[i]));
		CHECK(t && flow(t, 0, strlen(tv[i]), 0, "", &o, &v) == -2);
		text_free(t);
	}
	str_free(&o), str_free(&v);
	at("select 1 from t^| cross apply @x.nodes('/a') n(x)| where a is distinct from @v|", 0, "");
	/* PostgreSQL's $$ strings; $1 starts none */
	at("select 1 from t^| where a in ($1, $2)| and b in ($1, $2)|", 'p', "");
	at("select 1 from t^| where a = $$ and 'b$$| and c = $q$ $$ and $q$|", 'p', "");
	/* Oracle: the hierarchy is FROM's right after it, and no step after a WHERE */
	at("select level from dual connect by level < 5^| where 1 = 1|", 'o', "");
	at("select level from t^| where a = 1| start with b = 1 connect by prior a = b", 'o', "");
	at("select a connect from t^| where start = 1|", 'p', "");
	/* :Why: from the join that has its table, by its name in the query */
	at("select * from a x join b on 1 = 1^| join c [o k] on 2 = 2| where 1 = 1| group by q#|", 0, "B.id = 3");
	at("select * from a x join b on 1 = 1 join c [o k] on 2 = 2^|", 0, "[o k].id = b.x and [o k].id = 1");
	at("select * from a", 0, "z.id = 1");
	at("select * from t^|", 0, "id = 1");   /* no table named: each SELECT's */

	/* the counts: the query's own text, a line's comment ended, the WITH before */
	sql("select a from t -- c\n where b = 1", 0, "", "\n(select 0 n, count(*) c from t\n) union all (select 1 n, count(*) c from t\n where ( b = 1\n)\n);\n");
	sql("with x as (select 1 a) select a from x", 0, "", "with x as (select 1 a)\n(select 0 n, count(*) c from x\n);\n");
	sql("select a from t group by a", 0, "t.i = 3", "\n(select 0 n, count(*) c from t\n where (t.i = 3\n)\n) union all (select 1 n, count(*) c from (select 1 x from t group by a\n having sum(case when t.i = 3\n then 1 else 0 end) > 0\n) q\n);\n");
	sql("select a from t group by 1 having max(a) = 2", 'p', "", "\nselect 0 n, count(*) c from t union all select 1 n, count(*) c from (select a from t group by 1\n) q union all select 2 n, count(*) c from (select a from t group by 1 \n having ( max(a) = 2\n)\n) q;\n");

	sql("insert into q with c as (select 1 a) select a from c", 0, "", "with c as (select 1 a)\n(select 0 n, count(*) c from c\n);\n");
	sql("select a from t option (maxrecursion 0);", 0, "", "\n(select 0 n, count(*) c from t\n) option (maxrecursion 0);\n");
	sql("with c as (select 1 a) select a from c select a from c", 0, "", "with c as (select 1 a)\n(select 0 n, count(*) c from c\n);\n\n(select 1 n, count(*) c from c\n);\n");
	sql("select a from t option (maxrecursion 5) select a from u", 0, "", "\n(select 0 n, count(*) c from t\n) option (maxrecursion 5);\n\n(select 1 n, count(*) c from u\n);\n");
	sql("select a from t option (recompile) revert", 0, "", "\n(select 0 n, count(*) c from t\n) option (recompile);\n");
	sql("select a from t option trim(1)", 0, "", "\n(select 0 n, count(*) c from t\n);\n");
	sql("select a from t delete u", 0, "", "\n(select 0 n, count(*) c from t delete u\n);\n");   /* which SQL Server refuses */
	sql("select a from t) delete u where (1 = 1", 0, "", "");
	sql("select a from t where a = 'x", 0, "", "");
	sql("with x revert select 1 as (select 1 a) select a from x", 0, "", "");
	sql("select a from t", 0, "1 = 1) delete t where (1 = 1", "");
	sql("select a from t", 0, "(1 = 1", "");
	sql("select a from t", 0, "a = 'x", "");
	/* SPC m p: the table by the name it has in FROM, or beside FROM; a column in every form it knows */
	pre("update dbo.orders set a = 1, [b c] += 2 -- x\n, o.d = default from orders o join (l join t on 1 = 1) on 2 = 2 where o.i = 3 option (recompile);", 0, 0,
		"(select count(*) over (partition by o.%%physloc%%) as matches, o.a, (1\n) as [new a], o.[b c], o.[b c] + (2\n) as [new b c], o.d, 'DEFAULT' as [new d], o.*\nfrom  orders o join (l join t on 1 = 1) on 2 = 2\nwhere o.i = 3\n)\noption (recompile)");
	pre("update t set a = u.a output inserted.a into #x from u where t.i = u.i", 0, 0, "(select count(*) over (partition by t.%%physloc%%) as matches, t.a, (u.a\n) as [new a], t.*\nfrom t,  u\nwhere t.i = u.i\n)");
	pre("delete top (3) o from (a join tempdb..#o as o on 1 = 1)", 0, 0, "(select top (3) count(*) over (partition by o.%%physloc%%) as matches, o.*\nfrom  (a join tempdb..#o as o on 1 = 1)\n)");
	pre("delete d from (select * from t where i = 1) d", 0, 0, "(select d.*\nfrom  (select * from t where i = 1) d\n)");
	pre("with c as (select 1 a) delete c with (tablockx) where [update] = 1 and c.set = 2", 0, 0, "with c as (select 1 a) (select c.*\nfrom c\nwhere [update] = 1 and c.set = 2\n)");
	pre("update dbo.t set a = 1 from s2.t x join dbo.t on x.b = dbo.t.b", 0, 0, "(select count(*) over (partition by dbo.t.%%physloc%%) as matches, dbo.t.a, (1\n) as [new a], dbo.t.*\nfrom  s2.t x join dbo.t on x.b = dbo.t.b\n)");
	pre("update t set a = 1 from [dbo].t o join t on 1 = 1", 0, 0, "(select count(*) over (partition by t.%%physloc%%) as matches, t.a, (1\n) as [new a], t.*\nfrom  [dbo].t o join t on 1 = 1\n)");
	pre("update t set \"a]b\" = 1 from t, u returning where returning.a = t.a", 0, 0, "(select count(*) over (partition by t.%%physloc%%) as matches, t.\"a]b\", (1\n) as \"new a]b\", t.*\nfrom  t, u returning\nwhere returning.a = t.a\n)");
	/* a statement no list has is inside the brackets, where SQL Server takes only a query */
	pre("update t set a = 1 where b = 2 writetext tx.c 0x00 'x'", 0, 0, "(select t.a, (1\n) as [new a], t.*\nfrom t\nwhere b = 2 writetext tx.c 0x00 'x'\n)");
	pre("delete t from t revert", 0, 0, "(select revert.*\nfrom  t revert\n)");
	pre("delete t from t returning join u using on using.a = returning.a", 0, 0, "(select count(*) over (partition by returning.%%physloc%%) as matches, returning.*\nfrom  t returning join u using on using.a = returning.a\n)");
	pre("update only s.t as o set \"B\" = case when a is distinct from 3 then u.b end from u where o.i = u.i returning *", 'p', 0,
		"select count(*) over (partition by o.tableoid, o.ctid) as matches, o.\"B\", (case when a is distinct from 3 then u.b end\n) as \"new B\", o.*\nfrom only s.t as o,  u\nwhere o.i = u.i");
	pre("delete from t using u where t.i = u.i", 'p', 0, "select count(*) over (partition by t.tableoid, t.ctid) as matches, t.*\nfrom t,  u\nwhere t.i = u.i");
	pre("delete t o where close = 1", 'o', 0, "select o.*\nfrom t o\nwhere close = 1");
	/* what it does not know, and a statement that would run with it */
	static const struct { int r; const char *q; } no[] = {
		{ -2, "update @t set a = 1" }, { -2, "delete t from t join @t v on 1 = 1" }, { -2, "update t set a = (select 1 from @t)" },
		{ -3, "select 1" }, { -3, "merge t using u on 1 = 1 when matched then delete;" }, { -3, "insert into t select 1" }, { -3, "" },
		{ -4, "update t set (a, b) = (1, 2)" }, { -4, "update t set @v = 1" }, { -4, "update t set a.write('x', 1, 2)" }, { -4, "delete t where current of c" }, { -4, "update t" }, { -4, "delete" },
		{ -4, "update t set a = 1 delete from t" }, { -4, "delete t; delete u" }, { -4, "delete t delete u" }, { -4, "delete t writetext x.c 0x00 'x'" }, { -4, "delete t from t o delete u" },
		{ -4, "update t set a = 1 output deleted.a select b from u" }, { -4, "delete t option (recompile) revert" }, { -4, "delete top ;select$" }, { -4, "delete top revert t" },
		{ -4, "delete t where 1 = 1) revert (" }, { -4, "update t set a = 1) revert (" }, { -4, "delete t from t) revert (" },
		{ -4, "delete \"x delete from u" }, { -4, "delete t where a = 'x" }, { -4, "delete t option revert)" }, { -4, "delete t with revert)" }, { -4, "delete t where a = (1" }, { -4, "delete t where a = $$ delete u where b = $$" },
		/* what a SELECT changes or sends */
		{ -4, "update t set a = next value for s" }, { -4, "update t set a = (select s.nextval)" }, { -4, "delete t from openquery(srv, 'delete u') q" }, { -4, "delete t from openrowset('p', 's', 'delete u') q" }, { -4, "delete t from opendatasource('p', 's').a.b.c q" },
		/* which table changes, their text does not say */
		{ -4, "update t set a = 1 from t x join t y on 1 = 1" }, { -4, "update dbo.t set a = 1 from s2.t x" }, { -4, "update t set a = 1 from longname.t x" } };
	for (size_t i = 0; i < sizeof no / sizeof *no; i++) pre(no[i].q, 0, no[i].r, "");
	pre("delete from t; delete from u", 'p', -4, "");
	/* the notes: numbers right-aligned in one column, two after the longest line */
	NOTES("select *\nfrom t\njoin long_name u on 1 = 1\nwhere a = 1\nand b = 2\ngroup by c\nhaving d = 1", "",
		"1:                      1,000 rows\n2!  12,345  12.3 for each\n3:                12,345\n4:                       5  drops 12,340\n5:                      1 group\n6:                     0 groups  drops 1\n", 1000, 12345, 12345, 5, 1, 0);
	/* two on a line, a wide character, a line too long for the column, no answer for one */
	NOTES("select * from t where a = 1 and b = 2\nand c = 3", "", "0:  9 rows\n0: \xc2\xb7 8  drops 1\n0: \xc2\xb7 8\n1:                               2  drops 6\n", 9, 8, 8, 2);
	NOTES("select *\nfrom \xe6\x97\xa5\njoin t on 1 = 1", "", "1:         2 rows\n2:  2\n", 2, 2);
	NOTES("select * from aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\nwhere a = 1", "", "0:  1 row\n1:  0  drops 1\n", 1, 0);
	NOTES("select *\nfrom t -- "
	      "\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6\xf6"   /* 4 cells each */
	      "\nwhere a = 1", "", "1:  1 row\n2:  1\n", 1, 1);
	NOTES("select *\nfrom t\nwhere a = 1\nand b = 1", "", "1:    5 rows\n3:  1 row\n", 5, -1, 1);
	/* :Why: where the row is lost, or that there was none; more rows made after it say so */
	NOTES("select *\nfrom t\njoin u on 1 = 1\nwhere a = 1\nand b = 1", "t.i = 1", "1:           1 row\n2!  2  2 for each\n3X      0  lost here\n4:         0\n", 1, 2, 0, 0);
	NOTES("select *\nfrom t\nwhere a = 1", "t.i = 1", "1X      0 rows  there is none\n2:  0\n", 0, 0);
	printf("test_sql_flow: steps, counting queries, previews, notes\n");
	return 0;
}
