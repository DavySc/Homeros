/* PR 328 review: random presses, drags and releases on the lines between
   windows, mixed with layout changes made from the loop (the core calls)
   and typed (keys_input).  After every step the windows must tile the
   screen; ASan and UBSan watch the rest.  Args: seed [steps] [verbose] */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"
static Editor e;
static Grid g;
static int verbose;
static void draw(void) { core_draw(&e, NULL, &g); }
static int tiles(void)
{
	int area = 0;
	for (Win *w = e.wins; w; w = w->next) {
		if (w->h < 1 || w->w < 1) return 0;
		area += (w->h + 1) * (w->w + w->frame->vsep);
	}
	return area == e.layout->size[ROWS] * e.cols && e.layout->size[COLS] == e.cols;
}
static void show(void) { for (Win *w = e.wins; w; w = w->next) printf(" %dx%d@%d,%d", w->h, w->w, w->y, w->x); printf("  drag %d\n", !!e.drag); fflush(stdout); }
int main(int argc, char **argv)
{
	char path[] = "/tmp/rv2XXXXXX";
	int fd = mkstemp(path);
	unsigned seed = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
	int steps = argc > 2 ? atoi(argv[2]) : 20000;
	verbose = argc > 3;
	rng = seed * 2654435761u + 1;
	CHECK(fd >= 0 && write(fd, "alpha beta\ngamma\ndelta\n", 23) == 23 && !close(fd));
	CHECK(!grid_resize(&g, 24, 80) && !core_open(&e, path));
	draw();
	int pr = 0, pc = 0, bad = 0;
	for (int i = 0; i < steps && !bad; i++) {
		int op = (int)rnd(20), n = 0;
		if (getenv("RV_SKIP") && strchr(getenv("RV_SKIP"), "abcdefghijklmnopqrst"[op])) continue;   /* ops to leave out, a = 0 */
		for (Win *w = e.wins; w; w = w->next) n++;
		Win *w = e.wins;
		for (int k = (int)rnd((unsigned)n); k--;) w = w->next;
		if (verbose) printf("%d: op %d", i, op);
		switch (op) {
		case 0: case 1: case 2:   /* press on a line of w, or where the last press was */
			if (rnd(3)) { if (rnd(2)) pr = w->y + (int)rnd((unsigned)w->h), pc = w->x + w->w; else pr = w->y + w->h, pc = w->x + (int)rnd((unsigned)w->w); }
			if (pr < g.rows && pc < g.cols) { draw(); keys_input(&e, key_mouse(KEY_MOUSE_LEFT, pr, pc), 0); }
			break;
		case 3: case 4: case 5: case 6: { int r = rnd(2) ? pr : (int)rnd((unsigned)g.rows), c = rnd(2) ? pc : (int)rnd((unsigned)g.cols);
			draw(); keys_input(&e, key_mouse(KEY_MOUSE_DRAG, r, c), 0); break; }
		case 7: case 8: draw(); keys_input(&e, key_mouse(KEY_MOUSE_RELEASE, rnd(2) ? pr : (int)rnd((unsigned)g.rows), rnd(2) ? pc : (int)rnd((unsigned)g.cols)), 0); break;
		case 9: if (n < 8) core_split(&e, (int)rnd(2), 0); break;
		case 10: core_close(&e, 1); break;
		case 11: core_win_goto(&e, 'w', 1 + (long)rnd(3)); break;
		case 12: core_win_move(&e, "xrRHJKL"[rnd(7)], 0); break;
		case 13: core_resize(&e, (int)rnd(2), (long)rnd(9) - 4, 0); break;
		case 14: CHECK(!grid_resize(&g, 20 + (int)rnd(8), 76 + (int)rnd(8))); break;
		case 15: keys_input(&e, 23, 0); keys_input(&e, "svxrRHJKLc=+-<>wo"[rnd(17)], 0); break;
		case 16: keys_input(&e, KEY_ESC, 0); break;
		case 17: core_equal(&e); break;
		case 18: if (rnd(8) == 0) core_only(&e); break;
		case 19: if (rnd(4) == 0) usleep(1000); keys_input(&e, "jkhl"[rnd(4)], 0); break;
		}
		draw();
		if (verbose) show();
		if (!tiles()) { printf("seed %u step %d (op %d): the windows do not tile the screen:", seed, i, op); show(); bad = 1; }
	}
	grid_free(&g);
	core_free(&e);
	unlink(path);
	if (!bad) printf("seed %u: %d steps, tiled after each\n", seed, steps);
	return bad;
}
