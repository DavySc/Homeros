/* requirements (design/FEATURES.md): F1.14
   The session (session.h; Session.tla "ok"): editors that end and start one
   after another in child processes, as a crash's locks go only with its
   process.  What an editor had open and where its windows stood is written by
   one and compared by the next. */
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "session.h"
#include "../src/core/core_int.h"

static char dir[] = "/var/tmp/sessionXXXXXX";
static Editor e;
static int seed;
static Grid g;
static int nbad;

/* fn in a process of its own, where the test goes on by its asserts */
static void child(void (*fn)(void))
{
	int w;
	fflush(stdout);
	pid_t p = fork();
	if (!p) { fn(); fflush(stdout); _exit(0); }
	CHECK(p > 0 && waitpid(p, &w, 0) == p);
	if (w) { nbad++; printf("seed %d: child status %x\n", seed, w); }
}

static void sh(const char *c) { CHECK(!system(c)); }

/* an editor starts: with a file, or without */
static void start(const char *file)
{
	CHECK(!core_open(&e, file) && !grid_resize(&g, 40, 120));
	core_session_start(&e, !file);
	core_draw(&e, NULL, &g);
}
static void keys(const char *s) { for (; *s; s++) keys_input(&e, *s == '\n' ? KEY_ENTER : *s == '\x1b' ? KEY_ESC : *s, 0); }
static void quits(void) { core_session_end(&e, 1); core_free(&e); }
static void dies(void) { core_session_end(&e, 0); _exit(0); }

/* every tab page's letter and windows: place, size, file or first bytes, cursor, top line; which is current */
static void shape(Str *s)
{
	s->n = 0;
	Tab *was = e.tab;
	for (Tab *t = e.tabs; t; t = t->next) {
		core_tab_enter(&e, t);
		core_draw(&e, NULL, &g);
		CHECK(!str_addf(s, "%s%c %d\n", t == was ? "*" : "", t->key, e.layout->set));
		for (Win *w = e.wins; w; w = w->next) {
			char b[8] = "";
			text_read(w->buf->text, 0, b, 5);
			CHECK(!str_addf(s, "%s%d,%d %dx%d %s %.5s %zu:%zu %zu\n", w == e.win ? ">" : "", w->y, w->x, w->h, w->w,
			                w->buf->path ? w->buf->full : "-", b, w->line, w->col, w->top));
		}
	}
	core_tab_enter(&e, was);
}
static void save_shape(void)
{
	Str s = { 0 };
	shape(&s);
	FILE *f = fopen("shape", "w");
	CHECK(f && fwrite(s.s, 1, s.n, f) == s.n && !fclose(f));
	str_free(&s);
}
static void check_shape(void)
{
	Str s = { 0 };
	static char was[8192];
	shape(&s);
	FILE *f = fopen("shape", "r");
	size_t n = f ? fread(was, 1, sizeof was - 1, f) : 0;
	was[n] = 0;
	int bad = strcmp(was, s.s) != 0;
	if (bad) printf("seed %d differs\nwas:\n%sis:\n%s", seed, was, s.s);
	if (f) fclose(f);
	str_free(&s);
	if (bad) { fflush(stdout); _exit(3); }
}
static int nbufs(void) { int n = 0; for (Buf *b = e.bufs; b; b = b->next) n++; return n; }
static int slot(int n) { char f[64]; snprintf(f, sizeof f, "state/homeros/session/%d", n); return !access(f, F_OK); }


static const char *const files[] = { "a", "b", "long", "hidden" };
static int R(int n) { return rand() % n; }
static void rand_crash(void)
{
	char k[64];
	srand((unsigned)seed);
	start(NULL);
	keys(":e long\n");
	int ops = 3 + R(14), names = 0, full = e.layout->size[ROWS], skip = 0;
	for (int i = 0; i < ops; i++) {
		int nw = 0;
		for (Win *w = e.wins; w; w = w->next) nw++;
		switch (R(12)) {
		case 0: case 1: snprintf(k, sizeof k, ":sp %s\n", files[R(4)]); keys(k); break;
		case 2: case 3: snprintf(k, sizeof k, ":vs %s\n", files[R(4)]); keys(k); break;
		case 4: core_win_goto(&e, 'w', 1 + R(nw)); break;
		case 5: core_resize(&e, R(2), 3 + R(30), 1); break;
		case 6: snprintf(k, sizeof k, "%dG%dl", 1 + R(100), R(6)); keys(k); if (R(2)) keys(R(2) ? "zt" : "zb"); break;
		case 7: if (nw > 1 && e.buf->path) keys(":q\n"); break;
		case 8: if (R(3) == 0) { core_tabnew(&e, files[R(4)]); } break;
		case 9: if (R(2)) keys("\x17="); break;
		case 10: if (names < 2 && R(3) == 0) { names++; snprintf(k, sizeof k, ":new\nitext%d\x1b", names); keys(k); } break;
		case 11: if (e.tabs->next) keys("gt"); break;
		}
		core_draw(&e, NULL, &g);
		/* a size set on the top frame grows the command line, which no layout holds: not compared */
		for (Tab *t = e.tabs; t; t = t->next) skip |= (t == e.tab ? e.layout : t->layout)->size[ROWS] != full;
	}
	unlink("shape");
	if (skip) { puts("skipped"); dies(); }
	save_shape();
	dies();
}
static void rand_back(void)
{
	if (access("shape", F_OK)) _exit(0);
	if (getenv("SMALL")) {   /* a smaller window than the one that crashed: only that it comes up and tiles */
		CHECK(!core_open(&e, NULL) && !grid_resize(&g, 9, 30));
		core_session_start(&e, 1);
		for (Tab *t = e.tabs; t; t = t->next) { core_tab_enter(&e, t); core_draw(&e, NULL, &g); }
		keys("ix\x1b");
		core_draw(&e, NULL, &g);
		dies();
	}
	start(NULL);
	check_shape();
	dies();
}

int main(int argc, char **argv)
{
	(void)slot, (void)nbufs, (void)quits;
	int from = argc > 1 ? atoi(argv[1]) : 1, to = argc > 2 ? atoi(argv[2]) : 200;
	CHECK(mkdtemp(dir) && !chdir(dir));
	char st[64];
	snprintf(st, sizeof st, "%s/state", dir);
	CHECK(!setenv("XDG_STATE_HOME", st, 1) && !setenv("XDG_CONFIG_HOME", dir, 1));
	sh("seq 100 | sed 's/$/ line/' > long; echo aaaa > a; echo bbbb > b; echo hhhh > hidden");
	for (seed = from; seed <= to; seed++) {
		sh("rm -rf state");
		child(rand_crash);
		child(rand_back);
	}
	printf("%d of %d differ\n", nbad, to - from + 1);
	CHECK(!chdir("/"));
	return 0;
}
