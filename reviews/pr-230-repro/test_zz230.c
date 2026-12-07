/* Review probe for PR 230: build/san/test_zz230 SCENARIO (prints, never fails).
   Needs the test servers (src/sql/README.md) and SQL_SA_PASSWORD, SQL_PG_PASSWORD. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "grid.h"
#include "tools.h"

static Editor e;
static const char *text_of(const Buf *b) { static char t[4][1 << 18]; static int k; char *o = t[k++ % 4]; return o[text_read(b->text, 0, o, (1 << 18) - 1)] = 0, o; }
static void put(const char *path, const char *s) { FILE *f = fopen(path, "w"); CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600)); }
static int nwins(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; return n; }
static Win *win(int k) { Win *w = e.wins; while (w && --k > 0) w = w->next; return w; }
static void spin(int ms) { for (int i = 0; i < ms / 10; i++) loop_once(10); }
/* until window k's status says the run ended */
static void done(int k) { for (int i = 0; i < 2000; i++) { Win *w = win(k); if (w && w->buf->status && (strstr(w->buf->status, " row") )) return; loop_once(10); } printf("(window %d never finished)\n", k); }
static void show(const char *what) { printf("== %s: %d windows, msg \"%s\"\n", what, nwins(), e.msg); int k = 0; for (Win *w = e.wins; w; w = w->next) printf("-- window %d%s buffer %d status: %s\n%s\n", ++k, w == e.win ? " (current)" : "", w->buf->nr, w->buf->status ? w->buf->status : "", text_of(w->buf)); }
static const char *f5(const char *file, const char *q) { put(file, q); CHECK(!core_edit_file(&e, file, 0)); core_only(&e); CHECK(sql_key(&e, KEY_F5) == 1); spin(50); done(2); return text_of(win(2)->buf); }
static int fillers(const Buf *b) { int n = 0; unsigned char f[4]; const char *t = text_of(b); for (const char *p = t; *p; p = strchr(p, '\n') + 1) { b->faces(b, (size_t)(p - t), (size_t)(p - t) + 1, f); n += f[0] == FACE_DIFF_MINUS; if (!strchr(p, '\n')) break; } return n; }

