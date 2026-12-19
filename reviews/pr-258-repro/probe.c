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

/* PR 258 review probe: gd in a .sql buffer, keys as main.c gives them.
   probe ms|pg|none 'text' line col 'keys': opens DIR/x.sql holding text,
   puts the cursor, feeds the keys, prints the state.  Tokens: <Esc> <CR>
   <F5> <C-x>; <wait> until the results hold "Completion time"; <msg> runs
   the loop until a message is set (3 s) and clears it after <show>;
   <gd> = clear the message, gd, <msg>; <q> back to x.sql; <go:l,c> cursor;
   <res> to the results window; <at:text> Enter on the results line holding
   text; <show> prints the state now; <sleep> 0.5 s of the loop.
   SETUP in the environment runs first with F5. */
static int nwins(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; return n; }
static Buf *Q;

static void show(const char *tag)
{
	results();
	printf("--- %s\nmsg: %s\nwins: %d  mode: %d\nbuffer: %s%s (full %s) modified %d line %zu col %zu\nstatus: %s\ntext:\n%s<<<\nresults:\n%s<<<\n", tag, e.msg, nwins(), e.mode,
		e.buf->path ? e.buf->path : "(none)", e.buf->nonumber ? " (results)" : "", e.buf->full ? e.buf->full : "(none)", core_modified(e.buf), e.win->line, e.win->col,
		sql_status(&e, e.buf) ? sql_status(&e, e.buf) : "", text_of(e.buf), res);
}

static void feed(const char *s)
{
	for (; *s; s++) {
		int k = (unsigned char)*s;
		if (!strncmp(s, "<Esc>", 5)) k = KEY_ESC, s += 4;
		else if (!strncmp(s, "<CR>", 4)) k = KEY_ENTER, s += 3;
		else if (!strncmp(s, "<F5>", 4)) k = KEY_F5, s += 3;
		else if (!strncmp(s, "<C-", 3) && s[4] == '>') k = s[3] & 31, s += 4;
		else if (!strncmp(s, "<wait>", 6)) { for (int i = 0; i < 20; i++) loop_once(10); until("Completion time"); s += 5; continue; }
		else if (!strncmp(s, "<sleep>", 7)) { for (int i = 0; i < 50; i++) loop_once(10); s += 6; continue; }
		else if (!strncmp(s, "<msg>", 5)) { for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10); s += 4; continue; }
		else if (!strncmp(s, "<gd>", 4)) { *e.msg = 0; keys_input(&e, 'g', 0), keys_input(&e, 'd', 0); for (int i = 0; i < 300 && !*e.msg; i++) loop_once(10); s += 3; continue; }
		else if (!strncmp(s, "<q>", 3)) { core_buf_goto(&e, Q->nr); s += 2; continue; }
		else if (!strncmp(s, "<show>", 6)) { show("show"); *e.msg = 0; s += 5; continue; }
		else if (!strncmp(s, "<go:", 4)) { core_goto(&e, (size_t)atoi(s + 4), (size_t)atoi(strchr(s, ',') + 1)); s = strchr(s, '>'); continue; }
		else if (!strncmp(s, "<res>", 5)) {
			Win *w = e.wins;
			while (w && !w->buf->nonumber) w = w->next;
			if (w) core_win_goto(&e, 'w', core_buf_shown(&e, w->buf->nr));
			s += 4; continue;
		} else if (!strncmp(s, "<at:", 4)) {
			char w[128]; const char *z = strchr(s, '>');
			snprintf(w, sizeof w, "%.*s", (int)(z - s - 4), s + 4);
			printf("enter_at(%s) = %d\n", w, enter_at(w, 0));
			s = z; continue;
		}
		keys_input(&e, k, 0);
	}
}

int main(int argc, char **argv)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD"), *setup = getenv("SETUP"), *pre = getenv("FILES");
	if (argc < 6 || !sa || !pg) return 2;
	char dir[512], conf[4096], f[4096], path[64];
	snprintf(dir, sizeof dir, "%s/probe258XXXXXX", TMP);
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("pg", 0700) && !mkdir("none", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\nmt mssql 127.0.0.1 sa tempdb trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\ndir %s/ms ms\ndir %s/pg pg\n", sa, sa, pg, dir, dir);
	put(conf, f, 0600);
	if (pre) put(pre, "mine\n", 0600);   /* FILES: a file there before gd */
	snprintf(path, sizeof path, "%s/x.sql", argv[1]);
	put(path, setup ? setup : argv[2], 0600);
	CHECK(!core_open(&e, path));
	Q = e.buf;
	if (setup) {
		CHECK(sql_key(&e, KEY_F5) == 1);
		until("Completion time");
		printf("setup: %.600s\n", strstr(res, "Msg ") || strstr(res, "ERROR") ? res : "ok");
		CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, argv[2], strlen(argv[2])));
		core_changed = 1;
	}
	core_goto(&e, (size_t)atoi(argv[3]), (size_t)atoi(argv[4]));
	*e.msg = 0;
	feed(argv[5]);
	for (int i = 0; i < 30; i++) loop_once(10);
	show("end");
	return 0;
}
