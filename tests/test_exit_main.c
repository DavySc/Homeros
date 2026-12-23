/* src/main.c when the editor cannot go on: poll or a resize's memory fails,
   and it must exit as on a hang-up (tests/hup.py), each buffer's unsaved
   text kept in its journal, not as after :qa, which removes them; a
   start with no terminal keeps the one it recovered; and while it runs, every buffer's journal is made durable, not only the
   current one's (DESIGN.md: fsync at most once a second). */
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "grid.h"
#include "loop.h"
static int t_once(int ms), t_resize(Grid *g, int rows, int cols), t_how;
#define loop_once t_once
#define grid_resize t_resize
#define main homeros_main
#include "../src/main.c"
#undef main
#undef grid_resize
#undef loop_once

static int t_pipe[2], t_rows = 12;
static const char *t_keys;

static int pending(void)
{
	int n = 0;
	for (Buf *f = e.bufs; f; f = f->next) n += f->journal && journal_due(f->journal) >= 0;
	return n;
}

/* main waits with no time limit: nothing may be left to sync.  Then poll
   fails (0), or a resize comes whose grid gets no memory (1) */
static int t_once(int ms)
{
	if (*t_keys || ms >= 0) return loop_once(ms);
	CHECK(!pending());
	if (!t_how) return -1;
	CHECK(t_rows == 12);
	t_rows = 13;
	CHECK(write(t_pipe[1], "x", 1) == 1);
	return loop_once(0);
}
static int t_resize(Grid *g, int rows, int cols) { return rows == 13 ? -1 : grid_resize(g, rows, cols); }

static int t_input(int *out, int *win, int n)
{
	char c;
	(void)n;
	CHECK(read(t_pipe[0], &c, 1) == 1);
	*win = 0;
	*out = *t_keys ? (unsigned char)*t_keys++ : KEY_RESIZE;
	return 1;
}
static int zero(void) { return 0; }
static int fails(void) { return -1; }
static void none(void) {}
static int t_win(int id) { (void)id; return 0; }
static void t_winv(int id) { (void)id; }
static int t_ready(int id) { (void)id; return 1; }
static int t_fds(int fds[2]) { fds[0] = t_pipe[0]; return 1; }
static void t_size(int id, int *rows, int *cols) { (void)id; *rows = t_rows; *cols = 40; }
static void t_present(int id, const Grid *cur, Grid *shown) { (void)id; (void)cur; (void)shown; }
static int t_set(const char *s, size_t n) { (void)s; (void)n; return -1; }
static long t_get(char *s, size_t n) { (void)s; (void)n; return -1; }
static void t_cell(int id, int *w, int *h) { (void)id; *w = *h = 0; }
static void t_title(int id, const char *s) { (void)id; (void)s; }
static Backend t_backend = { zero, none, t_win, t_winv, t_winv, t_fds, t_input, t_size, t_ready, t_present, none, t_set, t_get, t_cell, t_title };

int main(void)
{
	char dir[] = "/tmp/homeros-exit-XXXXXX", keys[128], a[64], bb[64];
	CHECK(mkdtemp(dir) && !setenv("XDG_STATE_HOME", dir, 1) && !setenv("XDG_DATA_HOME", dir, 1) && !setenv("XDG_CONFIG_HOME", dir, 1));
	unsetenv("WAYLAND_DISPLAY");
	snprintf(keys, sizeof keys, "ione\x1b:e %s/b.txt\ritwo\x1b", dir);
	snprintf(a, sizeof a, "%s/a.txt", dir);
	snprintf(bb, sizeof bb, "%s/b.txt", dir);
	for (t_how = 0; t_how < 2; t_how++) {
		pid_t p = fork();
		if (!p) {
			t_keys = keys;
			b = &t_backend;
			CHECK(!pipe(t_pipe) && write(t_pipe[1], keys, strlen(keys)) == (ssize_t)strlen(keys));
			CHECK(homeros_main(2, (char *[]){ "homeros", a, NULL }) == 1 && !*t_keys);
			_exit(0);   /* as the program does: nothing freed */
		}
		int st;
		CHECK(waitpid(p, &st, 0) == p && !st);
		if (!(p = fork())) {   /* a start that finds no terminal: the journal it recovered stays */
			t_backend.open = fails;
			b = &t_backend;
			_exit(homeros_main(2, (char *[]){ "homeros", a, NULL }) != 1);
		}
		CHECK(waitpid(p, &st, 0) == p && !st);
		for (int i = 0; i < 2; i++) {
			Editor r;
			CHECK(!core_open(&r, i ? bb : a));
			CHECK(core_modified(r.buf) && text_len(r.buf->text) == 4);
			CHECK(text_has(r.buf->text, 0, i ? "two\n" : "one\n", 4));
			core_free(&r);   /* its journal goes, for the next round */
		}
	}
	puts("test_exit_main: two edited buffers, both journals synced within a second; poll failing, or a resize without memory: exit 1, both texts recovered at the next open, after a start with no terminal between");
	return 0;
}
