/* Package 22's "is it still the same query?" (src/sql/same.h, flow_over)
   without a server: the text a query becomes, the databases made up for it,
   and what an answer shows.  That both servers take them, and what they find,
   is tests/test_sql_same.py's. */
#include <string.h>
#include "check.h"
#include "../src/sql/flow.h"
#include "../src/sql/net.h"
#include "../src/sql/same.h"

static int cols;   /* flow_over's */

/* q with made before it; used: 1 it reads dbo.t, 2 s2.u; or what it returns */
static void over(const char *q, int kind, const char *made, int r, int used, const char *want)
{
	FlowTable h[] = { { "dbo", "t", 1, 0 }, { "s2", "u", 0, 0 } };
	Str o = { 0 };
	Text *t = text_new(q, strlen(q));
	int k = flow_over(t, 0, strlen(q), kind, made, h, 2, cols, &o);
	CHECK(!str_add(&o, "", 1));
	if (k != r || (!r && (strcmp(o.s, want) || h[0].used + 2 * h[1].used != used))) fprintf(stderr, "%s\nwant %d %d %s\ngot  %d %d%d %s\n", q, r, used, want, k, h[1].used, h[0].used, o.s);
	CHECK(k == r && (r || (!strcmp(o.s, want) && h[0].used + 2 * h[1].used == used)));
	str_free(&o), text_free(t);
}

/* the answer to names_keys: customers, orders (a foreign key that may be
   NULL, a unique key of two), and a view no query reads */
static const char KEYS[] = NET_HEAD "k\tt\tn\ta\tb\tc\n"
	NET_ROW "1\t10\t0\tdbo\tc\t1\n" NET_ROW "1\t20\t0\tdbo\to\t1\n" NET_ROW "1\t30\t0\tdbo\tx\t1\n"
	NET_ROW "2\t10\t1\tid\tint not null\t0\n" NET_ROW "2\t10\t2\tnm\tvarchar(3)\t0\n"
	NET_ROW "2\t20\t1\tcid\tint\t0\n" NET_ROW "2\t20\t2\tnr\ttinyint not null\t0\n" NET_ROW "2\t20\t4\td\tdatetime2(0) not null\t0\n" NET_ROW "2\t20\t5\tp\tdecimal(3, 1) not null\t0\n" NET_ROW "2\t20\t6\tdoc\timage\t0\n"
	NET_ROW "3\t10\t1\t1\t\t1\n" NET_ROW "3\t20\t1\t1\t\t1\n" NET_ROW "3\t20\t1\t2\t\t1\n" NET_ROW "4\t20\t1\t1\t10\t1\n(12 rows affected)\n";

static Same *two(int kind, const char *a, const char *b, const char *keys, int tables)
{
	Same *m = same_new(kind, text_new(a, strlen(a)), text_new(b, strlen(b)), "DECLARE @a int = 77; ");
	Str q = { 0 }, o = { 0 };
	CHECK(m && !same_ask(m, &q) && !str_addz(&o, keys));
	CHECK(strstr(q.s, kind ? "relname IN ('select', " : "name IN (N'select', ") && !strstr(q.s, "%s"));
	int n = same_tables(m, &o);
	if (n != tables) fprintf(stderr, "%s: %d tables\n", a, n);
	CHECK(n == tables);
	str_free(&q), str_free(&o);
	return m;
}

/* the i-th value of the row at p, N'..' or null, into b; NULL past the row's last */
static const char *val(const char *p, int i, char b[64])
{
	for (; i--; p++) if (!(p += strcspn(p, ",)"), *p == ',')) return NULL;
	size_t n = strcspn(p += strspn(p, " ("), ",)");
	return n < 64 ? memcpy(b, p, n), b[n] = 0, b : NULL;
}

