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
#include "text.h"
#include "../src/sql/db.h"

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

/* the cursor to the tree's first line holding s after the first a */
static int onin(const char *a, const char *s)
{
	const char *t = tree(), *m = strstr(t, a);
	if (!m || !(m = strstr(m, s))) { fprintf(stderr, "tree:\n%s\nnot in it: %s after %s\n", t, s, a); return 0; }
	core_goto(&e, text_line_of(xb->text, (size_t)(m - t)), 0);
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

/* s run on a connection of the test's own, to its end, without the
   loop: an answer the explorer has not read waits in its socket */
static void aside(const char *s)
{
	Db d = { 0 };
	CHECK(!db_open(&d, 0, "127.0.0.1", 1433, NULL, "sa", getenv("SQL_SA_PASSWORD"), "master", 1));
	for (int q = 0; q < 2; q++) {
		CHECK(!q || !db_query(&d, s));
		for (int i = 0; i < 10000 && (db_state(&d) != DB_READY || !i) && db_state(&d) != DB_DEAD; i++) { CHECK(db_io(&d, 1) >= 0); nap(1); }
	}
	CHECK(db_state(&d) == DB_READY && !strchr(db_out(&d)->s ? db_out(&d)->s : "", NET_ERR[0]));
	db_close(&d);
}

static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }   /* a frame, as main.c draws it */

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + t.tv_nsec / 1e9;
}


int main(void)
{
	const char *sa = getenv("SQL_SA_PASSWORD");
	char dir[512], all[4096], nm[800];
	snprintf(dir, sizeof dir, "%s/sql_probeXXXXXX", TMP);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	setenv("HOME", dir, 1), setenv("USERPROFILE", dir, 1);
	int L = atoi(getenv("LEN") ? getenv("LEN") : "767");
	memset(nm, 'L', L), nm[L] = 0;
	snprintf(all, sizeof all, "%s mssql 127.0.0.1 sa master trust pass=%s\nms mssql 127.0.0.1 sa master trust pass=%s\n", nm, sa, sa);
	put("homeros/sql", all);
	put("a.sql", "select db_name() as d\n");
	CHECK(!core_open(&e, "a.sql"));
	CHECK(!grid_resize(&g, 50, 160) && (draw(), 1));
	CHECK(key(KEY_F8) == 1);
	xb = e.buf;
	fprintf(stderr, "tree: %.60s...\n", tree());
	CHECK(on("LLL") && key('l') == 1 && on("Databases") && key('l') == 1 && seen("zexp"));
	CHECK(on("    \xe2\x96\xb8 zexp") && (typed("Vj"), 1));
	fprintf(stderr, "F5 -> %d\n", key(KEY_F5));
	fprintf(stderr, "msg: %.200s\n", e.msg);
	return 0;
}
