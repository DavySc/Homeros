/* requirements (design/FEATURES.md): F5.3 */
/* The object explorer (sql.c, F8) against the test servers (see
   test_sql.c): docked left, the servers under their groups, a node's
   children read in the background (the key returns at once with
   "… loading"), SQL Server's system databases in their folder, the object
   folders with their counts, Postgres's schemas, names that need quoting
   or hold a line break, a server that is down, one that never answers
   (R dials again, Ctrl-C ends it), a wrong password and none (a prompt
   left with Esc not taking :Connect's answer), R (keeping counts, open
   nodes and the cursor; during a load and with its answer on the way),
   h and l, F8 from any mode, closing and reopening with the tree kept and
   the file read again, and 10,000 tables within a frame. */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#define setenv(k, v, o) _putenv_s(k, v)
#define TMP getenv("TEMP")
#define nap(ms) Sleep(ms)
#else
#include <fcntl.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#define SOCKET int
#define TMP "/tmp"
#define nap(ms) usleep((ms) * 1000)
#endif
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "tools.h"
#include "text.h"
#include "../src/sql/db.h"

static Editor e;
static Buf *xb;   /* the explorer's buffer */

/* s's first n bytes with each node's icon and its blank left out (the
   icons have cases of their own), at[k] where its k-th byte was */
static size_t at[1 << 20];
static char *bare(char *s, size_t n)
{
	size_t k = 0;
	for (size_t i = 0; i < n; i++) {
		size_t g = (unsigned char)s[i] == 0xee ? 3 : (unsigned char)s[i] == 0xf3 ? 4 : 0;   /* a private-use glyph */
		if (g && i + g < n && s[i + g] == ' ') { i += g; continue; }
		at[k] = i, s[k++] = s[i];
	}
	return s[k] = 0, s;
}

static const char *tree(void)   /* the explorer's text */
{
	static char t[1 << 20];
	return bare(t, text_read(xb->text, 0, t, sizeof t - 1));
}

/* the tree holds g, an icon and the name after it, the icon in face */
static int icon(const char *g, int face)
{
	static char raw[1 << 14];
	unsigned char f = 0;
	raw[text_read(xb->text, 0, raw, sizeof raw - 1)] = 0;
	const char *m = strstr(raw, g);
	if (m) xb->faces(xb, (size_t)(m - raw), (size_t)(m - raw) + 1, &f);
	if (!m || f != face) fprintf(stderr, "icon %s: %s, face %d, want %d\n", g, m ? "there" : "not there", f, face);
	return m && f == face;
}

/* runs the loop until the tree holds s (and no "loading"), as the editor
   runs between keys */
static int seen(const char *s)
{
	for (int i = 0; i < 3000 && (!strstr(tree(), s) || strstr(tree(), "\xe2\x80\xa6 loading")); i++) loop_once(10);
	if (!strstr(tree(), s)) fprintf(stderr, "tree:\n%s\nwant: %s\n", tree(), s);
	return !!strstr(tree(), s);
}

/* the cursor to the tree's first line holding s after the first a */
static int onin(const char *a, const char *s)
{
	const char *t = tree(), *m = strstr(t, a);
	if (!m || !(m = strstr(m, s))) { fprintf(stderr, "tree:\n%s\nnot in it: %s after %s\n", t, s, a); return 0; }
	core_goto(&e, text_line_of(xb->text, at[m - t]), 0);
	return 1;
}
static int on(const char *s) { return onin("", s); }
static int down(void) { return core_goto(&e, e.win->line + 1, 0), 1; }
static void typed(const char *s) { while (*s) keys_input(&e, (unsigned char)*s++, 0); }

static int to(const Win *t)   /* window t entered (CTRL-W w with its number) */
{
	long n = 0, k = 0;
	for (Win *w = e.wins; w; w = w->next) n++, k = w == t ? n : k;
	return k && !core_win_goto(&e, 'w', k);
}

static int lines(const char *p)   /* the tree's lines that start with p */
{
	int n = 0;
	for (const char *l = tree(); l; l = strchr(l, '\n'), l = l ? l + 1 : l) n += !strncmp(l, p, strlen(p));
	return n;
}

/* a server that takes connections and never answers: the connections
   it has had */
static SOCKET mute;
static int dialed(void)
{
	static int n;
	for (int i = 0; i < 20; i++) loop_once(10);
	while (accept(mute, NULL, NULL) != (SOCKET)-1) n++;   /* left open: a close is an answer */
	return n;
}

static int face(const char *s)   /* the face of the tree's first s */
{
	unsigned char f[1];
	const char *t = tree(), *m = strstr(t, s);
	if (!m) return -1;
	xb->faces(xb, at[m - t], at[m - t] + 1, f);
	return f[0];
}

static int key(int k) { return sql_key(&e, k); }

static const char *cursor(void)   /* the cursor's line */
{
	static char l[256];
	size_t a = text_line_start(xb->text, e.win->line), z = text_line_start(xb->text, e.win->line + 1);
	if (z > a + sizeof l - 1) z = a + sizeof l - 1;
	return bare(l, text_read(xb->text, a, l, z - a));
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
	if (!strstr(t, "Completion time") || strstr(t, "Msg ") || strstr(t, "ERROR") || strstr(t, "ORA-")) { fprintf(stderr, "%s:\n%s\n", path, t); CHECK(0); }
	*t = 0;
	CHECK(!sql_disconnect(&e));
}

static void counted(void *n, const SqlName *o) { (void)o, ++*(int *)n; }

/* s run on a connection of the test's own, to its end, without the
   loop: an answer the explorer has not read waits in its socket */
static void aside(int ora, const char *s)
{
	Db d = { 0 };
	CHECK(!db_open(&d, ora ? DB_ORA : 0, "127.0.0.1", ora ? 1521 : 1433, NULL, ora ? "system" : "sa", getenv(ora ? "SQL_ORA_PASSWORD" : "SQL_SA_PASSWORD"), ora ? "FREEPDB1" : "master", 1));
	for (int q = 0; q < 2; q++) {
		CHECK(!q || !db_query(&d, s));
		for (int i = 0; i < 10000 && (db_state(&d) != DB_READY || !i) && db_state(&d) != DB_DEAD; i++) { CHECK(db_io(&d, 1) >= 0); nap(1); }
	}
	CHECK(db_state(&d) == DB_READY && !strchr(db_out(&d)->s ? db_out(&d)->s : "", NET_ERR[0]));
	db_close(&d);
}

/* the windows a key changed: those not there before, or showing
   another buffer (old, ob: each window then, its buffer) */
static Win *old[64];
static Buf *ob[64];
static int no;
static int changed(const Win *w)
{
	for (int j = 0; j < no; j++) if (old[j] == w && ob[j] == w->buf) return 0;
	return 1;
}

/* the loop run until the changed windows hold until (all: each of them;
   else any): their texts into t, each with its connection after an @;
   their count */
static int gather(const char *until, int all, char *t, size_t cap)
{
	int n = 0, done = 0;
	for (int i = 0; i < 12000 && !done; i++) {   /* 30 s for a materialized view's text the first time on a server (measured) */
		loop_once(10), *t = 0, n = 0, done = all;
		for (Win *w = e.wins; w; w = w->next) {
			if (!changed(w)) continue;
			size_t l = strlen(t);
			const char *c = sql_status(&e, w->buf);
			t[l + text_read(w->buf->text, 0, t + l, cap - l - 1)] = 0;
			n++, done = all ? done && strstr(t + l, until) : done || strstr(t + l, until);
			if (c) snprintf(t + strlen(t), cap - strlen(t), "@%s\n", c);
		}
	}
	return n;
}

/* key k pressed in the explorer ('g': gd; 'G': gd, then back to the
   explorer before its answer; 's': s, then the menu's item pick), the
   windows it changed gathered (gather) into t; back: then F5 in the
   first with a connection, its results gathered too.  Then each
   disconnected, closed or given its buffer back, and its buffer gone.
   The windows it changed, -1 not taken */
