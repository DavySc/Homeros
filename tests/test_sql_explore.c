/* requirements (design/FEATURES.md): F5.3 */
/* The object explorer (sql.c, F8) against the test servers (see
   test_sql.c): docked left, the servers under their groups, a node's
   children read in the background (the key returns at once with
   "… loading"), SQL Server's system databases in their folder, the object
   folders with their counts, Postgres's schemas, names that need quoting,
   a server that is down shown under its node, refresh (during a load too),
   h and l, F8 closing and reopening with the tree kept, and 10,000
   tables. */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#define setenv(k, v, o) _putenv_s(k, v)
#define TMP getenv("TEMP")
#else
#define TMP "/tmp"
#endif
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"

static Editor e;
static Buf *xb;   /* the explorer's buffer */

static const char *tree(void)   /* the explorer's text */
{
	static char t[1 << 20];
	return t[text_read(xb->text, 0, t, sizeof t - 1)] = 0, t;
}

/* runs the loop until the tree holds s (and no "loading"), as the editor
   runs between keys */
static int seen(const char *s)
{
	for (int i = 0; i < 3000 && (!strstr(tree(), s) || strstr(tree(), "\xe2\x80\xa6 loading")); i++) loop_once(10);
	if (!strstr(tree(), s)) fprintf(stderr, "tree:\n%s\nwant: %s\n", tree(), s);
	return !!strstr(tree(), s);
}

/* the cursor to the tree's first line holding s */
static int on(const char *s)
{
	const char *t = tree(), *m = strstr(t, s);
	if (!m) { fprintf(stderr, "tree:\n%s\nnot in it: %s\n", t, s); return 0; }
	core_goto(&e, text_line_of(xb->text, (size_t)(m - t)), 0);
	return 1;
}

static int face(const char *s)   /* the face of the tree's first s */
{
	unsigned char f[1];
	const char *t = tree(), *m = strstr(t, s);
	if (!m) return -1;
	xb->faces(xb, (size_t)(m - t), (size_t)(m - t) + 1, f);
	return f[0];
}

static int key(int k) { return sql_key(&e, k); }

static const char *cursor(void)   /* the cursor's line */
{
	static char l[256];
	size_t a = text_line_start(xb->text, e.win->line), z = text_line_start(xb->text, e.win->line + 1);
	if (z > a + sizeof l - 1) z = a + sizeof l - 1;
	l[text_read(xb->text, a, l, z - a)] = 0;
	return l;
}

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600));
}

/* s run on connection c in a buffer of its own, to its end, with no error */
static void run(const char *path, const char *c, const char *s)
{
	static char t[1 << 16];
	put(path, s);
	CHECK(!core_edit_file(&e, path, 0) && !sql_connect(&e, c) && sql_key(&e, KEY_F5) == 1);
	for (int i = 0; i < 12000 && !strstr(t, "Completion time"); i++) {
		loop_once(10), *t = 0;
		for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber && w->buf != xb) t[text_read(w->buf->text, 0, t, sizeof t - 1)] = 0;
	}
	if (!strstr(t, "Completion time") || strstr(t, "Msg ") || strstr(t, "ERROR")) { fprintf(stderr, "%s:\n%s\n", path, t); CHECK(0); }
	*t = 0;
	CHECK(!sql_disconnect(&e));
}

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + t.tv_nsec / 1e9;
}

