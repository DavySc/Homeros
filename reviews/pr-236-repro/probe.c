/* requirements (design/FEATURES.md): F5.3 */
/* SQL buffers in the editor (sql.h) against the test servers (see
   test_sql.c): F5 on the whole buffer and on a selection, GO batches and
   GO n, the grids then their messages, Alt+Break, the
   results split opened and closed, the folder's connection and :Connect,
   the connections file's refusals, and the catalog. */
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef _WIN32   /* src/sql/check.sh builds it for Windows (make win) */
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#define setenv(k, v, o) _putenv_s(k, v)
#define TMP getenv("TEMP")
#else
#define TMP "/tmp"
#endif
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "grid.h"
#include "tools.h"

static Editor e;
static char res[1 << 16];

/* the buffer shown below the query, as text: its last 64 KB */
static const char *results(void)
{
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	size_t z = w ? text_len(w->buf->text) : 0, a = z > sizeof res - 1 ? z - (sizeof res - 1) : 0;
	size_t n = w ? text_read(w->buf->text, a, res, z - a) : 0;
	res[n] = 0;
	return res;
}

/* runs the loop until the results hold s */
static const char *until(const char *s)
{
	for (int i = 0; i < 3000 && !strstr(results(), s); i++) loop_once(10);
	if (!strstr(res, s)) fprintf(stderr, "results:\n%s\nwant: %s\n", res, s);
	return res;
}

/* Enter on the results' first line holding s, down lines below it: what sql_key says */
static int enter_at(const char *s, size_t down)
{
	const char *m = strstr(results(), s);
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	if (!m || !w || core_win_goto(&e, 'w', core_buf_shown(&e, w->buf->nr))) return -1;
	core_goto(&e, text_line_of(w->buf->text, text_len(w->buf->text) - strlen(res) + (size_t)(m - res)) + down, 0);
	return sql_key(&e, KEY_ENTER);
}

static const char *text_of(const Buf *b)   /* b's text, its first 64 KB */
{
	static char t[1 << 16];
	return t[text_read(b->text, 0, t, sizeof t - 1)] = 0, t;
}

static void typed(const char *s)   /* keys as main.c gives them */
{
	for (; *s; s++) keys_input(&e, (unsigned char)*s, 0);
}

static void put(const char *path, const char *s, int mode)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, (mode_t)mode));
}

/* F5 until the session takes it (a cancel answered), at most 3 s: 1 taken */
static int f5_once_idle(void)
{
	for (int i = 0; i < 300; i++) {
		e.msg[0] = 0;
		if (sql_key(&e, KEY_F5) == 1 && !e.msg[0]) return 1;
		loop_once(10);
	}
	return 0;
}


/* hcat's columns as "schema.hcat.column ", or with column NULL the table
   as "schema.hcat " (and the header line's, which is not a row, and
   Postgres's own tables, which are not listed) */
static void hcat(void *ctx, const char *schema, const char *table, const char *column)
{
	char *o = ctx;
	if (!strcasecmp(table, "hcat") || !strcasecmp(table, "table_name") || !strcmp(schema, "pg_catalog"))
		snprintf(o + strlen(o), 256 - strlen(o), column ? "%s.%s.%s " : "%s.%s ", schema, table, column);
}

/* the catalog of the current buffer's connection once read (3 s at most): its columns, hcat's in o */
/* the screen's text after a redraw, each row's cells' bytes */
static const char *screen(void)
{
	static Grid g;
	static char t[1 << 14];
	size_t n = 0;
	CHECK(!grid_resize(&g, 24, 100));
	core_draw(&e, NULL, &g), tools_draw(&e, &g);   /* as main.c draws */
	for (int i = 0; i < g.rows * g.cols && n + 5 < sizeof t; i++) memcpy(t + n, g.c[i].ch, g.c[i].len < 5 ? g.c[i].len : 0), n += g.c[i].len < 5 ? g.c[i].len : 0;
	return t[n] = 0, t;
}

/* the connections picker's items, each followed by a space */
static const char *picked(void)
{
	static char t[4096];
	const char *n;
	*t = 0;
	for (int i = 0; (n = sql_pick(&e, i)) && strlen(t) + strlen(n) + 2 < sizeof t; i++) strcat(strcat(t, n), " ");
	return t;
}

static int catalog(char *o)
{
	int n = 0;
	for (int i = 0; i < 300 && !(n = sql_catalog(&e, e.buf, "hcat", hcat, (*o = 0, o))); i++) loop_once(10);
	return n;
}

/* path holding sql, opened and run to its end */
static const char *f5(const char *path, const char *sql)
{
	put(path, sql, 0600);
	CHECK(!core_edit_file(&e, path, 0) && sql_key(&e, KEY_F5) == 1);
	return until("Completion time");
}

/* a one-column, one-row set (ASCII, under sql.c's CAP) as the results lay
   it out: the names on their rule, the row, its count */
