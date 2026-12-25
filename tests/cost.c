/* What a key costs, counted so that a shared runner gives the same answer as
   Davy's laptop: src/main.c on a scripted backend that shows each frame in
   both the terminal's and the window's way, run by tools/cost.py under
   Callgrind.  Each step below runs its keys twice to warm up, then again
   counted; then the clock, which stands still while keys come, runs on for
   a pause, so that each timer the keys armed (the lint, the snippets' index,
   the journal's sync) fires there and never between keys, however slow the
   machine.  A frame may not allocate once warm (CLAUDE.md: no allocation in
   the redraw path after first use): malloc and its kin here take the place
   of libc's for every library too. */
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <valgrind/callgrind.h>
#include "check.h"
#include "test_font_env.h"
/* keys come one by one, as typed: the reparse after each is never cut short */
#include "core.h"
#include "loop.h"
static int c_waiting(void) { return 0; }
#define loop_waiting c_waiting
#define core_draw(e, t, g) (c_drawing = 1, core_draw(e, t, g))
static int c_drawing;
#define main homeros_main
#include "../src/main.c"
#undef main
#include "font.h"
#include "paint.h"

extern void *__libc_malloc(size_t), *__libc_calloc(size_t, size_t), *__libc_realloc(void *, size_t), *__libc_memalign(size_t, size_t);
static int c_allocs;
void *malloc(size_t n) { c_allocs += c_drawing; return __libc_malloc(n); }
void *calloc(size_t k, size_t n) { c_allocs += c_drawing; return __libc_calloc(k, n); }
void *realloc(void *p, size_t n) { c_allocs += c_drawing; return __libc_realloc(p, n); }
void *memalign(size_t a, size_t n) { c_allocs += c_drawing; return __libc_memalign(a, n); }
void *aligned_alloc(size_t a, size_t n) { return memalign(a, n); }
int posix_memalign(void **p, size_t a, size_t n) { return (*p = memalign(a, n)) ? 0 : ENOMEM; }

static long long c_now = 1;   /* seconds */
int clock_gettime(clockid_t id, struct timespec *t) { (void)id; *t = (struct timespec){ .tv_sec = c_now }; return 0; }

enum { ROWS = 45, COLS = 160, PAUSE = 8 };   /* a pause: this many seconds, a turn of the loop each */
/* the steps of a language's file: before is typed first, uncounted; pause
   names the step that is the pause after these keys, if it is counted */
#define FILE_STEPS(l) \
	{ l "_type", ":e! a." l "\r104Go", "a = b[1];", l "_pause" }, \
	{ l "_line", "\x1bgg", "jjjjjjjjjjkkkkkkkkkk", NULL }, \
	{ l "_page", "", "\4\4\25\25", NULL }, \
	{ l "_find", "", "/value_7\r", NULL }, \
	{ l "_undo", "", "ggdd:s/v/w/\ruu", NULL }
static const struct { const char *name, *before, *keys, *pause; } step[] = {
	{ "start", "", "", NULL },
	FILE_STEPS("c"), FILE_STEPS("sql"),
	{ "sql_save", "", "ggOselect a  from b\x1b:w\r", NULL },
	{ "txt_open", "", ":e! a.txt\r", NULL },
};
static int c_pipe[2], c_step, c_round = 2, c_idle;
static const char *c_key = "";
static Grid c_shown;
static uint32_t *c_px;

static int c_fds(int fds[2]) { fds[0] = c_pipe[0]; return 1; }
static void c_size(int id, int *rows, int *cols) { (void)id; *rows = ROWS; *cols = COLS; }
static int c_ready(int id) { (void)id; return 1; }
static int c_ok(void) { return 0; }
static int c_win(int id) { (void)id; return 0; }
static void c_none(int id) { (void)id; }
static void c_title(int id, const char *s) { (void)id; (void)s; }
static void c_cell(int id, int *w, int *h) { (void)id; *w = *h = 0; }

/* a counted step is done: its instructions, and the allocations of its frames */
static void done(const char *name, size_t keys)
{
	CALLGRIND_DUMP_STATS_AT(name);
	dprintf(2, "%s %zu %d\n", name, keys, c_allocs);
	c_allocs = 0;
	CALLGRIND_ZERO_STATS;
}

static void c_present(int id, const Grid *g, Grid *shown)
{
	static unsigned char dirty[ROWS];
	int w, h, base, all = !c_shown.c;
	font_cell(&w, &h, &base);
	if (all) CHECK(!grid_resize(&c_shown, g->rows, g->cols));
	backend_tty.present(id, g, shown);
	paint(c_px, COLS * w, NULL, 0, g, &c_shown, all, dirty);
	c_drawing = 0;
}

static int c_input(int *out, int *win, int n)
{
	(void)n;
	if (running) return 0;   /* a search asks for a Ctrl-C: its key is not done yet */
	if (!*c_key) {
		if (!c_idle && c_round == 2) done(step[c_step].name, c_step ? strlen(step[c_step].keys) : 1);
		if (c_idle++ < PAUSE) { c_now++; return 0; }
		c_idle = 0;
		if (c_round == 2 && step[c_step].pause) done(step[c_step].pause, 1);
		if (++c_round > 2) {
			if (++c_step == (int)(sizeof step / sizeof *step)) exit(0);
			c_round = -1;
			c_key = step[c_step].before;
		} else c_key = step[c_step].keys;
		if (c_round == 2) { c_allocs = 0; CALLGRIND_ZERO_STATS; }
		return 0;
	}
	*out = *c_key++;
	*win = 0;
	return 1;
}

static const Backend c_backend = { c_ok, NULL, c_win, c_none, c_none, c_fds, c_input, c_size, c_ready, c_present,
	NULL, NULL, NULL, c_cell, c_title };

int main(int argc, char **argv)
{
	CHECK(argc == 2 && !pipe(c_pipe) && write(c_pipe[1], "x", 1) == 1);   /* never read: input always waits */
	CHECK(dup2(open("/dev/null", O_WRONLY), 1) == 1);
	font_env();
	int w, h, base;
	CHECK(!font_open("JetBrains Mono", 16));
	font_cell(&w, &h, &base);
	c_px = calloc((size_t)(ROWS * h) * (size_t)(COLS * w), sizeof *c_px);
	CHECK(c_px);
	b = &c_backend;
	CHECK(!chdir(argv[1]));
	unsetenv("WAYLAND_DISPLAY");
	CALLGRIND_ZERO_STATS;
	return homeros_main(2, (char *[]){ argv[0], "a.c", NULL });
}