int main(void)
{
	/* the tables' names, in every way they are written; a column's name is not one */
	over("select a from dbo.t where dbo.t.a = 1", 0, "", 0, 1, "(select a from t where t.a = 1\n)");
	over("select a from [DBO].[T] x join s2.u on x.t = u.t", 0, "", 0, 3, "(select a from [T] x join u on x.t = u.t\n)");
	over("select a from db.dbo.t, dbo.f(1)", 0, "", 0, 0, "(select a from db.dbo.t, dbo.f(1)\n)");
	over("select a from u", 0, "t(a) as (select 1)", 0, 0, "with t(a) as (select 1)(select a from u\n)");
	over("select a from t -- it", 'p', "t as (select 1)", 0, 1, "with t as (select 1)(select a from t -- it\n)");
	/* a WITH of its own goes behind */
	over("with a (i) as (select 1 from dbo.t), b as (select 2) select * from a union all select * from b;", 0, "m", 0, 1, "with m,  a (i) as (select 1 from t), b as (select 2) (select * from a union all select * from b\n)");
	over("with recursive a as materialized (select 1 from t) (select * from a)", 'p', "m", 0, 1, "with recursive m,  a as materialized (select 1 from t) ((select * from a)\n)");
	over("with t as (select 1) select * from t", 0, "", -4, 0, "");
	over("with a as (select 1), [t] as (select 1) select * from a", 0, "", -4, 0, "");
	/* SQL Server's ORDER BY goes, or a FROM holds it; OPTION behind the brackets */
	over("select a from t order by a option (recompile);", 0, "", 0, 1, "(select a from t \n) option (recompile)");
	over("select top 2 a from t order by a", 0, "", 0, 1, "select * from (select top 2 a from t order by a\n) q");
	over("select a from t order by a offset 1 rows option (maxdop 1)", 0, "", 0, 1, "select * from (select a from t order by a offset 1 rows \n) q option (maxdop 1)");
	cols = 2;
	over("select top 2 a, 1 from t order by a", 0, "", 0, 1, "select * from (select top 2 a, 1 from t order by a\n) q(c1, c2)");
	over("select a, 1 from t", 0, "", 0, 1, "(select a, 1 from t\n)");
	cols = 0;
	over("select top 2 a from t", 0, "", 0, 1, "(select top 2 a from t\n)");
	over("select a from t order by a limit 2", 'p', "", 0, 1, "(select a from t order by a limit 2\n)");
	over("select a, rank() over (order by a) from t for system_time as of '2026'", 0, "", 0, 1, "(select a, rank() over (order by a) from t for system_time as of '2026'\n)");
	/* what is no query alone */
	static const struct { int r; const char *q; } no[] = { { -3, "" }, { -3, "update t set a = 1" }, { -3, "select 1; select 2" }, { -3, "select a into b from t" }, { -3, "select a from t for xml auto" }, { -3, "select next value for s" }, { -3, "select isnull(next value for s, 0) from t" },
		{ -3, "with a as (select 1) update t set x = 1 select 2" }, { -3, "with a as x (select 1) select 2" }, { -3, "with a update (select 1) select 2" }, { -3, "with a as (select 1)" }, { -3, "with a as (select 1" }, { -3, "select a from t option (recompile) revert" }, { -3, "select a from t option revert (x)" }, { -3, "select a from t option revert )" },
		{ -3, "select a from t option (recompile); revert" }, { -3, "select 'x" }, { -3, "select (1" }, { -2, "select a from @t" } };
	for (size_t i = 0; i < sizeof no / sizeof *no; i++) over(no[i].q, 0, "", no[i].r, 0, "");

	/* the made-up databases: typed, NULL only where it may be, no key twice, a foreign key's row there */
	Same *m = two(0, "select id from c where nm = 'ab''cd'", "select cid from dbo.o where p > 7.5 and d < '2026-03-17' and nr = 255", KEYS, 2);
	Str q = { 0 }, again = { 0 };
	int rows = 0, nulls = 0, big = 0, most = 0, less = 0, later = 0, cut = 0, half = 0, seen = 0, none = 0;
	for (int d = 0; d < SAME_DBS; d++) {
		q.n = again.n = 0;
		CHECK(!same_db(m, d, &q) && !same_db(m, d, &again) && !strcmp(q.s, again.s));
		char head[40];
		snprintf(head, sizeof head, "select %d homeros_db;\nwith [c]", 2 * d + d % 2);   /* now first on every other one */
		CHECK(!strncmp(q.s, head, strlen(head)));
		CHECK(strstr(q.s, ", [o]([cid], [nr], [d], [p], [doc]) as (select cast(c2 as int), cast(c3 as tinyint), cast(c4 as datetime2(0)), cast(c5 as decimal(3, 1)), cast(null as image) from (values ("));
		CHECK(!strstr(q.s, "[x]") && strstr(q.s, "(select cid from o where"));
		const char *c = strstr(q.s, "(values ") + 7, *o = strstr(c, "(values ") + 7, *cz = strstr(c, ") v("), *oz = strstr(o, ") v(");
		int nc = strncmp(cz + 11, " where 1 = 0", 12) != 0, no2 = !strstr(oz, " where 1 = 0)(select") || strstr(oz, " where 1 = 0)(select") > oz + 40;
		char id[13][64], key[13][140], b[64], b2[64];
		int n = 0, k = 0;
		for (const char *p = c; nc && p && p < cz; p = strstr(p + 1, ", (") ? strstr(p + 1, ", (") + 2 : NULL, n++) {
			CHECK(n < 13 && val(p, 0, id[n]) && !strncmp(id[n], "N'", 2) && val(p, 1, b));
			for (int i = 0; i < n; i++) CHECK(strcmp(id[i], id[n]));
			nulls += !strncmp(b, "null", 4);
			cut += !strcmp(b, "N'ab'''");
			CHECK(!strstr(b, "cd"));
		}
		for (const char *p = o; no2 && p && p < oz; p = strstr(p + 1, ", (") ? strstr(p + 1, ", (") + 2 : NULL, k++) {
			int in = 0;
			CHECK(k < 13 && val(p, 0, b) && val(p, 1, b2) && !strncmp(b2, "N'", 2));
			snprintf(key[k], sizeof key[k], "%s %s", b, b2);
			for (int i = 0; i < k; i++) CHECK(strcmp(key[i], key[k]));   /* SQL Server's NULLs too */
			for (int i = 0; i < n; i++) in |= !strcmp(id[i], b);
			CHECK(*b != 'N' ? 1 : in);
			none += *b != 'N';
			most += !strcmp(b2, "N'255'"), less += !strcmp(b2, "N'254'");
			CHECK(strcmp(b2, "N'256'") && strcmp(b2, "N'-1'"));
			CHECK(val(p, 2, b) && !strncmp(b, "N'2026", 6) && val(p, 3, b2));
			later += !strcmp(b, "N'20260318'"), half += !strcmp(b2, "N'8.5'"), seen += !strcmp(b, "N'20260317'");
			CHECK(val(p, 3, b2) && !strncmp(b2, "N'", 2) && strchr(b2, '.'));
		}
		rows += n + k, big += n > 4 || k > 4;
	}
	if (!(rows > 600 && nulls > 50 && none > 20 && big > 5 && most && less && later && cut && half && seen)) fprintf(stderr, "%d rows %d %d %d %d %d %d %d %d %d\n", rows, nulls, none, big, most, less, later, cut, half, seen);
	CHECK(rows > 600 && nulls > 50 && none > 20 && big > 5 && most && less && later && cut && half && seen);
	q.n = 0;
	CHECK(!same_db(m, -1, &q) && !strcmp(q.s, "select -2 homeros_db;\n(select id from c where nm = 'ab''cd'\n);\nselect -1 homeros_db;\n(select cid from dbo.o where p > 7.5 and d < '2026-03-17' and nr = 255\n);\n"));

	/* an answer: rows in any order are the same; how often one comes counts; an error of both is no answer, of one a row */
#define DB(n) NET_HEAD "homeros_db\n" NET_ROW n "\n" NET_END
#define SET(h, r) NET_HEAD h "\n" r NET_END
	static const struct { const char *o; int r, ran, some; const char *show; } an[] = {
		{ DB("-2") SET("a", NET_ROW "1\n") DB("-1") NET_ERR "x" NET_ERR "\n", 0, 0, 0, NULL },   /* never ran: its text is wrong */
		{ DB("6") SET("a", NET_ROW "1\n" NET_ROW "2\n") DB("7") SET("b", NET_ROW "2\n" NET_ROW "1\n") DB("9") SET("b", "") DB("8") SET("a", ""), 0, 2, 1, NULL },
		{ DB("-2") SET("a\tx", NET_ROW "1\t1\n" NET_ROW "1\t1\n") DB("-1") SET("a", NET_ROW "1\t1\n"), 1, 1, 1, NET_HEAD "only in\ta\tx\n" NET_ROW "before\t1\t1\n" },
		{ DB("-2") SET("a", NET_ROW "1\n") DB("-1") SET("b", NET_ROW NET_NULL "\n"), 1, 1, 1, NET_HEAD "only in\ta\n" NET_ROW "before\t1\n" NET_ROW "now\t" NET_NULL "\n" },
		{ DB("-2") NET_HEAD "a\n" NET_ROW "1\n" NET_ERR "Msg 245\nno number" NET_ERR "\n" DB("-1") NET_ERR "x" NET_ERR "\n", 0, 0, 0, NULL },
		{ DB("-2") NET_ERR "x" NET_ERR "\n", 0, 0, 0, NULL },   /* now not reached */
		{ DB("-2") SET("a", NET_ROW "4\n") DB("-1") NET_HEAD "b\n" NET_ROW "5\n" NET_ERR "Msg 8134\nby zero" NET_ERR "\n" NET_ERR "more" NET_ERR "\n" NET_ROW "6\n", 1, 0, 0, NET_HEAD "only in\ta\n" NET_ROW "before\t4\n" NET_ROW "now\tby zero\n" },
		{ DB("-8") NET_ERR "x" NET_ERR "\n" DB("-7") SET("b", "") DB("-2") SET("a", NET_ROW "1\n" NET_ROW "2\n") DB("-1") SET("b", "") DB("-4") SET("a", NET_ROW "3\n") DB("-3") SET("b", "") DB("-6") SET("a", NET_ROW "4\n") DB("-5") SET("b", ""), 1, 3, 3, NET_HEAD "only in\ta\n" NET_ROW "before\t3\n" } };
	for (size_t i = 0; i < sizeof an / sizeof *an; i++) {
		Str o = { 0 }, s = { 0 };
		int ran, some;
		CHECK(!str_addz(&o, an[i].o));
		int r = same_judge(m, &o, &s, &ran, &some);
		if (r != an[i].r || ran != an[i].ran || some != an[i].some || strcmp(s.n ? s.s : "", an[i].show ? an[i].show : "")) fprintf(stderr, "answer %zu: %d %d %d %s\n", i, r, ran, some, s.n ? s.s : "");
		CHECK(r == an[i].r && ran == an[i].ran && some == an[i].some && !strcmp(s.n ? s.s : "", an[i].show ? an[i].show : ""));
		str_free(&o), str_free(&s);
	}
	/* a made-up one that differs comes with its tables */
	Str o = { 0 }, s = { 0 };
	int ran, some;
	CHECK(!str_addz(&o, DB("15") SET("b", "") DB("14") SET("a", NET_ROW "1\n")) && same_judge(m, &o, &s, &ran, &some) == 1);
	CHECK(!strncmp(s.s, NET_HEAD "c\tid\tnm\n" NET_ROW "\t", 11) && strstr(s.s, NET_HEAD "o\tcid\tnr\td\tp\tdoc\n") && strstr(s.s, NET_HEAD "only in\ta\n" NET_ROW "before\t1\n"));
	/* 100 rows of many, no more */
	o.n = s.n = 0;
	CHECK(!str_addz(&o, DB("-2") NET_HEAD "a\n"));
	for (int i = 0; i < 300; i++) CHECK(!str_addf(&o, NET_ROW "%d\n", i / 2));
	CHECK(!str_addz(&o, NET_END DB("-1") SET("b", "")) && same_judge(m, &o, &s, &ran, &some) == 1);
	int lines = 0;
	for (size_t i = 0; i < s.n; i++) lines += s.s[i] == '\n';
	CHECK(lines == 101);
	str_free(&o), str_free(&s), same_free(m);

	/* PostgreSQL: its names, its strings, READ ONLY; no table; a table twice */
	m = two('p', "SELECT ID from C", "select id from \"c\"", KEYS, 1);
	q.n = 0;
	CHECK(!same_db(m, 1, &q) && !strncmp(q.s, "set transaction read only;\nselect 3 homeros_db;\nwith \"c\"(\"id\", \"nm\") as (select cast(c0 as int), cast(c1 as varchar(3)) from (values (", 100) && !strstr(q.s, "N'"));
	same_free(m);
	same_free(two(0, "select 1", "select 2", NET_HEAD "k\n", 0));
	same_free(two(0, "select id from c", "with c as (select 1 id) select id from c", KEYS, -4));
	same_free(two(0, "select id from dbo.c", "select id from s2.c", NET_ROW "1\t1\t0\tdbo\tc\t1\n" NET_ROW "1\t2\t0\ts2\tc\t0\n", -5));
	str_free(&q), str_free(&again);
	printf("test_sql_same: a query over made-up tables, the databases, the answers\n");
	return 0;
}
