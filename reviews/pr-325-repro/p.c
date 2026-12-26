/* review probes for PR 325: p SCENARIO [server].  Links as a test (every module); see README in this folder. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include "core.h"
#include "file.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "grid.h"
#include "tools.h"
static Editor e;
static Grid gr;
static char res[1 << 16];
static const char *results(void)
{
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	size_t n = w ? text_read(w->buf->text, 0, res, sizeof res - 1) : 0;
	res[n] = 0;
	return res;
}
static const char *until(const char *s)
{
	for (int i = 0; i < 1500 && !strstr(results(), s); i++) loop_once(10);
	return res;
}
static void spin(int ms) { for (long long t = loop_now(); loop_now() - t < ms * 1000000LL;) loop_once(10); }
static void put(const char *f, const char *s) { FILE *p = fopen(f, "w"); fwrite(s, 1, strlen(s), p); fclose(p); }
static void cut(int port)
{
	struct sockaddr_in a;
	for (int fd = 3; fd < 1024; fd++) {
		socklen_t n = sizeof a;
		if (!getpeername(fd, (struct sockaddr *)&a, &n) && a.sin_family == AF_INET && ntohs(a.sin_port) == port) shutdown(fd, SHUT_RDWR);
	}
}
static void pg(const char *q)
{
	char c[2000];
	snprintf(c, sizeof c, "PGPASSWORD=$SQL_PG_PASSWORD psql -q -h 127.0.0.1 -U postgres -c \"%s\" >/dev/null 2>&1", q);
	if (system(c)) printf("  (aside failed: %s)\n", q);
}
static void ms(const char *q)
{
	char c[2000];
	snprintf(c, sizeof c, "docker exec mssql /opt/mssql-tools18/bin/sqlcmd -C -U sa -P $SQL_SA_PASSWORD -b -Q \"%s\" >/dev/null 2>&1", q);
	if (system(c)) printf("  (aside failed: %s)\n", q);
}
static void names(void *ctx, const char *schema, const char *table, const char *column) { (void)schema, (void)table; char *o = ctx; if (column) snprintf(o + strlen(o), 400 - strlen(o), "%s ", column); else strcat(o, "T "); }
/* table's columns as completion has them now */
static const char *cols(const Buf *b, const char *table)
{
	static char o[400];
	*o = 0;
	int n = sql_catalog(&e, b, table, names, o);
	snprintf(o + strlen(o), 400 - strlen(o), "(%d)", n);
	return o;
}
/* the editor on q.sql holding q, connected to srv */
static void open(const char *file, const char *q, const char *srv)
{
	put(file, q);
	if (core_edit_file(&e, file, 0)) exit(1);
	printf("connect %s %d\n", srv, sql_connect(&e, srv));
}
static void settext(const char *q) { text_delete(e.buf->text, 0, text_len(e.buf->text)), text_insert(e.buf->text, 0, q, strlen(q)); }
static void f5wait(const char *q) { settext(q); *e.msg = 0; keys_input(&e, KEY_F5, 0); if (!strstr(until("Completion time"), "Completion time")) printf("  (no end in 15 s: msg [%s] results [%.200s])\n", e.msg, res); spin(50); }
int main(int argc, char **argv)
{
	const char *sc = argc > 1 ? argv[1] : "";
	setvbuf(stdout, NULL, _IONBF, 0);
	char d[] = "/tmp/p325XXXXXX", f[900];
	if (!mkdtemp(d) || chdir(d)) return 1;
	setenv("XDG_CONFIG_HOME", d, 1), setenv("XDG_STATE_HOME", d, 1), setenv("HOME", d, 1);
	mkdir("homeros", 0700);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\nms2 mssql 127.0.0.1 sa master trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\nlim pg 127.0.0.1 hlim2 postgres trust pass=%s\nora oracle 127.0.0.1 system FREEPDB1 trust pass=%s\n",
		getenv("SQL_SA_PASSWORD"), getenv("SQL_SA_PASSWORD"), getenv("SQL_PG_PASSWORD"), getenv("SQL_PG_PASSWORD"), getenv("SQL_ORA_PASSWORD"));
	put("homeros/sql", f), chmod("homeros/sql", 0600);
	put("first.sql", "x\n");
	if (core_open(&e, "first.sql")) return 1;
	grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
	if (!strcmp(sc, "kbytes")) {   /* K and gd on a name with C0 A7 (an overlong quote) */
		open("q.sql", "select 1 from [h\xc0\xa7; select 'INJECTED' as ran --]\n", "ms");
		core_goto(&e, 0, 16), *e.msg = 0;
		printf("K returns %d, msg [%s]\n", sql_key(&e, 'K'), e.msg);
		spin(1500);
		printf("results after K:\n%s\n", results());
		*e.msg = 0;
		printf("gd returns %d, msg [%s]\n", sql_def(&e), e.msg);
		spin(1500);
		printf("msg after gd [%s]\n", e.msg);
	} else if (!strcmp(sc, "words")) {   /* which runs make completion read the names again: a table made aside is seen within 3 s after it or not */
		static const char *const t[] = {
			"select 1", "insert into zw_t select 1", "select 1 as a into temp zw_x", "insert into zw_t values (1); select 2 as b into temp zw_y",
			"update zw_t set a = 2", "create temp table zw_c (i int)", "-- create\nselect 1", "select 'drop' as w", "select created from zw_t", "select 1 as drop_date",
			"select 1 as \"x\"; alter table zw_t add b int", "truncate zw_t", "comment on table zw_t is 'x'", "do $$ begin execute 'cre' || 'ate table zw_dyn (i int)'; end $$", "call zw_p()",
			"select 1; merge into zw_t using (select 1 as a) s on false when not matched then insert values (1)", "SeLeCt 1 InTo temp zw_z", "exec sp_rename 'a', 'b'", "rename x", "select\t1\tinto\ttemp zw_q",
			"select 1 as \xc3\xa9" "create", "select @drop", "reindex table zw_t",
		};
		pg("drop table if exists zw_t, zw_dyn cascade; create table zw_t (a int); create or replace procedure zw_p() language plpgsql as \\$\\$ begin execute 'create table if not exists zw_made (i int)'; end \\$\\$");
		open("q.sql", "select 1\n", "pg");
		f5wait("select 1\n");
		spin(1500);
		printf("at the start zw_t: %s\n", cols(e.buf, "zw_t"));
		for (size_t i = 0; i < sizeof t / sizeof *t; i++) {
			char q[300], n[40];
			snprintf(n, sizeof n, "zw_n%zu", i);
			snprintf(q, sizeof q, "drop table if exists %s; create table %s (k int)", n, n), pg(q);
			snprintf(q, sizeof q, "%s\n", t[i]);
			f5wait(q);
			int seen = 0;
			for (long long t0 = loop_now(); !seen && loop_now() - t0 < 3000000000LL;) loop_once(10), seen = strstr(cols(e.buf, n), "k ") != NULL;
			printf("%-8s %s\n", seen ? "REREAD" : "no", t[i]);
			snprintf(q, sizeof q, "drop table %s", n), pg(q);
		}
	} else if (!strcmp(sc, "fail")) {   /* a second read that fails: what completion offers after */
		char q[600];
		snprintf(q, sizeof q, "drop table if exists zf_t; create table zf_t (a int, b int); do \\$\\$ begin create role hlim2 login; exception when duplicate_object then null; end \\$\\$; alter role hlim2 password '%s' connection limit 2; grant all on zf_t to hlim2; grant create on schema public to hlim2", getenv("SQL_PG_PASSWORD")), pg(q);
		open("q.sql", "select 1\n", "lim");
		f5wait("select 1\n");
		spin(1500);
		printf("after the first read: zf_t %s\n", cols(e.buf, "zf_t"));
		pg("alter role hlim2 connection limit 1");
		f5wait("create temp table zf_x (i int)\n");
		printf("at the run's end (the second read begun): zf_t %s\n", cols(e.buf, "zf_t"));
		spin(2000);
		printf("2 s later (the second read refused by the role's limit): zf_t %s msg [%s]\n", cols(e.buf, "zf_t"), e.msg);
		f5wait("select 2\n");
		spin(1500);
		printf("after one more run without the words: zf_t %s\n", cols(e.buf, "zf_t"));
		pg("alter role hlim2 connection limit 2");
		f5wait("select 3\n");
		spin(1500);
		printf("the limit back at 2, one more run without the words: zf_t %s\n", cols(e.buf, "zf_t"));
	} else if (!strcmp(sc, "fail2")) {   /* a second read whose query the server answers with an error (the role's statement_timeout) */
		char q[600];
		snprintf(q, sizeof q, "drop table if exists zf_t; create table zf_t (a int, b int); do \\$\\$ begin create role hlim2 login; exception when duplicate_object then null; end \\$\\$; alter role hlim2 password '%s' connection limit 3; alter role hlim2 reset statement_timeout; grant all on zf_t to hlim2", getenv("SQL_PG_PASSWORD")), pg(q);
		open("q.sql", "select 1\n", "lim");
		f5wait("select 1\n");
		spin(1500);
		printf("after the first read: zf_t %s\n", cols(e.buf, "zf_t"));
		pg("alter role hlim2 set statement_timeout = 1");
		f5wait("create temp table zf_x (i int)\n");
		spin(2000);
		printf("2 s after a CREATE (the second read's query cancelled by the server): zf_t %s msg [%s]\n", cols(e.buf, "zf_t"), e.msg);
		pg("alter role hlim2 reset statement_timeout");
		f5wait("select 3\n");
		spin(1500);
		printf("the timeout gone, one more run without the words: zf_t %s\n", cols(e.buf, "zf_t"));
		f5wait("create temp table zf_y (i int)\n");
		spin(1500);
		printf("after the next CREATE: zf_t %s\n", cols(e.buf, "zf_t"));
	} else if (!strncmp(sc, "block", 5)) {   /* SQL Server: buffer A holds an ALTER open; B's CREATE starts a read that waits for A */
		ms("drop table if exists zb_t; create table zb_t (a int)");
		open("b.sql", "select 1\n", "ms");
		Buf *b = e.buf;
		open("a.sql", "select 1\n", "ms");
		Buf *a = e.buf;
		f5wait("select 1\n");
		core_buf_goto(&e, b->nr), f5wait("select 1\n");
		spin(1500);
		printf("start: zb_t %s\n", cols(a, "zb_t"));
		core_buf_goto(&e, a->nr), f5wait("begin tran\nalter table zb_t add c int\n");
		spin(1000);
		printf("A's ALTER open: zb_t %s, status %s\n", cols(a, "zb_t"), sql_status(&e, a));
		core_buf_goto(&e, b->nr), f5wait("create table #x (i int)\n");
		for (int i = 0; i < 4; i++) spin(500), printf("B ran a CREATE, +%d ms: zb_t %s\n", 500 * (i + 1), cols(b, "zb_t"));
		core_buf_goto(&e, a->nr);
		if (!strcmp(sc, "block-cut")) printf("A disconnects: %d\n", sql_disconnect(&e));
		else f5wait(!strcmp(sc, "block-rollback") ? "rollback\n" : "commit\n");
		for (int i = 0; i < 4; i++) spin(500), printf("A ended its transaction, +%d ms: zb_t %s\n", 500 * (i + 1), cols(b, "zb_t"));
	} else if (!strcmp(sc, "cutcmp")) {   /* the connections cut in a :Compare */
		open("q.sql", "select 1 as a\ngo\nwaitfor delay '0:0:10'\ngo\nselect 3 as c\n", "ms");
		printf("compare %d [%s]\n", sql_compare(&e, "ms ms2"), e.msg);
		spin(2000);
		cut(1433);
		spin(1500);
		for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) { size_t n = text_read(w->buf->text, 0, res, sizeof res - 1); res[n] = 0; printf("--- results window (status %s):\n%s\n", w->buf->status ? w->buf->status : "", res); }
		printf("msg [%s]\n", e.msg);
	} else if (!strcmp(sc, "go2")) {   /* cut in GO 3's second time */
		open("q.sql", "select 1 as a\ngo\nwaitfor delay '0:0:3'\ngo 3\nselect 3 as c\n", "ms");
		keys_input(&e, KEY_F5, 0);
		spin(4500);
		cut(1433);
		printf("%s\n", until("undone"));
	} else if (!strcmp(sc, "oracount")) {   /* Oracle: a statement that fails counts as finished? */
		open("q.sql", "select 1 as one from dual;\nselect 1/0 as z from dual;\nselect nosuch from dual;\nbegin dbms_session.sleep(20); end;\n/\n", "ora");
		keys_input(&e, KEY_F5, 0);
		spin(4000);
		cut(1521);
		printf("%s\n", until("undone"));
	} else if (!strcmp(sc, "cutlogin")) {   /* cut while logging in, and after Ctrl-C */
		open("q.sql", "waitfor delay '0:0:10'\n", "ms");
		keys_input(&e, KEY_F5, 0);
		spin(2000);
		printf("Ctrl-C: %d\n", sql_key(&e, KEY_BREAK));
		cut(1433);
		spin(1000);
		printf("%s\nstatus %s\n", results(), sql_status(&e, e.buf));
	} else if (!strcmp(sc, "pgcut")) {   /* Postgres: several statements, a COMMIT among them */
		pg("drop table if exists zc_t; create table zc_t (a int)");
		open("q.sql", "begin; insert into zc_t values (1); commit; select pg_sleep(10); insert into zc_t values (2)\n", "pg");
		keys_input(&e, KEY_F5, 0);
		spin(2000);
		cut(5432);
		printf("%s\n", until("undone"));
		if (system("PGPASSWORD=$SQL_PG_PASSWORD psql -h 127.0.0.1 -U postgres -t -c 'select count(*) as rows_kept from zc_t'")) return 1;
	}
	return 0;
}