int main(void)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD");
	if (!sa || !pg) { fprintf(stderr, "test_sql_explore: SQL_SA_PASSWORD and SQL_PG_PASSWORD: start the test servers as src/sql/README.md says\n"); return 1; }
	char dir[512], f[4096];
	snprintf(dir, sizeof dir, "%s/sql_exploreXXXXXX", TMP);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	setenv("HOME", dir, 1), setenv("USERPROFILE", dir, 1);
	char all[4096];
	snprintf(all, sizeof all, "ms mssql 127.0.0.1 sa master trust pass=%s\n# group Production\nred mssql 127.0.0.1 sa master trust color=red pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\n"
		"i db2 127.0.0.1 u -\n# group Down\ndead mssql 127.0.0.1:1 sa master trust pass=x\n", sa, sa, pg);
	put("homeros/sql", all);
	CHECK(!core_open(&e, "a.sql"));
	/* the objects: a database whose name needs brackets, each kind once; a
	   Postgres schema whose name needs quotes */
	run("ms.sql", "ms", "if db_id('zexp') is not null drop database zexp\ngo\ncreate database zexp\ngo\nuse zexp\ngo\ncreate table dbo.t1 (a int)\ngo\n"
		"create view dbo.v1 as select a from dbo.t1\ngo\ncreate procedure dbo.p1 as select 1\ngo\ncreate function dbo.f1() returns int as begin return 1 end\ngo\n"
		"create schema [s]]x]\ngo\ncreate table [s]]x].t2 (a int)\ngo\nif db_id('z]x') is not null drop database [z]]x]\ngo\ncreate database [z]]x]\ngo\nuse [z]]x]\ngo\ncreate table dbo.tq (a int)\ngo\nuse master\ngo\n"
		"if db_id('zoff') is not null begin alter database zoff set online; drop database zoff end\ngo\ncreate database zoff\ngo\nalter database zoff set offline\n");
	run("pg.sql", "pg", "drop schema if exists \"h'x\" cascade;\ncreate schema \"h'x\";\ncreate table \"h'x\".t1 (a int);\ncreate table \"h'x\".t2 (a int);\ncreate view \"h'x\".v1 as select 1 as a;\n"
		"create function \"h'x\".f1() returns int language sql as 'select 1';\ncreate procedure \"h'x\".p1() language sql as 'select 1';\n");
	run("pgd.sql", "pg", "drop database if exists zexp2\n");   /* a database of its own: a connection reads it */
	run("pgc.sql", "pg", "create database zexp2\n");
	run("pgs.sql", "pg/zexp2", "create schema hx2;\n");
	CHECK(!core_edit_file(&e, "a.sql", 0));
	Win *query = e.win;

	/* F8: a window of its own on the left, full height; the servers under
	   their groups, with host and kind; Db2 for i is not there */
	CHECK(key(KEY_F8) == 1 && e.win == e.wins && e.win != query && e.buf->nomodifiable && e.buf->nonumber);
	xb = e.buf;
	CHECK(!strncmp(tree(), "\xe2\x96\xb8 ms  ", 8) && strstr(tree(), "\nProduction\n\xe2\x96\xb8 red  127.0.0.1") && strstr(tree(), "SQL Server") && strstr(tree(), "\xe2\x96\xb8 pg  127.0.0.1") && strstr(tree(), "PostgreSQL"));
	CHECK(!strstr(tree(), "\xe2\x96\xb8 i ") && strstr(tree(), "\nDown\n\xe2\x96\xb8 dead"));
	CHECK(face("red ") == FACE_MODE_REPLACE_FG && face("ms ") == FACE_NONE && face("Production") == FACE_MARKUP_HEADING);   /* color= on its name */
	/* l opens a server: its Databases, not yet read */
	CHECK(on("red ") && key('l') == 1 && strstr(cursor(), "\xe2\x96\xbe red") && strstr(tree(), "\n  \xe2\x96\xb8 Databases\n"));
	/* l on Databases: the key returns at once, "… loading" under it, the
	   rest after; the system databases first, in their folder, closed */
	CHECK(on("Databases") && key('l') == 1 && strstr(tree(), "  \xe2\x96\xbe Databases\n    \xe2\x80\xa6 loading\n"));
	CHECK(seen("zexp") && strstr(tree(), "  \xe2\x96\xbe Databases (") && strstr(tree(), "\n    \xe2\x96\xb8 System databases\n    \xe2\x96\xb8 ") && strstr(tree(), "\n    \xe2\x96\xb8 z]x\n") && strstr(tree(), "\n    \xe2\x96\xb8 zexp\n") && !strstr(tree(), "tempdb"));
	CHECK(strstr(cursor(), "Databases"));   /* the cursor stays on its node */
	CHECK(on("System databases") && key(KEY_ENTER) == 1 && strstr(tree(), "\xe2\x96\xbe System databases\n      \xe2\x96\xb8 master\n      \xe2\x96\xb8 model\n      \xe2\x96\xb8 msdb\n      \xe2\x96\xb8 tempdb\n"));
	CHECK(key(KEY_ENTER) == 1 && !strstr(tree(), "tempdb"));   /* Enter closes it again */
	/* a database: its four folders, counted; empty ones say (0) and do not open */
	CHECK(on("zexp") && key('l') == 1 && seen("Tables (") && strstr(tree(), "\xe2\x96\xbe zexp\n      \xe2\x96\xb8 Tables (2)\n      \xe2\x96\xb8 Views (1)\n      \xe2\x96\xb8 Procedures (1)\n      \xe2\x96\xb8 Functions (1)\n"));
	CHECK(on("Tables (2)") && key('l') == 1 && seen("dbo.t1") && strstr(tree(), "\xe2\x96\xbe Tables (2)\n          dbo.t1\n          s]x.t2\n"));
	CHECK(on("z]x") && key('l') == 1 && seen("Tables (1)") && strstr(tree(), "  Views (0)\n") && on("  Views (0)") && key('l') == 1 && !strstr(tree(), "Views (0)\n          "));
	/* the server's error, on the node's one line */
	CHECK(on("zoff") && key('l') == 1 && seen("\xe2\x9c\x97 ") && strstr(tree(), "\xe2\x96\xbe zoff\n      \xe2\x9c\x97 Msg 942, Level 14, State 4, Line 1 Database 'zoff' cannot be opened because it is offline.\n"));
	CHECK(on("Procedures (1)") && key('l') == 1 && seen("dbo.p1") && on("Functions (1)") && key('l') == 1 && seen("dbo.f1"));
	/* h on an object: up to its folder; h on an open folder closes it */
	CHECK(on("dbo.t1") && key('h') == 1 && strstr(cursor(), "Tables (2)") && key('h') == 1 && !strstr(tree(), "dbo.t1") && strstr(cursor(), "\xe2\x96\xb8 Tables (2)"));
	/* R: read again (a table made since shows) */
	run("ms2.sql", "ms", "use zexp\ngo\ncreate table dbo.t3 (a int)\n");
	CHECK(!core_buf_goto(&e, xb->nr) && on("Tables (2)") && key('l') == 1 && !strstr(tree(), "dbo.t3") && key('R') == 1 && seen("dbo.t3") && strstr(tree(), "Tables (3)"));
	/* R during a load: the answer to the first read is dropped, the second one shown */
	CHECK(on("Tables (3)") && key('R') == 1 && key('R') == 1 && strstr(tree(), "\xe2\x80\xa6 loading") && seen("dbo.t3") && strstr(tree(), "Tables (3)\n          dbo.t1\n          dbo.t3\n          s]x.t2\n"));

	/* a server that is down: the error under its node, the fix with it;
	   other servers go on */
	CHECK(on("dead") && key('l') == 1 && on("Databases\n") && key('l') == 1 && seen("\xe2\x9c\x97 "));
	CHECK(strstr(tree(), "\xe2\x96\xbe Databases\n    \xe2\x9c\x97 ") && face("\xe2\x9c\x97 ") == FACE_DIAG_ERROR);   /* the system's words (Windows's differ) */
	/* R on a server reads its databases again */
	CHECK(on("red ") && key('R') == 1 && strstr(tree(), "SQL Server\n  \xe2\x96\xbe Databases\n    \xe2\x80\xa6 loading\n\xe2\x96\xb8 pg") && seen("zexp") && strstr(tree(), "Databases ("));
	/* Postgres: databases, its schemas (those of its own), then the folders */
	CHECK(on("pg ") && key('l') == 1 && on("Databases\n") && key('l') == 1 && seen("postgres") && !strstr(tree(), "template1"));
	CHECK(on("    \xe2\x96\xb8 zexp2") && key('l') == 1 && seen("\xe2\x96\xb8 hx2\n") && !strstr(tree(), "zexp2\n      \xe2\x96\xb8 h'x"));   /* on a connection to it */
	CHECK(on("    \xe2\x96\xb8 postgres") && key('l') == 1 && seen("h'x") && !strstr(tree(), "pg_catalog") && !strstr(tree(), "information_schema"));
	CHECK(on("h'x") && key('l') == 1 && seen("Tables (2)\n        \xe2\x96\xb8 Views (1)\n        \xe2\x96\xb8 Procedures (1)\n        \xe2\x96\xb8 Functions (1)"));
	CHECK(on("Tables (2)\n        \xe2\x96\xb8 Views (1)\n        \xe2\x96\xb8 Procedures (1)") && key('l') == 1 && seen("            t1\n            t2\n"));

	/* F8 from another window goes to the explorer; F8 there closes it, back
	   where it came from; F8 again: the same tree, as it was */
	char was[1 << 14];
	snprintf(was, sizeof was, "%s", tree());
	long qn = 0, n = 0;
	for (Win *w = e.wins; w; w = w->next) n++, qn = w == query ? n : qn;
	CHECK(qn > 1 && !core_win_goto(&e, 'w', qn) && key(KEY_F8) == 1 && e.buf == xb && key(KEY_F8) == 1 && !core_buf_shown(&e, xb->nr) && e.win == query);
	CHECK(key(KEY_F8) == 1 && e.buf == xb && e.win == e.wins && !strcmp(tree(), was));
	/* R on a group: the file again */
	snprintf(f, sizeof f, "# group Production\nred mssql 127.0.0.1 sa master trust color=red pass=%s\nnew mssql 127.0.0.1 sa master trust pass=%s\n", sa, sa);
	put("homeros/sql", f);
	CHECK(on("Production") && key('R') == 1 && !strncmp(tree(), "Production\n\xe2\x96\xb8 red  127.0.0.1", 26) && strstr(tree(), "\n\xe2\x96\xb8 new  127.0.0.1") && !strstr(tree(), "pg") && !strstr(tree(), "dead"));

	/* 10,000 tables in one folder: open and scroll each within a frame */
	run("big.sql", "red", "if db_id('zbig') is not null drop database zbig\ngo\ncreate database zbig\ngo\nuse zbig\ngo\n"
		"set nocount on;\ndeclare @i int = 0, @s nvarchar(max) = '';\nwhile @i < 10000 select @s += 'create table t' + cast(@i as varchar) + ' (a int);', @i += 1;\nexec (@s)\n");
	CHECK(!core_buf_goto(&e, xb->nr) && on("red") && key('l') == 1 && on("Databases") && key('l') == 1 && seen("zbig") && on("zbig") && key('l') == 1 && seen("Tables (10000)"));
	CHECK(on("Tables (10000)") && key('l') == 1 && seen("dbo.t9999"));
	double t[2][5];   /* open, then to the last line: 5 runs each, the median and range */
	for (int i = 0; i < 5; i++) {
		CHECK(on("Tables (10000)") && key('h') == 1);
		double t0 = now();
		CHECK(key('l') == 1);
		double t1 = now();
		keys_input(&e, 'G', 0);
		t[0][i] = t1 - t0, t[1][i] = now() - t1;
	}
	for (int k = 0; k < 2; k++) {
		for (int i = 1; i < 5; i++) for (int j = i; j > 0 && t[k][j - 1] > t[k][j]; j--) { double x = t[k][j]; t[k][j] = t[k][j - 1], t[k][j - 1] = x; }
		fprintf(stderr, "test_sql_explore: 10,000 tables, %s: median %.2f ms, range %.2f-%.2f ms (5 runs)\n", k ? "to the last" : "open", t[k][2] * 1e3, t[k][0] * 1e3, t[k][4] * 1e3);
		CHECK(t[k][2] < 1 / 60.0);   /* a frame */
	}
	/* the databases gone, so the other tests see the server they expect
	   (an offline one leaves its files when dropped: online first) */
	put("homeros/sql", all);
	run("end.sql", "ms", "drop database zexp\ngo\ndrop database [z]]x]\ngo\ndrop database zbig\ngo\nalter database zoff set online\ngo\ndrop database zoff\n");
	run("pgend.sql", "pg", "drop database zexp2\n");
	core_free(&e);
	return 0;
}