static const char *pick;
static int acted(int k, const char *until, int all, int back, char *t, size_t cap)
{
	no = 0;
	for (Win *w = e.wins; w && no < 64; w = w->next) ob[no] = w->buf, old[no++] = w;
	if ((k == 'g' || k == 'G' ? sql_def(&e) : key(k)) != 1 || e.ks.visual || (k == 'G' && !to(e.wins))) return -1;
	for (const char *p = k == 's' ? pick : ""; *p; p++) tools_key(&e, (unsigned char)*p);
	if (k == 's' && !tools_key(&e, KEY_ENTER)) return -1;
	if ((k == 'g' || k == 's') && sql_status(&e, e.buf)) typed("ggA x\x1b" "xx");   /* keys before the answer, in the name it holds */
	int n = gather(until, all, t, cap);
	Win *q = e.wins;
	while (q && !(changed(q) && sql_status(&e, q->buf))) q = q->next;
	if (q && to(q)) typed("ggA x\x1b" "xxddu");   /* ordinary keys there (a line without its break once aborted them) */
	if (back && (!q || !to(q) || key(KEY_F5) != 1 || (n = gather("Completion time", 0, t, cap), !strstr(t, "Completion time")))) return -1;
	if (k == KEY_F5) CHECK(!sql_disconnect(&e));   /* the comparison's sessions, the query's */
	for (int again = 1; again; ) {
		again = 0;
		for (Win *w = e.wins; w && !again; w = w->next) {
			int j = 0, nr = w->buf->nr;
			while (j < no && old[j] != w) j++;
			if (!changed(w)) continue;
			CHECK(to(w) && (!sql_status(&e, e.buf) || !sql_disconnect(&e) || 1) && (j < no ? !core_buf_goto(&e, ob[j]->nr) : !core_close(&e, 0)) && (core_buf_shown(&e, nr) || !core_buf_delete(&e, nr, 1)));
			again = 1;
		}
	}
	return n;
}

/* F5 on a selection in the explorer: the windows it opened, each with
   its run ended, and their texts in t */
static int said(const char *s)   /* the message line comes to say s */
{
	for (int i = 0; i < 3000 && !strstr(e.msg, s); i++) loop_once(10);
	return strstr(e.msg, s) != NULL;
}

static int lacks(const char *item)   /* the cursor's s menu does not offer item: Enter on it opens nothing */
{
	int n = 0;
	for (Win *w = e.wins; w; w = w->next) n++;
	if (key('s') != 1) return 0;
	for (const char *p = item; *p; p++) tools_key(&e, (unsigned char)*p);
	tools_key(&e, KEY_ENTER), tools_key(&e, KEY_ESC), tools_key(&e, KEY_ESC);
	for (Win *w = e.wins; w; w = w->next) n--;
	return !n && e.buf == xb;
}
static int compare(char *t, size_t cap) { return acted(KEY_F5, "Completion time", 1, 0, t, cap); }

static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }   /* a frame, as main.c draws it */

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + t.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
	int host = sql_host(argc, argv);   /* the names' child is this program */
	if (host >= 0) return host;
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD"), *ora = getenv("SQL_ORA_PASSWORD");
	if (!sa || !pg || !ora) { fprintf(stderr, "test_sql_explore: SQL_SA_PASSWORD, SQL_PG_PASSWORD and SQL_ORA_PASSWORD: start the test servers as src/sql/README.md says\n"); return 1; }
	char dir[512], f[4096];
	snprintf(dir, sizeof dir, "%s/sql_exploreXXXXXX", TMP);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	setenv("HOME", dir, 1), setenv("USERPROFILE", dir, 1);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(0x7F000001) };
	socklen_t al = sizeof a;
#ifdef _WIN32
	WSADATA wd;
	u_long nb = 1;
	CHECK(!WSAStartup(MAKEWORD(2, 2), &wd) && (mute = socket(AF_INET, SOCK_STREAM, 0)) != INVALID_SOCKET && !ioctlsocket(mute, FIONBIO, &nb));
#else
	CHECK((mute = socket(AF_INET, SOCK_STREAM, 0)) >= 0 && !fcntl(mute, F_SETFL, O_NONBLOCK));