static const char *one(const char *name, const char *val)
{
	static char o[512];
	size_t w = strlen(name) > strlen(val) ? strlen(name) : strlen(val), n = 0;
	n += (size_t)snprintf(o + n, sizeof o - n, "  \xe2\x94\x82 %-*s\n\xe2\x94\x80\xe2\x94\x80\xe2\x94\xbc", (int)w, name);
	for (size_t i = 0; i <= w; i++) n += (size_t)snprintf(o + n, sizeof o - n, "\xe2\x94\x80");
	snprintf(o + n, sizeof o - n, "\n1 \xe2\x94\x82 %s\n(1 row)\n", val);
	return o;
}

/* the Messages rule */
#define MSGS "\xe2\x94\x80\xe2\x94\x80 Messages \xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\xe2\x94\x80\n"

static int nwins(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; return n; }


static const char *st(void) { const char *s = sql_status(&e, e.buf); return s ? s : "(null)"; }
static void set(const char *q) { text_delete(e.buf->text, 0, text_len(e.buf->text)); text_insert(e.buf->text, 0, q, strlen(q)); }
static const char *run(const char *q)
{
	set(q);
	if (sql_key(&e, KEY_F5) != 1) { printf("  F5 not taken: %s\n", e.msg); return ""; }
	loop_once(10);
	return until("Completion time");
}
static int tc(int pg)   /* the server's own word on this session */
{
	const char *r = run(pg ? "select case when now() = statement_timestamp() then 0 else 1 end as tc\n" : "select @@trancount as tc\n");
	const char *p = strstr(r, "\n1 \xe2\x94\x82 ");
	return p ? atoi(p + 6) : -1;
}
#define SHOW(what) printf("%-58s status=[%s] sql_txn=%d\n", what, st(), sql_txn(&e))
int main(void)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD");
	char dir[512], conf[4096], f[4096];
	snprintf(dir, sizeof dir, "/tmp/probeXXXXXX");
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("pg", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1); setenv("HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\nms2 mssql 127.0.0.1 sa tempdb trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\npg2 pg 127.0.0.1 postgres template1 trust pass=%s\ndir %s/ms ms\ndir %s/pg pg\n", sa, sa, pg, pg, dir, dir);
	put(conf, f, 0600);
	put("ms/p.sql", "select 1 as one\n", 0600);
	put("ms/q.sql", "select 1 as one\n", 0600);
	put("pg/p.sql", "select 1 as one\n", 0600);
	CHECK(!core_open(&e, "ms/p.sql"));
	const char *sc = getenv("SCEN"); if (!sc) sc = "ABCDEFGHIJLMN";
	run("select 1 as one\n"); SHOW("ms connected");
	if (strchr(sc, 'A')) {
		run("begin tran\n"); SHOW("A begin tran");
		run("begin tran\n"); SHOW("A nested begin tran");
		run("commit\n"); SHOW("A inner commit"); printf("   server @@trancount=%d\n", tc(0));
		run("commit\n"); SHOW("A outer commit"); printf("   server @@trancount=%d\n", tc(0));
	}
	if (strchr(sc, 'B')) {
		run("set implicit_transactions on\n"); SHOW("B implicit on");
		run("create table #t(a int)\n"); SHOW("B create under implicit"); printf("   server @@trancount=%d\n", tc(0));
		run("rollback\n"); run("set implicit_transactions off\n"); SHOW("B rollback, off"); printf("   server @@trancount=%d\n", tc(0));
	}
	if (strchr(sc, 'C')) {
		run("begin tran\nsave tran x\nrollback tran x\n"); SHOW("C savepoint rolled back"); printf("   server @@trancount=%d\n", tc(0));
		run("rollback\n"); SHOW("C rollback");
	}
	if (strchr(sc, 'D')) {
		run("set xact_abort on\n"); run("begin tran\nselect 1/0\n"); SHOW("D xact_abort error in tran"); printf("   server @@trancount=%d\n", tc(0));
		run("set xact_abort off\n");
		run("begin tran\ncommit\n"); SHOW("D begin+commit in one batch");
		run("create table #d(a int primary key)\n");
		run("begin tran\ninsert #d values(1)\ninsert #d values(1)\n"); SHOW("D error inside tran, no xact_abort"); printf("   server @@trancount=%d\n", tc(0));
		run("rollback\n"); SHOW("D rollback");
		run("begin tran\n"); set("waitfor delay '0:0:5'\n"); sql_key(&e, KEY_F5); for (int i = 0; i < 50; i++) loop_once(10);
		sql_key(&e, KEY_CTRL_C); for (int i = 0; i < 100; i++) loop_once(10);
		SHOW("D cancel inside tran"); printf("   server @@trancount=%d\n", tc(0));
		run("rollback\n");
	}
	if (strchr(sc, 'E')) {
		run("create table #e(a int)\nbegin tran\n"); SHOW("E begin tran");
		e.msg[0] = 0; int r = sql_connect(&e, "ms2"); printf("E :Connect ms2 with a transaction open: returns %d msg=[%s]\n", r, e.msg); SHOW("E after :Connect ms2");
		run("select 1 as one\n"); SHOW("E F5 on ms2"); printf("   server @@trancount=%d\n", tc(0));
		sql_connect(&e, "ms"); run("begin tran\n"); SHOW("E begin tran on ms");
		e.msg[0] = 0; r = sql_connect(&e, "ms"); printf("E :Connect ms (same) with a transaction open: returns %d msg=[%s]\n", r, e.msg); SHOW("E after :Connect ms");
		run("select 1 as one\n"); printf("   server @@trancount=%d\n", tc(0));
	}
	if (strchr(sc, 'I')) {
		run("select 1 as one\n");
		set("begin tran\nselect 1 as one\n");
		e.msg[0] = 0; int r = sql_compare(&e, "ms ms2"); printf("I :Compare ms ms2 of 'begin tran': %d [%s]\n", r, e.msg);
		for (int i = 0; i < 300; i++) loop_once(10);
		SHOW("I after :Compare with begin tran");
		printf("   screen has TRAN: %d\n", !!strstr(screen(), "TRAN"));
		e.msg[0] = 0; r = sql_disconnect(&e); printf("I :Disconnect: %d [%s]\n", r, e.msg);
		run("rollback\n"); SHOW("I F5 rollback in the query");
		e.msg[0] = 0; r = sql_disconnect(&e); printf("I :Disconnect after the query's rollback: %d [%s]\n", r, e.msg);
		e.msg[0] = 0; r = core_only(&e); r = core_close(&e, 0); printf("I :q: %d quit=%d [%s]\n", r, e.quit, e.msg); e.quit = 0;
		set("select 2 as two\n"); e.msg[0] = 0; r = sql_compare(&e, "ms2 ms"); printf("I :Compare ms2 ms (other order) with transactions open: %d [%s]\n", r, e.msg);
		for (int i = 0; i < 300; i++) loop_once(10);
		e.msg[0] = 0; r = sql_disconnect(&e); printf("I :Disconnect after it: %d [%s]\n", r, e.msg);
		core_only(&e);
	}
	if (strchr(sc, 'G')) {
		CHECK(!core_edit_file(&e, "ms/q.sql", 0));
		run("begin tran\n"); SHOW("G begin tran in q.sql");
		CHECK(!core_edit_file(&e, "ms/p.sql", 0));
		SHOW("G in p.sql, q.sql hidden");
		Buf *q = NULL; for (Buf *b = e.bufs; b; b = b->next) if (b->path && strstr(b->path, "q.sql")) q = b;
		e.msg[0] = 0; int r = q ? core_buf_delete(&e, q->nr, 0) : -9; printf("G :bd q.sql with its transaction open: %d [%s]\n", r, e.msg);
		SHOW("G after :bd q.sql");
		core_only(&e); e.msg[0] = 0; r = core_close(&e, 0); printf("G :q: %d quit=%d [%s]\n", r, e.quit, e.msg); e.quit = 0;
		CHECK(!core_edit_file(&e, "ms/q.sql", 0)); SHOW("G q.sql opened again");
		printf("   server @@trancount=%d\n", tc(0)); run("if @@trancount > 0 rollback\n");
	}
	if (strchr(sc, 'L')) {
		CHECK(!core_edit_file(&e, "pg/p.sql", 0));
		run("select 1 as one\n"); SHOW("pg connected");
		for (int act = 0; act < 2; act++) for (int rep = 0; rep < 5; rep++) {
			set("select 1 as one\n");
			int n = 0, tran = 0, scr = 0, quit = 0;
			if (act) { sql_plan(&e, 1); sql_key(&e, KEY_F5); } else sql_plan(&e, 0);
			for (; n < 3000; n++) {
				loop_once(10);
				if (strstr(st(), "TRAN")) tran++;
				if (strstr(screen(), "TRAN ")) scr++;
				if (sql_txn(&e)) quit++;
				if (strstr(results(), "Completion time")) break;
			}
			printf("L pg %s plan run %d: %d loop turns, TRAN in sql_status on %d, on the drawn screen on %d, sql_txn refused on %d\n", act ? "actual" : "estimated", rep, n, tran, scr, quit);
			if (act) sql_plan(&e, 1);
		}
		SHOW("L after the plans"); printf("   in transaction on server=%d\n", tc(1));
	}
	if (strchr(sc, 'N')) {
		CHECK(!core_edit_file(&e, "pg/p.sql", 0));
		run("begin\n"); SHOW("N pg begin");
		e.msg[0] = 0; int r = sql_connect(&e, "pg2"); printf("N :Connect pg2 with a transaction open: %d [%s]\n", r, e.msg); SHOW("N after");
		run("select 1 as one\n");
		run("begin\n"); set("select pg_sleep(5)\n"); sql_key(&e, KEY_F5); for (int i = 0; i < 50; i++) loop_once(10);
		SHOW("N pg busy in a transaction");
		e.msg[0] = 0; r = sql_disconnect(&e); printf("N :Disconnect while busy in a transaction: %d [%s]\n", r, e.msg);
		sql_key(&e, KEY_CTRL_C); for (int i = 0; i < 100; i++) loop_once(10);
		SHOW("N cancelled in a transaction (failed)");
		run("rollback\n"); SHOW("N rollback");
	}
	return 0;
}