int main(int argc, char **argv)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD"), *sc = argc > 1 ? argv[1] : "";
	char dir[512] = "/tmp/zz230XXXXXX", conf[4096], f[4096];
	CHECK(sa && pg && mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("pg", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\ncs mssql 127.0.0.1 sa hcs trust pass=%s\nns mssql 127.0.0.1 sa hns trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\ndir %s/ms ms\ndir %s/pg pg\n", sa, sa, sa, pg, dir, dir);
	put(conf, f);
	put("ms/a.sql", "if db_id('hcs') is null create database hcs collate Latin1_General_CS_AS\nif db_id('hns') is null begin create database hns; alter database hns set auto_create_statistics off end\n");
	CHECK(!core_open(&e, "ms/a.sql") && sql_key(&e, KEY_F5) == 1);
	spin(50), done(2);
	printf("setup: %s\n", text_of(win(2)->buf));

	if (!strcmp(sc, "mixed")) {
		/* both databases hold the same keys; only their order differs */
		put("ms/m.sql", "select k, 'same' as v from (values ('0'),('1'),('2'),('9'),('19'),('4b'),('6'),('8'),('56'),('78'),('97'),('036'),('270'),('277'),('314'),('327'),('392'),('727'),('7a0'),('803'),('812'),('922'),('a06'),('a9'),('a91'),('b65')) v(k)\n"
			"order by case db_name() when 'master' then k else reverse(k) end\n");
		CHECK(!core_edit_file(&e, "ms/m.sql", 0) && !core_only(&e) && !sql_compare(&e, "ms cs"));
		spin(50), done(2), done(3), spin(200);
		show("the same 26 keys in both databases");
		printf("RESULT mixed: filler lines: %d in window 2, %d in window 3 (0 expected: no key is missing)\n", fillers(win(2)->buf), fillers(win(3)->buf));
	} else if (!strcmp(sc, "nocount")) {
		f5("ms/n0.sql", "create table ##n (a int)\ninsert ##n values (1)\n");
		put("ms/n.sql", "set nocount on\nselect 1 as a\nset nocount off\nupdate ##n set a = a + 1\n");
		CHECK(!core_edit_file(&e, "ms/n.sql", 0) && !core_only(&e));
		CHECK(sql_key(&e, KEY_F5) == 1); spin(50), done(2);
		const char *a = text_of(win(2)->buf);
		printf("-- without SPC L:\n%s\n", a);
		CHECK(!sql_plan(&e, 1) && sql_key(&e, KEY_F5) == 1); spin(100), done(2);
		const char *b = text_of(win(2)->buf);
		printf("-- with SPC L:\n%s\n", b);
		printf("RESULT nocount: \"(1 row affected)\" without the plan: %d, with it: %d\n", !!strstr(a, "(1 row affected)"), !!strstr(b, "(1 row affected)"));
	} else if (!strcmp(sc, "enter")) {
		put("ms/e.sql", "select 1 as k\nselect * from hcs_only_table\n");
		f5("ms/e0.sql", "use hcs\nif object_id('hcs_only_table') is null create table hcs_only_table (k int)\n");
		CHECK(!core_edit_file(&e, "ms/e.sql", 0) && !core_only(&e));
		CHECK(sql_key(&e, KEY_F5) == 1); spin(50), done(2);
		const char *t = text_of(win(2)->buf), *m = strstr(t, "Msg 208");
		CHECK(m && !core_win_goto(&e, 'w', 2));
		core_goto(&e, text_line_of(win(2)->buf->text, (size_t)(m - t)), 0);
		int r1 = sql_key(&e, KEY_ENTER);
		printf("F5's results: Enter on Msg 208 says %d, now in buffer %d line %zu\n", r1, e.buf->nr, e.win->line);
		CHECK(!core_win_goto(&e, 'w', 1) && !sql_compare(&e, "ms cs"));
		spin(50), done(2), done(3), spin(200);
		show("compare, master lacks the table");
		t = text_of(win(2)->buf), m = strstr(t, "Msg 208");
		CHECK(m && !core_win_goto(&e, 'w', 2));
		core_goto(&e, text_line_of(win(2)->buf->text, (size_t)(m - t)), 0);
		int r2 = sql_key(&e, KEY_ENTER);
		printf("RESULT enter: in :Compare's results Enter on Msg 208 says %d (F5's said %d), now in buffer %d line %zu\n", r2, r1, e.buf->nr, e.win->line);
	} else if (!strcmp(sc, "f5after")) {
		put("ms/f.sql", "select 1 as k, db_name() as d\n");
		CHECK(!core_edit_file(&e, "ms/f.sql", 0) && !core_only(&e) && !sql_compare(&e, "ms cs ns"));
		spin(50), done(2), done(3), done(4), spin(200);
		printf("after :Compare ms cs ns: %d windows\n", nwins());
		CHECK(sql_key(&e, KEY_F5) == 1); spin(300);
		show("then F5 in the query");
		int r = sql_results(&e);
		printf("then SPC r: %d, msg %s\n", r, e.msg); spin(100);
		show("after SPC r");
		printf("RESULT f5after: %d windows\n", nwins());
	} else if (!strcmp(sc, "disc")) {
		const char *cnt = "select count(*) as n from sys.dm_exec_sessions where is_user_process = 1\n";
		printf("sessions before: %s\n", f5("ms/c0.sql", cnt));
		put("ms/d.sql", "begin tran\nselect 1 as k, db_name() as d, @@trancount as open_tran\n");
		CHECK(!core_edit_file(&e, "ms/d.sql", 0) && !core_only(&e) && !sql_compare(&e, "ms cs"));
		spin(50), done(2), done(3), spin(200);
		int r = sql_disconnect(&e);
		printf(":Disconnect in the query after :Compare: %d, msg \"%s\"\n", r, e.msg);
		spin(300);
		printf("RESULT disc: sessions after :Compare and :Disconnect, with their open transactions:\n%s\n", f5("ms/c1.sql", "select session_id, db_name(database_id) as db, open_transaction_count as open_tran from sys.dm_exec_sessions where is_user_process = 1\n"));
	} else if (!strcmp(sc, "schema")) {
		put("ms/s.sql", "if db_name() = 'master' select 1 as k, 'x' as a else select 1 as k, 'x' as a, 'y' as b\nselect 2 as only_one_set where db_name() = 'master'\nif db_name() <> 'master' select 5 as third\n");
		CHECK(!core_edit_file(&e, "ms/s.sql", 0) && !core_only(&e) && !sql_compare(&e, "ms cs"));
		spin(50), done(2), done(3), spin(200);
		show("RESULT schema");
	} else if (!strcmp(sc, "empty")) {
		put("ms/y.sql", "select 1 as k, case db_name() when 'master' then '' else 'x' end as v, 'z' as w\n");
		CHECK(!core_edit_file(&e, "ms/y.sql", 0) && !core_only(&e) && !sql_compare(&e, "ms cs"));
		spin(50), done(2), done(3), spin(200);
		show("empty against x");
		for (int k = 2; k <= 3; k++) {
			const Buf *b = win(k)->buf; const char *t = text_of(b), *l = strstr(t, "\n1 "); unsigned char fc[64]; size_t n = strcspn(l + 1, "\n");
			b->faces(b, (size_t)(l + 1 - t), (size_t)(l + 1 - t) + n, fc);
			int d = 0; for (size_t i = 0; i < n; i++) d += fc[i] == FACE_DIFF_DELTA;
			printf("RESULT empty: window %d: %d bytes of the row carry the changed-cell face\n", k, d);
		}
	} else if (!strcmp(sc, "big")) {
		put("ms/b.sql", "select top 1500 row_number() over (order by (select 1)) + case db_name() when 'master' then 0 else 700 end as k, 'v' as v from sys.all_columns\n");
		CHECK(!core_edit_file(&e, "ms/b.sql", 0) && !core_only(&e) && !sql_compare(&e, "ms cs"));
		spin(50), done(2), done(3), spin(500);
		for (int k = 2; k <= 3; k++) { const char *t = text_of(win(k)->buf); printf("RESULT big: window %d: %zu lines, %d fillers, status %s, tail: %s\n", k, text_lines(win(k)->buf->text), fillers(win(k)->buf), win(k)->buf->status, strstr(t, "(1") ? strstr(t, "(1") : "?"); }
	} else if (!strcmp(sc, "warn")) {
		f5("ms/w0.sql", "use hns\ndrop table if exists nst\ncreate table nst (a int, b int)\ninsert nst select object_id, column_id from sys.all_columns\n");
		put("ms/w.sql", "select a from nst where b = 3\n");
		CHECK(!core_edit_file(&e, "ms/w.sql", 0) && !core_only(&e) && !sql_connect(&e, "ns") && !sql_plan(&e, 0));
		spin(100), done(2);
		printf("RESULT warn (SSMS's warning here is \"Columns With No Statistics\"):\n%s\n", text_of(win(2)->buf));
	} else if (!strcmp(sc, "pg")) {
		put("pg/p.sql", "select 1 as a\n");
		CHECK(!core_edit_file(&e, "pg/p.sql", 0) && !core_only(&e));
		int r = sql_plan(&e, 0);
		printf("SPC l on PostgreSQL: %d, msg \"%s\"\n", r, e.msg);
		r = sql_plan(&e, 1);
		printf("SPC L on PostgreSQL: %d, msg \"%s\"\n", r, e.msg);
		CHECK(sql_key(&e, KEY_F5) == 1); spin(100), done(2);
		printf("RESULT pg: F5 after SPC L:\n%s\n", text_of(win(2)->buf));
	} else if (!strcmp(sc, "planf5")) {
		/* F5 in the results after SPC l: the query runs for real? */
		f5("ms/q0.sql", "create table ##q (a int)\ninsert ##q values (1)\n");
		put("ms/q.sql", "update ##q set a = a + 1\nselect a from ##q\n");
		CHECK(!core_edit_file(&e, "ms/q.sql", 0) && !core_only(&e) && !sql_plan(&e, 0));
		spin(100), done(2);
		printf("-- SPC l:\n%s\n", text_of(win(2)->buf));
		CHECK(!core_win_goto(&e, 'w', 2) && sql_key(&e, KEY_F5) == 1); spin(100), done(2);
		printf("RESULT planf5: F5 in the plan's results:\n%s\n", text_of(win(2)->buf));
		CHECK(!sql_plan(&e, 0)); spin(100), done(2);
		printf("-- SPC l in the results:\n%s\n", text_of(win(2)->buf));
	}
	return 0;
}