#endif
	CHECK(!bind(mute, (struct sockaddr *)&a, al) && !listen(mute, 8) && !getsockname(mute, (struct sockaddr *)&a, &al));
	char all[2048];
	snprintf(all, sizeof all, "ms mssql 127.0.0.1 sa master trust pass=%s\n# group Production\nred mssql 127.0.0.1 sa master trust color=red pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\n"
		"i db2 127.0.0.1 u -\nnopw mssql 127.0.0.1 sa master trust\nnp2 mssql 127.0.0.1 sa master trust\nDown mssql 127.0.0.1:1 sa master trust pass=x\n# group Down\ndead mssql 127.0.0.1:1 sa master trust pass=x\nmute mssql 127.0.0.1:%d sa master trust pass=x\nbadpw mssql 127.0.0.1 sa master trust pass=x\n", sa, sa, pg, ntohs(a.sin_port));
	put("homeros/sql", all);
	CHECK(!core_open(&e, "a.sql"));
	/* the objects: a database whose name needs brackets, each kind once; a
	   Postgres schema whose name needs quotes */
	run("ms.sql", "ms", "if db_id('zbig') is not null drop database zbig\ngo\nif db_id('zexp') is not null drop database zexp\ngo\ncreate database zexp\ngo\nuse zexp\ngo\ncreate table dbo.t1 (id int identity, a int, c as a + 1)\ngo\n"
		"create view dbo.v1 as select a from dbo.t1\ngo\ncreate procedure dbo.p1 as select 1\ngo\ncreate function dbo.f1() returns int as begin return 1 end\ngo\n"
		"create schema [s]]x]\ngo\ncreate table [s]]x].t2 (a int)\ngo\nif db_id('z]x') is not null drop database [z]]x]\ngo\ncreate database [z]]x]\ngo\nuse [z]]x]\ngo\ncreate table dbo.tq (a int)\ngo\nuse master\ngo\n"
		"if db_id('System databases') is null create database [System databases]\ngo\nif db_id('zoff') is not null begin alter database zoff set online; drop database zoff end\ngo\ncreate database zoff\ngo\nalter database zoff set offline\n");
	run("pg.sql", "pg", "drop schema if exists \"h'x\" cascade;\ncreate schema \"h'x\";\ncreate table \"h'x\".t1 (id int generated always as identity, a int, g int generated always as (a + 1) stored);\ncreate table \"h'x\".t2 (a int);\ncreate view \"h'x\".v1 as select 1 as a;\n"
		"create function \"h'x\".f1() returns int language sql as 'select 1';\ncreate procedure \"h'x\".p1() language sql as 'select 1';\n"
		"drop schema if exists \"n\nl\" cascade;\ncreate schema \"n\nl\";\ncreate table \"n\nl\".t9 (a int);\n");
	run("pgd.sql", "pg", "drop database if exists zexp2\n");   /* a database of its own: a connection reads it */
	run("pgc.sql", "pg", "create database zexp2\n");
	run("pgs.sql", "pg/zexp2", "create schema hx2;\ncreate function hx2.g(x int) returns int language sql as 'select 1';\ncreate function hx2.g(inout y text) returns text language sql as 'select y';\ncreate procedure hx2.q(a int, inout b text) language sql as 'select ''x''';\n");
	CHECK(!core_edit_file(&e, "a.sql", 0));
	Win *query = e.win;

	CHECK(!grid_resize(&g, 50, 160) && (draw(), e.cols == 160));
	/* F8: a window of its own on the left, 40 wide, full height; the servers under
	   their groups, with host and kind (Db2 for i's own nodes: flow_sql_db2.txt) */
	CHECK(key(KEY_F8) == 1 && e.win == e.wins && e.win != query && e.buf->nomodifiable && e.buf->nonumber && e.buf->nofile);
	xb = e.buf;
	CHECK((draw(), e.win->w == 40));   /* of 160 */
	CHECK(!strncmp(tree(), "\xe2\x96\xb8 ms  ", 8) && strstr(tree(), "\nProduction\n\xe2\x96\xb8 red  127.0.0.1") && strstr(tree(), "SQL Server") && strstr(tree(), "\xe2\x96\xb8 pg  127.0.0.1") && strstr(tree(), "PostgreSQL"));
	CHECK(strstr(tree(), "\xe2\x96\xb8 i  127.0.0.1 Db2 for i  password needed\n") && strstr(tree(), "\nDown\n\xe2\x96\xb8 dead") && strstr(tree(), "\xe2\x96\xb8 nopw  127.0.0.1 SQL Server  password needed\n"));
	CHECK((e.mode = MODE_INSERT, key('l') == 0) && (e.mode = MODE_NORMAL, 1));   /* the tree's keys in Normal mode only */
	CHECK(face("red ") == FACE_MODE_REPLACE_FG && face("ms ") == FACE_NONE && face("Production") == FACE_MARKUP_HEADING);   /* color= on its name */
	/* l opens a server: its Databases, not yet read */
	CHECK(on("red ") && key('l') == 1 && strstr(cursor(), "\xe2\x96\xbe red") && strstr(tree(), "\n  \xe2\x96\xb8 Databases\n"));
	/* l on Databases: the key returns at once, "… loading" under it, the
	   rest after; the system databases first, in their folder, closed */
	CHECK(on("Databases") && key('l') == 1 && strstr(tree(), "  \xe2\x96\xbe Databases\n    \xe2\x80\xa6 loading\n"));
	CHECK(seen("zexp") && strstr(tree(), "  \xe2\x96\xbe Databases (") && strstr(tree(), "\n    \xe2\x96\xb8 System databases\n    \xe2\x96\xb8 ") && strstr(tree(), "\n    \xe2\x96\xb8 z]x\n") && strstr(tree(), "\n    \xe2\x96\xb8 zexp\n") && !strstr(tree(), "tempdb"));
	CHECK(strstr(cursor(), "Databases"));   /* the cursor stays on its node */
	CHECK(on("System databases") && key(KEY_ENTER) == 1 && strstr(tree(), "\xe2\x96\xbe System databases\n      \xe2\x96\xb8 master\n      \xe2\x96\xb8 model\n      \xe2\x96\xb8 msdb\n      \xe2\x96\xb8 tempdb\n"));
	/* R on it reads the databases again, the folder open as it was; the
	   databases' count holds the system ones */
	CHECK(key('R') == 1 && seen("tempdb") && strstr(tree(), "\xe2\x96\xbe System databases\n      \xe2\x96\xb8 master\n") && !strstr(tree(), "\xe2\x9c\x97") && strstr(cursor(), "System databases"));
	snprintf(f, sizeof f, "Databases (%d)\n", lines("    \xe2\x96\xb8 ") + lines("      \xe2\x96\xb8 "));
	CHECK(strstr(tree(), f) != NULL);
	/* R on Databases: a system database open below System databases stays open */
	CHECK(on("      \xe2\x96\xb8 master") && key('l') == 1 && seen("\xe2\x96\xbe master\n") && on("  \xe2\x96\xbe Databases (") && key('R') == 1 && seen("tempdb") && strstr(strstr(tree(), "\xe2\x96\xbe master\n") ? strstr(tree(), "\xe2\x96\xbe master\n") : "", "Tables ("));   /* what master holds no matter */
	CHECK(on("\xe2\x96\xbe master") && key(KEY_ENTER) == 1);
	/* a database named as the folder: open, the folder closed; R keeps each as it was */
	CHECK(on("    \xe2\x96\xbe System databases") && key(KEY_ENTER) == 1 && onin("databases\n", " System databases") && key('l') == 1 && seen("\xe2\x96\xbe System databases\n      ") && on("  \xe2\x96\xbe Databases (") && key('R') == 1 && seen("zoff")
		&& strstr(tree(), "    \xe2\x96\xb8 System databases\n") && strstr(tree(), "    \xe2\x96\xbe System databases\n      ") && onin("databases\n", " System databases") && key(KEY_ENTER) == 1 && on("    \xe2\x96\xb8 System databases") && key(KEY_ENTER) == 1);
	CHECK(on("System databases") && key(KEY_ENTER) == 1 && !strstr(tree(), "tempdb"));   /* Enter closes it again */
	/* a database: its four folders, counted; empty ones say (0) and do not open */
	CHECK(on("zexp") && key('l') == 1 && seen("Tables (") && strstr(tree(), "\xe2\x96\xbe zexp\n      \xe2\x96\xb8 Tables (2)\n      \xe2\x96\xb8 Views (1)\n      \xe2\x96\xb8 Procedures (1)\n      \xe2\x96\xb8 Functions (1)\n"));
	CHECK(on("Tables (2)") && key('l') == 1 && seen("dbo.t1") && strstr(tree(), "\xe2\x96\xbe Tables (2)\n          dbo.t1\n          s]x.t2\n"));
	CHECK(on("z]x") && key('l') == 1 && seen("Tables (1)") && strstr(tree(), "  Views (0)\n") && on("  Views (0)") && key('l') == 1 && !strstr(tree(), "Views (0)\n          "));
	/* the server's error, on the node's one line */
	CHECK(on("zoff") && key('l') == 1 && seen("\xe2\x9c\x97 ") && strstr(tree(), "\xe2\x96\xbe zoff\n      \xe2\x9c\x97 Msg 942, Level 14, State 4, Line 1 Database 'zoff' cannot be opened because it is offline.\n"));
	CHECK(on("Procedures (1)") && key('l') == 1 && seen("dbo.p1") && on("Functions (1)") && key('l') == 1 && seen("dbo.f1"));
	/* h on an object: up to its folder; h on an open folder closes it */
	CHECK(on("dbo.t1") && key('h') == 1 && strstr(cursor(), "Tables (2)") && key('h') == 1 && !strstr(tree(), "dbo.t1") && strstr(cursor(), "\xe2\x96\xb8 Tables (2)"));
	CHECK(key('h') == 1 && strstr(cursor(), "\xe2\x96\xbe zexp"));   /* on a closed one: up */
	/* R on a closed folder: its count until the read gives it, nothing under it */
	run("ms2.sql", "ms", "use zexp\ngo\ncreate table dbo.t3 (a int)\n");
	CHECK(!core_buf_goto(&e, xb->nr) && on("Tables (2)") && key('R') == 1 && strstr(tree(), "\xe2\x96\xb8 Tables (2)\n      \xe2\x96\xb8 Views (1)\n") && seen("\xe2\x96\xb8 Tables (3)\n      \xe2\x96\xb8 Views (1)\n"));
	CHECK(on("  Views (0)") && key('R') == 1 && seen("\n        Views (0)\n"));   /* an empty one: no triangle */
	/* R on an open one: read again (a table made since shows) */
	run("ms3.sql", "ms", "use zexp\ngo\ncreate table dbo.t4 (a int)\n");
	CHECK(!core_buf_goto(&e, xb->nr) && on("Tables (3)") && key('l') == 1 && seen("dbo.t3") && !strstr(tree(), "dbo.t4") && key('R') == 1 && seen("dbo.t4") && strstr(tree(), "Tables (4)"));
	/* R during a load: the answer to the first read is dropped, the second one shown */
	CHECK(on("Tables (4)") && key('R') == 1 && key('R') == 1 && strstr(tree(), "\xe2\x80\xa6 loading") && seen("dbo.t4") && strstr(tree(), "Tables (4)\n          dbo.t1\n          dbo.t3\n          dbo.t4\n          s]x.t2\n"));
	/* R while an answer is on its way: dropped, its connection dialled
	   again (SqlExplore.tla's Fresh): the answer was from before t5 */
	CHECK(key('R') == 1 && (loop_once(0), nap(300), 1));
	aside(0, "create table zexp.dbo.t5 (a int)");
	CHECK(key('R') == 1 && seen("dbo.t5") && strstr(tree(), "Tables (5)"));
	/* R on an object reads its folder; R on a database keeps open what was */
	run("ms4.sql", "ms", "use zexp\ngo\ncreate table dbo.t6 (a int)\n");
	CHECK(!core_buf_goto(&e, xb->nr) && on("dbo.t3") && key('R') == 1 && strstr(cursor(), "Tables (") && seen("dbo.t6") && strstr(tree(), "\xe2\x96\xbe Tables (6)\n          dbo.t1\n          dbo.t3\n          dbo.t4\n          dbo.t5\n          dbo.t6\n          s]x.t2\n") && strstr(cursor(), "dbo.t3"));
	CHECK(key('R') == 1 && (keys_input(&e, 'k', 0), seen("dbo.t6")) && !strstr(cursor(), "dbo.t3") && !strstr(cursor(), "Tables ("));   /* moved meanwhile: left there */
	/* the place an R saved goes with the next R, and with its read failing */
	CHECK(on("dbo.t3") && key('R') == 1 && strstr(cursor(), "Tables (") && key('R') == 1 && seen("dbo.t6") && strstr(cursor(), "Tables ("));
	CHECK(on("dbo.t3") && key('R') == 1 && key(KEY_CTRL_C) == 1 && strstr(cursor(), "Tables (") && key('l') == 1 && seen("dbo.t6") && strstr(cursor(), "Tables ("));
	CHECK(on("    \xe2\x96\xbe zexp") && key('R') == 1 && seen("dbo.p1") && strstr(tree(), "\xe2\x96\xbe zexp\n      \xe2\x96\xbe Tables (6)\n          dbo.t1\n") && strstr(tree(), "\xe2\x96\xbe Functions (1)\n          dbo.f1\n"));
	CHECK(on("\xe2\x96\xbe Tables (6)") && key('h') == 1 && on("    \xe2\x96\xbe zexp") && key('R') == 1 && seen("dbo.p1") && strstr(tree(), "\xe2\x96\xb8 Tables (6)\n"));   /* closed since: stays closed */
	/* an R ended by Ctrl-C: its open nodes not opened by a later read after another R */
	CHECK(on("    \xe2\x96\xbe zexp") && key('R') == 1 && key(KEY_CTRL_C) == 1 && on("z]x") && key('R') == 1 && seen("z]x") && on("zexp\n") && key('l') == 1 && seen("\xe2\x96\xb8 Procedures (1)\n") && strstr(tree(), "\xe2\x96\xb8 Procedures (1)\n"));

	/* a server that is down: the error under its node, the fix with it;
	   other servers go on */
	CHECK(on("dead") && key('l') == 1 && on("Databases\n") && key('l') == 1 && seen("\xe2\x9c\x97 "));
	CHECK(strstr(tree(), "\xe2\x96\xbe Databases\n    \xe2\x9c\x97 ") && face("\xe2\x9c\x97 ") == FACE_DIAG_ERROR);   /* the system's words (Windows's differ) */
	/* a server that never answers: loading until R, which dials again, or
	   Ctrl-C, which ends it; l then reads again; Ctrl-C with nothing to
	   end is Vim's (SqlExplore.tla's Fresh and Cancel) */
	CHECK(key(KEY_CTRL_C) == 0);   /* nothing under way: Vim's (red's connection idle) */
	CHECK(on("mute") && key('l') == 1 && down() && key('l') == 1 && dialed() == 1 && strstr(strstr(tree(), "mute"), "\xe2\x96\xbe Databases\n    \xe2\x80\xa6 loading\n"));
	CHECK(key('R') == 1 && dialed() == 2 && strstr(strstr(tree(), "mute"), "\xe2\x80\xa6 loading\n"));
	CHECK(key(KEY_CTRL_C) == 1 && strstr(strstr(tree(), "mute"), "\xe2\x96\xbe Databases\n    \xe2\x9c\x97 sql: cancelled (R reads again)\n"));
	CHECK(key('l') == 1 && dialed() == 3 && strstr(strstr(tree(), "mute"), "\xe2\x80\xa6 loading\n") && key(KEY_BREAK) == 1);
	/* a wrong password: the server's words in the error's face, the fix with them */
	CHECK(on("badpw") && key('l') == 1 && down() && key('l') == 1 && seen("Login failed") && strstr(tree(), "Check the user and pass= on its line") && face("Login failed") == FACE_DIAG_ERROR);
	/* no pass=: asked for, as :Connect asks; the answer reads the node */
	CHECK(on("nopw") && key('l') == 1 && down() && key('l') == 1 && strstr(e.msg, "Password for sa on nopw"));
	typed(sa), typed("\r");
	CHECK(seen("\xe2\x96\xbe nopw") && strstr(strstr(tree(), "nopw"), "Databases (") && !strstr(tree(), sa));
	CHECK(on("nopw") && key('h') == 1);
	/* a prompt left with Esc: the next one's answer is :Connect's, its buffer connected */
	CHECK(on("np2") && key('l') == 1 && down() && key('l') == 1 && strstr(e.msg, "Password for sa on np2") && (keys_input(&e, KEY_ESC, 0), to(query)));
	CHECK(!sql_connect(&e, "np2") && strstr(e.msg, "Password for sa on np2") && (typed(sa), typed("\r"), !strcmp(sql_status(&e, e.buf), "np2")));
	CHECK(to(e.wins) && e.buf == xb);
	CHECK(on("\nDown\n") && down() && key('R') == 1 && !strcmp(cursor(), "Down\n"));   /* R on a heading: the cursor on it, made anew */
	/* R on a server reads its databases again */
	CHECK(on("red ") && key('R') == 1 && strstr(tree(), "red  127.0.0.1 SQL Server 16") && strstr(tree(), ")\n    \xe2\x80\xa6 loading\n\xe2\x96\xb8 pg") && seen("zexp") && strstr(tree(), "Databases ("));
	/* R reads completion's names again too (Davy, 2026-12-23): a table
	   another program made is not seen until then.  After the check above, as
	   this login gives the version too */
	aside(0, "drop table if exists master.dbo.zcomp");
	put("ms5.sql", "select 1 as one\n");
	CHECK(!core_edit_file(&e, "ms5.sql", 0) && !sql_connect(&e, "red") && sql_key(&e, KEY_F5) == 1);
	const Buf *q = e.buf;
	int new[2] = { 0 };
	for (long long t = loop_now(); loop_now() - t < 1000000000;) loop_once(10);
	aside(0, "create table master.dbo.zcomp (a int)");
	for (int k = 0; k < 2; k++) {
		for (long long t = loop_now(); !new[k] && loop_now() - t < (k ? 5000000000 : 1000000000);) loop_once(10), sql_catalog(&e, q, "", "zcomp", counted, &new[k]);
		CHECK(!core_buf_goto(&e, k ? q->nr : xb->nr) && (k || (on("  \xe2\x96\xbe Databases (") && key('R') == 1 && seen("zexp"))));
	}
	CHECK(!new[0] && new[1] == 2 && !sql_disconnect(&e) && !core_buf_goto(&e, xb->nr));
	aside(0, "drop table master.dbo.zcomp");
	/* Postgres: databases, its schemas (those of its own), then the folders */
	CHECK(on("pg ") && key('l') == 1 && on("Databases\n") && key('l') == 1 && seen("postgres") && !strstr(tree(), "template1"));
	CHECK(on("    \xe2\x96\xb8 zexp2") && key('l') == 1 && seen("\xe2\x96\xb8 hx2\n") && !strstr(tree(), "zexp2\n      \xe2\x96\xb8 h'x"));   /* on a connection to it */
	CHECK(on("    \xe2\x96\xb8 postgres") && key('l') == 1 && seen("h'x") && !strstr(tree(), "pg_catalog") && !strstr(tree(), "information_schema"));
	CHECK(on("h'x") && key('l') == 1 && seen("Tables (2)\n        \xe2\x96\xb8 Views (1)\n        \xe2\x96\xb8 Procedures (1)\n        \xe2\x96\xb8 Functions (1)"));
	CHECK(on("Tables (2)\n        \xe2\x96\xb8 Views (1)\n        \xe2\x96\xb8 Procedures (1)") && key('l') == 1 && seen("            t1\n            t2\n"));
	CHECK(onin("h'x", "Procedures (1)") && key('l') == 1 && onin("h'x", "Functions (1)") && key('l') == 1 && seen("Functions (1)\n            f1\n") && strstr(tree(), "Procedures (1)\n            p1\n"));
	/* a name with a line break: a blank in its place, each node on its own line */
	CHECK(on("\n      \xe2\x96\xb8 n l\n") && down() && key('l') == 1 && seen("\xe2\x96\xbe n l\n        \xe2\x96\xb8 Tables (1)\n") && down() && key('l') == 1 && seen("Tables (1)\n            t9\n          Views (0)\n"));

	/* each node's icon: the server's product, a folder shut or open, the
	   system databases', a database, a schema and each kind of object */
	CHECK(onin("red ", "Views (1)") && key('l') == 1 && seen("dbo.v1"));
	char raw[1 << 14];
	raw[text_read(xb->text, 0, raw, sizeof raw - 1)] = 0;
	CHECK(strstr(raw, "\xee\x9c\x86 red ") && strstr(raw, "\xee\x9d\xae pg ") && strstr(raw, "\xe2\x96\xbe \xf3\xb0\x9d\xb0 Databases") && strstr(raw, "\xe2\x96\xb8 \xf3\xb0\x89\x8b Procedures (1)")
		&& strstr(raw, "\xf3\xb1\x81\xbf System databases") && strstr(raw, "\xf3\xb0\x86\xbc zexp\n") && strstr(raw, "\xf3\xb0\x99\x85 h'x\n") && strstr(raw, "\xf3\xb0\x93\xab t1\n")
		&& strstr(raw, "\xf3\xb1\x82\x94 dbo.v1\n") && strstr(raw, "\xf3\xb0\xaf\x82 p1\n") && strstr(raw, "\xf3\xb0\xa1\xb1 f1\n"));
	/* each in the colour of its kind */
	static const struct { const char *g; int face; } ic[] = {
		{ "\xee\x9c\x86 red", FACE_FUNCTION }, { "\xee\x9d\xae pg", FACE_FUNCTION }, { "\xf3\xb0\x92\x8b i ", FACE_STRING }, { "\xf3\xb0\x9d\xb0 Databases", FACE_TYPE }, { "\xf3\xb0\x89\x8b Procedures", FACE_TYPE },
		{ "\xf3\xb1\x81\xbf System", FACE_TYPE }, { "\xf3\xb0\x86\xbc zexp", FACE_CONSTANT }, { "\xf3\xb0\x99\x85 h'x", FACE_MODULE }, { "\xf3\xb0\x93\xab t1", FACE_STRING },
		{ "\xf3\xb1\x82\x94 dbo.v1", FACE_CONSTANT_BUILTIN }, { "\xf3\xb0\xaf\x82 p1", FACE_KEYWORD }, { "\xf3\xb0\xa1\xb1 f1", FACE_FUNCTION },
	};
	for (size_t k = 0; k < sizeof ic / sizeof *ic; k++) CHECK(icon(ic[k].g, ic[k].face));


	/* an object's keys (the SQL plan's PR 3), each in a query buffer of
	   its own on its database (SQLQuery1 to 19: a name stays taken once
	   its buffer is gone, as SSMS counts on): Enter on a table or view runs its first
	   1000 rows, K describes it, gd opens a definition to edit in place
	   of its name (SSMS's Select Top 1000 Rows, sp_help, Modify) */
	CHECK(onin("red ", "dbo.v1") && acted(KEY_ENTER, "Completion time", 0, 0, f, sizeof f) == 2 && strstr(f, "SELECT TOP (1000) * FROM [dbo].[v1];\n@red/zexp \xe2\x9c\x93\n") && strstr(f, "a\n") && !strstr(f, "Msg "));
	CHECK(to(e.wins) && onin("red ", "dbo.v1") && acted('K', "Completion time", 0, 0, f, sizeof f) == 2 && strstr(f, "[dbo].[v1]\n@red/zexp \xe2\x9c\x93\n") && strstr(f, "view") && !strstr(f, "Msg "));
	CHECK(to(e.wins) && onin("red ", "    \xe2\x96\xbe zexp") && onin("zexp", "Procedures (1)") && key('l') == 1 && seen("dbo.p1"));
	CHECK(onin("red ", "dbo.p1") && acted('g', "GO\n", 0, 1, f, sizeof f) == 2 && !strncmp(f, "USE [zexp]\nGO\ncreate OR ALTER procedure dbo.p1 as select 1\n@red/zexp \xe2\x9c\x93\n", 66) && !strstr(e.msg, "there") && !strstr(f, "Msg "));   /* and runs back */
	CHECK(to(e.wins) && onin("red ", "dbo.p1") && key(KEY_ENTER) == 1 && e.buf == xb && strstr(cursor(), "dbo.p1"));   /* a procedure has no rows */
	CHECK(to(e.wins) && on("Production") && key('K') == 1 && e.buf == xb && strstr(e.msg, "K describes a table"));
	CHECK(onin("red ", "Procedures (1)") && key(KEY_ENTER) == 1 && e.buf == xb && seen("\xe2\x96\xb8 Procedures (1)\n") && key('l') == 1);   /* Enter elsewhere: the tree's own */
	/* s: SSMS's Script As, the object's scripts in a menu, each built by
	   the server in a query buffer of its own; those that can run, run */
	CHECK(to(e.wins) && on("Production") && key('s') == 1 && e.buf == xb && strstr(e.msg, "s scripts a table"));
	CHECK(onin("    \xe2\x96\xbe zexp", "Tables (") && key('l') == 1 && seen("dbo.t1\n"));
	pick = "SELECT";
	CHECK(onin("red ", "dbo.t1\n") && acted('s', "FROM", 0, 1, f, sizeof f) == 2 && strstr(f, "USE [zexp]\nGO\nSELECT [id], [a], [c]\n  FROM [dbo].[t1];\n@red/zexp") && strstr(f, "(0 rows)") && !strstr(f, "Msg "));
	pick = "INSERT";
	CHECK(to(e.wins) && onin("red ", "dbo.t1\n") && acted('s', "VALUES", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\nINSERT INTO [dbo].[t1] ([a])\nVALUES (<a, int,>);\n@red/zexp"));
	pick = "UPDATE";
	CHECK(to(e.wins) && onin("red ", "dbo.t1\n") && acted('s', "WHERE", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\nUPDATE [dbo].[t1]\n   SET [a] = <a, int,>\n WHERE <Search Conditions,,>;\n"));
	pick = "DELETE";
	CHECK(to(e.wins) && onin("red ", "dbo.t1\n") && acted('s', "WHERE", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\nDELETE FROM [dbo].[t1]\n      WHERE <Search Conditions,,>;\n"));
	pick = "DROP";
	CHECK(to(e.wins) && onin("red ", "dbo.t1\n") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\nDROP TABLE [dbo].[t1];\n"));
	CHECK(to(e.wins) && onin("red ", "dbo.v1") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\nDROP VIEW [dbo].[v1];\n"));
	pick = "EXECUTE";
	CHECK(to(e.wins) && onin("red ", "dbo.p1") && acted('s', "EXECUTE", 0, 1, f, sizeof f) == 2 && strstr(f, "GO\nEXECUTE [dbo].[p1];\n") && strstr(f, "(1 row)") && !strstr(f, "Msg "));
	pick = "CREATE";
	CHECK(to(e.wins) && onin("red ", "dbo.v1") && acted('s', "GO\n", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\ncreate OR ALTER view dbo.v1 as select a from dbo.t1"));   /* gd's */
	pick = "SELECT";
	CHECK(to(e.wins) && onin("red ", "dbo.v1") && acted('s', "FROM", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\nSELECT [a]\n  FROM [dbo].[v1];\n"));
	/* a file of the name there: opened, not replaced, as gd's */
	Buf *qb = query->buf;
	put("dbo.v1.sql", "-- mine\n");
	int vb = 0;
	CHECK(to(query) && to(e.wins) && onin("red ", "dbo.v1") && sql_def(&e) == 1 && strstr(e.msg, "sql: ./dbo.v1.sql is there already") && e.win == query && strstr(e.buf->path, "dbo.v1.sql") && (vb = e.buf->nr) && !core_buf_goto(&e, qb->nr) && !core_buf_delete(&e, vb, 1) && !unlink("dbo.v1.sql"));   /* deleted first: Windows keeps a watched file open */
	/* no answer (the procedure gone meanwhile): the buffer that waited
	   goes with it, so the next gd opens one anew */
	aside(0, "exec zexp.sys.sp_executesql N'drop procedure dbo.p1'");
	Buf *pb = NULL;
	CHECK(to(e.wins) && onin("red ", "dbo.p1") && sql_def(&e) == 1 && (pb = e.buf) != xb);
	CHECK(said("no definition of [dbo].[p1] on red/zexp") && !core_buf_find(&e, pb->nr) && query->buf == qb && e.win == query);   /* the query window shows its query again */
	aside(0, "exec zexp.sys.sp_executesql N'create procedure dbo.p1 as select 1'");
	CHECK(to(e.wins) && onin("red ", "dbo.p1") && acted('g', "GO\n", 0, 0, f, sizeof f) == 1 && strstr(f, "GO\ncreate OR ALTER procedure dbo.p1 as select 1\n"));
	/* Postgres's: the name quoted as it quotes it, a function by its arguments */
	CHECK(to(e.wins) && onin("h'x", "t1") && acted(KEY_ENTER, "Completion time", 0, 0, f, sizeof f) == 2 && strstr(f, "SELECT * FROM \"h'x\".t1 LIMIT 1000;\n@pg/postgres \xe2\x9c\x93\n") && !strstr(f, "ERROR"));
	CHECK(to(e.wins) && onin("h'x", "t1") && sql_def(&e) == 1 && e.buf == xb && strstr(e.msg, "gd opens a view's, procedure's or function's definition"));   /* a table has none to edit */
	CHECK(onin("h'x", "f1") && acted('g', "CREATE OR REPLACE FUNCTION", 0, 1, f, sizeof f) == 2 && strstr(f, "SELECT set_config('search_path', ") && strstr(f, "CREATE OR REPLACE FUNCTION \"h'x\".f1()") && strstr(f, "@pg/postgres \xe2\x9c\x93\n") && !strstr(f, "ERROR"));
	/* an overloaded one by its arguments; the answer into its own buffer,
	   though the cursor went back to the tree */
	CHECK(to(e.wins) && onin("pg ", " zexp2") && key('l') == 1 && seen("hx2\n") && onin("zexp2", "hx2") && key('l') == 1 && seen("Functions (2)") && onin("hx2", "Functions (2)") && key('l') == 1 && seen("Functions (2)\n            g\n            g\n"));
	CHECK(onin("hx2", "  g\n") && acted('G', "CREATE OR REPLACE FUNCTION", 0, 0, f, sizeof f) == 1 && strstr(f, "CREATE OR REPLACE FUNCTION hx2.g(") && strstr(f, "@pg/zexp2 \xe2\x9c\x93\n"));
	CHECK(to(e.wins) && onin("h'x", "f1") && key('K') == 1 && e.buf == xb && strstr(e.msg, "K describes PostgreSQL's tables and views"));
	CHECK(lacks("EXECUTE") && strstr(cursor(), "f1"));
	pick = "SELECT";
	CHECK(to(e.wins) && onin("h'x", "t1") && acted('s', "FROM", 0, 1, f, sizeof f) == 2 && strstr(f, "false);\nSELECT id, a, g\n  FROM \"h'x\".t1;\n@pg/postgres") && strstr(f, "(0 rows)") && !strstr(f, "ERROR"));
	pick = "INSERT";
	CHECK(to(e.wins) && onin("h'x", "t1") && acted('s', "VALUES", 0, 0, f, sizeof f) == 1 && strstr(f, "false);\nINSERT INTO \"h'x\".t1 (a)\nVALUES (<a, integer,>);\n"));
	pick = "UPDATE";
	CHECK(to(e.wins) && onin("h'x", "t1") && acted('s', "WHERE", 0, 0, f, sizeof f) == 1 && strstr(f, "false);\nUPDATE \"h'x\".t1\n   SET a = <a, integer,>\n WHERE <Search Conditions,,>;\n"));
	pick = "DROP";
	CHECK(to(e.wins) && onin("h'x", "f1") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "false);\nDROP FUNCTION \"h'x\".f1();\n"));
	CHECK(to(e.wins) && onin("hx2", "  g\n") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "false);\nDROP FUNCTION hx2.g(") && strstr(f, "@pg/zexp2"));
	pick = "EXECUTE";
	CHECK(to(e.wins) && onin("h'x", "p1") && acted('s', "CALL", 0, 1, f, sizeof f) == 2 && strstr(f, "false);\nCALL \"h'x\".p1();\n") && !strstr(f, "ERROR"));
	/* arguments with names and modes: found by their types, each one's place in CALL */
	CHECK(to(e.wins) && onin("hx2", "Procedures (1)") && key('l') == 1 && seen("            q\n"));
	CHECK(onin("hx2", "  q\n") && acted('s', "CALL", 0, 1, f, sizeof f) == 2 && strstr(f, "false);\nCALL hx2.q(NULL, NULL);\n") && !strstr(f, "ERROR"));
	pick = "DROP";
	CHECK(to(e.wins) && onin("hx2", "  q\n") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "false);\nDROP PROCEDURE hx2.q(integer, text);\n"));
	CHECK(to(e.wins) && onin("hx2", "  q\n") && acted('g', "CREATE OR REPLACE PROCEDURE", 0, 1, f, sizeof f) == 2 && strstr(f, "CREATE OR REPLACE PROCEDURE hx2.q(IN a integer, INOUT b text)") && !strstr(f, "ERROR"));
	CHECK(to(query) && to(e.wins));   /* F8 came from the query (the last run may end elsewhere: Windows) */

	/* Ctrl-N: SSMS's New Query, SQLQueryN.sql in the window F8 came from, on
	   the server under the cursor and the database it is in */
	CHECK(onin("red ", "    \xe2\x96\xbe zexp") && key(14) == 1 && e.win == query && strstr(e.buf->path, "SQLQuery20.sql") && !strcmp(sql_status(&e, e.buf), "red/zexp"));
	typed("iselect db_name() as d\x1b");
	CHECK((*f = 0, key(KEY_F5) == 1));   /* no earlier run's text */
	for (int i = 0; i < 3000 && !strstr(f, "Completion time"); i++) {
		loop_once(10), *f = 0;
		for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber && w->buf != xb) f[text_read(w->buf->text, 0, f, sizeof f - 1)] = 0;
	}
	CHECK(strstr(f, "1 \xe2\x94\x82 zexp\n") != NULL);
	CHECK(!sql_disconnect(&e));   /* zexp is dropped at the end */
	CHECK(to(e.wins) && onin("pg ", "h'x") && key(14) == 1 && e.win == query && strstr(e.buf->path, "SQLQuery21.sql") && !strcmp(sql_status(&e, e.buf), "pg/postgres"));
	CHECK(to(e.wins) && on("pg ") && key(14) == 1 && strstr(e.buf->path, "SQLQuery22.sql") && !strcmp(sql_status(&e, e.buf), "pg"));
	CHECK(to(e.wins) && on("Production") && key(14) == 1 && e.buf == xb && strstr(e.msg, "New Query opens on a server"));
	/* F8 from results: the query beside them, the results still shown */
	Win *rw = NULL;
	for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber && w->buf != xb) rw = w;
	Buf *rb = rw ? rw->buf : NULL;
	CHECK(rw && to(rw) && key(KEY_F8) == 1 && e.buf == xb && on("pg ") && key(14) == 1 && strstr(e.buf->path, "SQLQuery23.sql") && core_buf_shown(&e, rb->nr) && rw->buf == rb);
	/* the results below the explorer again, as main.c's first F5s leave
	   them: closing the explorer then lands there, unless F8 goes back */
	CHECK(!core_close(&e, 0) && to(rw) && !core_close(&e, 0) && to(e.wins) && !core_split(&e, 0, 0) && !core_win_goto(&e, 'j', 1) && !core_buf_goto(&e, rb->nr) && to(e.wins) && e.buf == xb);

	/* F5 on a selection: the query of the window F8 came from compared on
	   the servers and databases selected, each once; a heading names none */
	CHECK(to(query) && (typed("iselect db_name() as d\x1b"), to(e.wins)) && onin("red ", "    \xe2\x96\xbe z]x") && (typed("V"), onin("red ", "    \xe2\x96\xbe zexp")));
	CHECK(compare(f, sizeof f) == 2 && strstr(f, "1 \xe2\x94\x82 z]x\n") && strstr(f, "1 \xe2\x94\x82 zexp\n"));   /* one window a database */
	/* a server's own line: the server, on its own database */
	CHECK(to(e.wins) && on("ms ") && (typed("V"), on("\xe2\x96\xbe red ")) && compare(f, sizeof f) == 2 && strstr(f, "1 \xe2\x94\x82 master\n") && strstr(strstr(f, "1 \xe2\x94\x82 master\n") + 1, "1 \xe2\x94\x82 master\n"));
	CHECK(to(e.wins) && on("Production") && (typed("Vj"), key(KEY_F5) == 1) && strstr(e.msg, "2 to 8 connections") && to(e.wins));
	CHECK(on("nopw ") && (typed("V"), key(KEY_F5) == 1) && strstr(e.msg, "2 to 8 connections") && to(e.wins));   /* the line after the selection not in it */

	/* F8 from another window goes to the explorer; F8 there closes it, back
	   where it came from; F8 again: the same tree, as it was */
	char was[1 << 14];
	snprintf(was, sizeof was, "%s", tree());
	CHECK(query != e.wins && to(query) && key(KEY_F8) == 1 && e.buf == xb && key(KEY_F8) == 1 && !core_buf_shown(&e, xb->nr) && e.win == query);
	CHECK(key(KEY_F8) == 1 && e.buf == xb && e.win == e.wins && !strcmp(tree(), was));
	/* opened from one query, entered from another: back to the last */
	CHECK(to(query) && !core_split(&e, 0, 0) && e.win != query && e.win != e.wins->next);
	Win *last = e.win;
	CHECK(key(KEY_F8) == 1 && e.buf == xb && key(KEY_F8) == 1 && e.win == last && !core_close(&e, 0));
	CHECK(to(query) && key(KEY_F8) == 1 && e.buf == xb);
	/* F8 from Insert or Visual mode: ended, as Esc ends them */
	CHECK(key(KEY_F8) == 1 && e.win == query && (keys_input(&e, 'i', 0), e.mode == MODE_INSERT) && key(KEY_F8) == 1 && e.buf == xb && e.mode == MODE_NORMAL);
	CHECK(key(KEY_F8) == 1 && (keys_input(&e, 'v', 0), e.ks.visual) && key(KEY_F8) == 1 && e.buf == xb && !e.ks.visual && e.mode == MODE_NORMAL);
	/* and halfway Insert's CTRL-R, which takes one Esc for itself: typing went on in the tree, and crashed */
	CHECK(key(KEY_F8) == 1 && (keys_input(&e, 'i', 0), keys_input(&e, 18, 0), key(KEY_F8) == 1) && e.buf == xb && e.mode == MODE_NORMAL);
	/* F8 reads the file again: a server added since shows, the others as they were */
	snprintf(f, sizeof f, "%smore mssql 127.0.0.1 sa master trust pass=x\n", all);
	put("homeros/sql", f);
	CHECK(key(KEY_F8) == 1 && key(KEY_F8) == 1 && e.buf == xb && strstr(tree(), "\n\xe2\x96\xb8 more  127.0.0.1") && strstr(tree(), "\xe2\x96\xbe red  127.0.0.1"));
	/* R on a group: the file again; a server whose line is the same keeps
	   its tree, open where it was */
	snprintf(f, sizeof f, "# group Production\nred mssql 127.0.0.1 sa master trust color=red pass=%s\nnew mssql 127.0.0.1 sa master trust pass=%s\n", sa, sa);
	put("homeros/sql", f);
	CHECK(on("Production") && key('R') == 1 && !strncmp(tree(), "Production\n\xe2\x96\xbe red  127.0.0.1", 26) && strstr(tree(), "\n    \xe2\x96\xbe zexp\n") && strstr(tree(), "\n\xe2\x96\xb8 new  127.0.0.1") && !strstr(tree(), "pg") && !strstr(tree(), "dead") && strstr(cursor(), "Production"));
	snprintf(f, sizeof f, "# group Production\nred mssql 127.0.0.1 sa master trust color=green pass=%s\n", sa);   /* its color changed: a server anew */
	put("homeros/sql", f);
	CHECK(on("Production") && key('R') == 1 && strstr(tree(), "\xe2\x96\xb8 red  127.0.0.1") && !strstr(tree(), "zexp") && face("red ") == FACE_MODE_INSERT_FG);

	/* 10,000 tables in one folder: open and scroll each within a frame */
	run("big.sql", "red", "if db_id('zbig') is not null drop database zbig\ngo\ncreate database zbig\ngo\nuse zbig\ngo\n"
		"set nocount on;\ndeclare @i int = 0, @s nvarchar(max) = '';\nwhile @i < 10000 select @s += 'create table t' + cast(@i as varchar) + ' (a int);', @i += 1;\nexec (@s)\n");
	CHECK(!core_buf_goto(&e, xb->nr) && on("red ") && key('l') == 1 && on("Databases") && key('l') == 1 && seen("zbig") && on("zbig") && key('l') == 1 && seen("Tables (10000)"));
	CHECK(on("Tables (10000)") && key('l') == 1 && seen("dbo.t9999"));
	double t[2][5];   /* open, then to the last line, each with its frame: 5 runs each, the median and range */
	for (int i = 0; i < 5; i++) {
		CHECK(on("Tables (10000)") && key('h') == 1);
		draw();
		double t0 = now();
		CHECK(key('l') == 1);
		draw();
		double t1 = now();
		keys_input(&e, 'G', 0), draw();
		t[0][i] = t1 - t0, t[1][i] = now() - t1;
	}
	for (int k = 0; k < 2; k++) {
		for (int i = 1; i < 5; i++) for (int j = i; j > 0 && t[k][j - 1] > t[k][j]; j--) { double x = t[k][j]; t[k][j] = t[k][j - 1], t[k][j - 1] = x; }
		fprintf(stderr, "test_sql_explore: 10,000 tables, %s: median %.2f ms, range %.2f-%.2f ms (5 runs)\n", k ? "to the last" : "open", t[k][2] * 1e3, t[k][0] * 1e3, t[k][4] * 1e3);
		CHECK(t[k][2] < 1 / 60.0);   /* a frame */
	}
	/* R on Databases: a database closed stays closed, though another's folder of that name was open */
	CHECK(on("    \xe2\x96\xb8 zexp") && key('l') == 1 && seen("Tables (6)") && on("  \xe2\x96\xbe Databases (") && key('R') == 1 && seen("dbo.t9999") && strstr(tree(), "\xe2\x96\xbe zexp\n      \xe2\x96\xb8 Tables (6)\n") && strstr(tree(), "\xe2\x96\xbe Tables (10000)\n"));
	/* the place an R saved, used: a later read at that path, with no R, leaves the cursor */
	CHECK(on("\xe2\x96\xb8 Tables (6)") && key('l') == 1 && seen("dbo.t3") && onin("zexp\n", "dbo.t3") && key('R') == 1 && seen("dbo.t3") && strstr(cursor(), "dbo.t3"));
	snprintf(f, sizeof f, "# group Production\nred mssql 127.0.0.1 sa master trust color=blue pass=%s\n", sa);   /* red anew */
	put("homeros/sql", f);
	CHECK(key(KEY_F8) == 1 && key(KEY_F8) == 1 && on("red ") && key('l') == 1 && down() && key('l') == 1 && seen("zexp") && on("    \xe2\x96\xb8 zexp") && key('l') == 1 && seen("Tables (6)") && on("Tables (6)") && key('l') == 1 && seen("dbo.t3") && strstr(cursor(), "Tables (6)"));
	CHECK(!core_only(&e) && key(KEY_F8) == 1 && strstr(e.msg, "sql: the explorer is the only window") && e.buf == xb);
	CHECK(on("red ") && (typed("V"), key(KEY_F5) == 1) && strstr(e.msg, "there is none") && e.buf == xb);   /* no window F8 came from */
	/* Ctrl-N with the explorer alone: the query in a window beside it; a
	   name taken by a file on disk is passed over */
	put("SQLQuery24.sql", "");
	CHECK(on("red ") && key(14) == 1 && e.wins->buf == xb && e.wins->next == e.win && !e.win->next && e.win->x > 0 && strstr(e.buf->path, "SQLQuery25.sql"));
	CHECK(!core_only(&e) && key(KEY_F8) == 1 && e.buf == xb && !core_only(&e));
	/* gd with no answer, the explorer alone: the window opened for it
	   closes (it does not show the explorer twice) */
	CHECK(onin("    \xe2\x96\xbe zexp", "Procedures (") && key('l') == 1 && seen("dbo.p1") && onin("zexp", "dbo.p1"));
	aside(0, "exec zexp.sys.sp_executesql N'drop procedure dbo.p1'");
	CHECK(sql_def(&e) == 1 && e.wins->next && e.buf != xb);
	CHECK(said("no definition of [dbo].[p1]") && !e.wins->next && e.buf == xb);
	/* the explorer in two windows: the keys take the current one's line */
	CHECK(!core_split(&e, 1, 0) && !core_win_goto(&e, 'w', 2) && (e.wins->next && e.wins->buf == xb && e.buf == xb && e.win != e.wins) && onin("zexp", "dbo.t1\n") && e.wins->line != e.win->line);
	CHECK(acted('K', "Completion time", 0, 0, f, sizeof f) >= 1 && strstr(f, "[dbo].[t1]\n@red/zexp"));
	CHECK(!core_win_goto(&e, 'w', 2) && e.buf == xb && key(14) == 1 && strstr(e.buf->path, "SQLQuery") && !strcmp(sql_status(&e, e.buf), "red/zexp"));
	CHECK(!core_buf_delete(&e, 0, 1) && (core_only(&e), e.buf == xb));   /* New Query dials at F5 */
	/* the databases gone, so the other tests see the server they expect
	   (an offline one leaves its files when dropped: online first) */
	put("homeros/sql", all);
	run("end.sql", "ms", "drop database zexp\ngo\ndrop database [System databases]\ngo\ndrop database [z]]x]\ngo\ndrop database zbig\ngo\nalter database zoff set online\ngo\ndrop database zoff\n");
	run("pgend.sql", "pg", "drop database zexp2\n");
	run("pgend2.sql", "pg", "drop schema \"n\nl\" cascade;\n");
	/* Oracle: its schemas, its own in their folder; packages, and
	   procedures and functions in one; a name that needs quotes */
	snprintf(f, sizeof f, "ora oracle 127.0.0.1 system FREEPDB1 trust pass=%s\norb oracle 127.0.0.1 hxr FREEPDB1 trust pass=Hxr_reads1\n", ora);
	put("homeros/sql", f);
	run("ora.sql", "ora", "begin execute immediate 'drop user \"h''x\" cascade'; exception when others then null; end;\n/\nbegin execute immediate 'drop user hxr'; exception when others then null; end;\n/\ncreate user hxr identified by \"Hxr_reads1\";\ngrant create session to hxr;\ncreate user \"h'x\" no authentication quota unlimited on users;\ngrant create table to \"h'x\";\ncreate table \"h'x\".t1 (a number primary key, id number generated always as identity, v as (a + 1), \"d e\" date, z number invisible);\ncreate table \"h'x\".\"t 2\" (id number generated always as identity);\ncreate index \"h'x\".t1 on \"h'x\".t1(\"d e\");\n"
		"create materialized view \"h'x\".m1 as select a from \"h'x\".t1;\ngrant select on \"h'x\".m1 to hxr;\ncreate function \"h'x\".f2(\"o p\" out number) return number is begin return 1; end;\n/\ncreate or replace package system.\"h'x\" is x number; end;\n/\n"   /* a package of the login's named as the schema: not what "h'x"."T1" is in */
		"create view \"h'x\".v1 as select 1 a from dual;\ncreate package \"h'x\".k1 is x number; end;\n/\ncreate package body \"h'x\".k1 is y number; end;\n/\ncreate procedure \"h'x\".p1(a number, b out varchar2) is begin null; end;\n/\ncreate function \"h'x\".f1(x number) return number is begin return 1; end;\n/\n");
	CHECK(key(KEY_F8) == 1 && strstr(tree(), "\xe2\x96\xb8 ora  127.0.0.1 Oracle") && icon("\xf3\xb0\xab\xbc ora", FACE_VARIABLE_BUILTIN) && on("ora ") && key('l') == 1 && on("Schemas") && key('l') == 1 && seen("h'x"));
	CHECK(strstr(tree(), "    \xe2\x96\xb8 System schemas\n") && !strstr(tree(), "SYSTEM") && on("System schemas") && key('l') == 1 && strstr(tree(), "\n      \xe2\x96\xb8 SYSTEM\n"));
	CHECK(on("h'x") && key('l') == 1 && seen("Tables (") && strstr(tree(), "\xe2\x96\xbe h'x\n      \xe2\x96\xb8 Tables (2)\n      \xe2\x96\xb8 Views (2)\n      \xe2\x96\xb8 Packages (1)\n      \xe2\x96\xb8 Procedures and functions (3)\n"));
	CHECK(on("Tables (2)") && key('l') == 1 && seen("T1") && strstr(tree(), "Tables (2)\n          T1\n          t 2\n") && on("Procedures and") && key('l') == 1 && seen("P1") && strstr(tree(), "(3)\n          F1\n          F2\n          P1\n") && on("Packages (1)") && key('l') == 1 && seen("K1"));
	/* its objects: Enter, K, gd and s, the statements run as they come */
	CHECK(onin("h'x\n", "Views") && key('l') == 1 && seen("V1"));
	CHECK(onin("h'x\n", "T1\n") && acted(KEY_ENTER, "Completion time", 0, 0, f, sizeof f) == 2 && strstr(f, "SELECT * FROM \"h'x\".\"T1\" FETCH FIRST 1000 ROWS ONLY;\n@ora \xe2\x9c\x93\n") && !strstr(f, "ORA-"));
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('K', "Completion time", 0, 0, f, sizeof f) == 2 && strstr(f, "\"h'x\".\"T1\"\n@ora \xe2\x9c\x93\n") && strstr(f, "TABLE") && !strstr(f, "ORA-"));
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('g', "CREATE TABLE", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\n") && strstr(f, "CREATE TABLE \"h'x\".\"T1\"") && !strstr(f, "ORA-"));
	CHECK(to(e.wins) && onin("h'x\n", "V1\n") && acted('g', "VIEW", 0, 1, f, sizeof f) == 2 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\n") && strstr(f, "VIEW \"h'x\".\"V1\"") && !strstr(f, "ORA-"));
	pick = "SELECT";
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('s', "FROM", 0, 1, f, sizeof f) == 2 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\n") && strstr(f, "SELECT \"A\", \"ID\", \"V\", \"d e\"\n  FROM \"h'x\".\"T1\";\n@ora") && strstr(f, "(0 rows)") && !strstr(f, "ORA-"));
	pick = "INSERT";
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('s', "VALUES", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nINSERT INTO \"h'x\".\"T1\" (\"A\", \"d e\")\nVALUES (<A, NUMBER,>, <d e, DATE,>);\n") && !strstr(f, "ORA-"));
	pick = "UPDATE";
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('s', "WHERE", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nUPDATE \"h'x\".\"T1\"\n   SET \"A\" = <A, NUMBER,>, \"d e\" = <d e, DATE,>\n WHERE <Search Conditions,,>;\n") && !strstr(f, "ORA-"));
	pick = "DELETE";
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('s', "WHERE", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nDELETE FROM \"h'x\".\"T1\"\n      WHERE <Search Conditions,,>;\n") && !strstr(f, "ORA-"));
	pick = "DROP";
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nDROP TABLE \"h'x\".\"T1\";\n") && !strstr(f, "ORA-"));
	pick = "CREATE";
	CHECK(to(e.wins) && onin("h'x\n", "T1\n") && acted('s', "CREATE TABLE", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\n") && strstr(f, "CREATE TABLE \"h'x\".\"T1\"") && !strstr(f, "ORA-"));
	pick = "DROP";
	CHECK(to(e.wins) && onin("h'x\n", "V1\n") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nDROP VIEW \"h'x\".\"V1\";\n") && !strstr(f, "ORA-"));
	pick = "DROP";
	CHECK(to(e.wins) && onin("h'x\n", "K1\n") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nDROP PACKAGE \"h'x\".\"K1\";\n") && !strstr(f, "ORA-"));
	pick = "EXECUTE";
	CHECK(to(e.wins) && onin("h'x\n", "P1\n") && acted('s', "BEGIN", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nBEGIN\n  \"h'x\".\"P1\"(\"A\" => NULL, \"B\" => <B, VARCHAR2,>);\nEND;\n/\n") && !strstr(f, "ORA-"));
	CHECK(to(e.wins) && onin("h'x\n", "K1\n") && acted('g', "PACKAGE", 0, 1, f, sizeof f) == 2 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\n") && strstr(f, "PACKAGE \"h'x\".\"K1\"") && !strstr(f, "ORA-"));
	pick = "EXECUTE";
	CHECK(to(e.wins) && onin("h'x\n", "F2\n") && acted('s', "END", 0, 0, f, sizeof f) == 1 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nBEGIN\n  <Result,,> := \"h'x\".\"F2\"(\"o p\" => <o p, NUMBER,>);\nEND;\n/\n"));   /* SQL calls none with an OUT parameter */
	CHECK(to(e.wins) && onin("Views", "M1\n") && acted('g', "VIEW", 0, 0, f, sizeof f) == 1 && strstr(f, "CREATE MATERIALIZED VIEW \"h'x\".\"M1\""));
	CHECK(to(e.wins) && onin("Views", "M1\n") && acted('K', "Completion time", 0, 0, f, sizeof f) == 2 && strstr(f, "MATERIALIZED VIEW") && strstr(f, "NUMBER") && !strstr(f, "ORA-"));
	pick = "DROP";
	CHECK(to(e.wins) && onin("Views", "M1\n") && acted('s', "DROP", 0, 0, f, sizeof f) == 1 && strstr(f, "DROP MATERIALIZED VIEW \"h'x\".\"M1\";\n"));
	CHECK(to(e.wins) && onin("Views", "V1\n") && lacks("INSERT") && onin("h'x\n", "K1\n") && lacks("EXECUTE"));
	for (int i = 0; i < 2; i++) {
		CHECK(to(e.wins) && onin("h'x\n", "t 2\n") && key('s') == 1);
		for (const char *q = i ? "INSERT" : "UPDATE"; *q; q++) tools_key(&e, (unsigned char)*q);
		CHECK(tools_key(&e, KEY_ENTER) && said("no definition of \"h'x\".\"t 2\" on ora"));   /* Oracle fills its one column */
	}
	aside(1, "drop package system.\"h'x\"");   /* PL/SQL reads "h'x"."F1" in it first */
	pick = "EXECUTE";
	CHECK(to(e.wins) && onin("h'x\n", "F1\n") && acted('s', "FROM dual", 0, 1, f, sizeof f) == 2 && strstr(f, "ALTER SESSION SET CURRENT_SCHEMA = \"SYSTEM\";\nSELECT \"h'x\".\"F1\"(\"X\" => NULL) FROM dual;\n") && strstr(f, "(1 row)") && !strstr(f, "ORA-"));
	/* a login that may only read a materialized view is shown its table alone */
	CHECK(to(e.wins) && on("orb ") && key('l') == 1 && onin("orb ", "Schemas") && key('l') == 1 && seen("HXR") && onin("orb ", "h'x") && key('l') == 1 && seen("Tables (1)") && onin("orb ", "Tables (1)") && key('l') == 1 && seen("Tables (1)\n          M1\n"));
	run("oraend.sql", "ora", "drop user \"h'x\" cascade;\n");
	grid_free(&g);
	core_free(&e);
	return 0;
}
