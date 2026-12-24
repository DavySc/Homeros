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
#ifdef _WIN32   /* src/sql/check.sh builds it for Windows */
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

static const char *lineof(Buf *b, size_t l) { static char t[400]; size_t a = text_line_start(b->text, l), z = text_line_start(b->text, l + 1), n = z - a < 399 ? z - a : 399; n = text_read(b->text, a, t, n); t[n] = 0; if (n && t[n-1]=='\n') t[n-1]=0; return t; }
static Buf *Q;
static void run(const char *path, const char *sql)
{
	put(path, sql, 0600);
	CHECK(!core_edit_file(&e, path, 0)); Q = e.buf;
	CHECK(sql_key(&e, KEY_F5) == 1);
	until("Completion time");
}
static void pr(const char *what, const char *needle, size_t down)
{
	if (Q) { core_win_goto(&e, 'w', core_buf_shown(&e, Q->nr)); core_goto(&e, 0, 0); }
	e.msg[0] = 0;
	int r = enter_at(needle, down);
	printf("%-42s -> %d  buf=%s line %zu col %zu [%s] msg=[%s]\n", what, r, e.buf == Q ? "query" : "OTHER", e.win->line + 1, e.win->col, e.buf == Q ? lineof(e.buf, e.win->line) : "", e.msg);
	fflush(stdout);
}
int main(int argc, char **argv)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD");
	char dir[512], conf[4096], f[4096];
	snprintf(dir, sizeof dir, "%s/sql_probeXXXXXX", TMP);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("pg", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1); setenv("HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\ndir %s/ms ms\ndir %s/pg pg\n", sa, pg, dir, dir);
	put(conf, f, 0600);
	put("ms/0.sql", "select 1\n", 0600);
	CHECK(!core_open(&e, "ms/0.sql"));
	int dump = argc > 1;
#include "/tmp/probe/cases.inc"
	return 0;
}
