/* review of PR 405: random moves through the mouse, mixed with keys and layout commands */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"
static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static void mouse(int what, int row, int col) { draw(); keys_input(&e, key_mouse(what, row, col), 0); draw(); }
static ToolPane left = { .how = 'H', .usual = 40 }, below = { .how = 'j' };
static int tiles(void)
{
	int area = 0, nw = 0;
	for (Win *w = e.wins; w; w = w->next, nw++) {
		if (w->h < 1 || w->w < 1) return 0;
		area += (w->h + 1) * (w->w + w->frame->vsep);
	}
	return e.layout->zoom || area == e.layout->size[0] * e.layout->size[1];
}
int main(int argc, char **argv)
{
	unsigned long long s = rng = argc > 1 ? strtoull(argv[1], 0, 10) : 1;
	int steps = argc > 2 ? atoi(argv[2]) : 20000;
	char path[] = "/tmp/rv3XXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha beta\ngamma\ndelta\nlong long long long long long long long long long long long\n", 83) == 83 && !close(fd));
	int rows = 40, cols = 120, moved = 0, names = 0, trunc = 0;
	CHECK(!grid_resize(&g, rows, cols) && !core_open(&e, path));
	draw();
	int what = 0, dropped = 0;
	for (int k = 0; k < steps; k++) {
		int nw = 0;
		dropped = 0;
		for (Win *w = e.wins; w; w = w->next) nw++;
		what = (int)rnd(16);
		/* the commands below are called past the keys, which would end Visual mode first */
		if (what < 10 && what != 5 && e.ks.visual) keys_input(&e, KEY_ESC, 0);
		switch (what) {
#define T(...) do { if (getenv("RV_TRACE")) printf(__VA_ARGS__); } while (0)
		case 0: case 1: { int v = (int)rnd(2); T("%d split vertical=%d\n", k, v); core_split(&e, v, 0); break; }
		case 2: if (nw > 1 && !rnd(3)) { T("%d close\n", k); core_close(&e, 0); } break;
		case 3: { static int nrs[2]; int l = (int)rnd(2), go = (int)rnd(2); T("%d pane %s go=%d\n", k, l ? "left" : "below", go); core_pane(&e, &nrs[l], l ? &left : &below, go); break; }
		case 4: { int c = "wWpjkhltb"[rnd(9)]; T("%d goto %c\n", k, c); core_win_goto(&e, c, 0); break; }
		case 5: { static const char *const ks[] = { "v", "\x1b", "i", "ix\x1b", "l", "j", "V", "\x16", ":", "\x17m", "u", "yy", "p" };
			const char *q = ks[rnd(13)]; T("%d keys %d\n", k, (int)(q[0]));
			for (const char *p = q; *p; p++) keys_input(&e, (unsigned char)*p, 0);
			break; }
		case 6: rows = 30 + (int)rnd(30); cols = 100 + (int)rnd(100); T("%d resize %d %d\n", k, rows, cols); CHECK(!grid_resize(&g, rows, cols)); break;
		case 7: if (!rnd(6)) { T("%d only\n", k); core_only(&e); } break;
		case 8: T("%d tabnew\n", k); core_tabnew(&e, NULL); if (rnd(2)) core_tab_enter(&e, e.tabs); break;
		case 9: if (e.tabs->next) core_tabclose(&e, e.tabs->next); break;
		default: {
			/* a press on a random window's name (or near it), drags anywhere, sometimes a key or command while held, a release */
			draw();
			Win *w = e.wins;
			for (unsigned i = rnd((unsigned)nw); i; i--) w = w->next;
			int pr = w->y + w->h < rows ? w->y + w->h : rows - 1, pc = w->x + (w->namew && rnd(8) ? w->name + (int)rnd((unsigned)w->namew) : (int)rnd((unsigned)w->w));
			/* the cells with ATTR_NAME on this row of this window are name..name+namew, and show the buffer's name */
			for (int c = 0; c < w->w && !e.layout->zoom && pr < g.rows && w->x + c < g.cols; c++) {
				int is = g.c[pr * g.cols + w->x + c].attr == ATTR_NAME, in = c >= w->name && c < w->name + w->namew;
				if (is != in) { printf("seed %llu step %d: ATTR_NAME at col %d is %d, name %d+%d\n", (unsigned long long)s, k, c, is, w->name, w->namew); return 1; }
			}
			if (w->namew) names++;
			Win *first = e.wins, *held;
			int lay[64], *v = lay, lay2[64];
			for (Win *x = e.wins; x && v < lay + 60; x = x->next) *v++ = x->y, *v++ = x->x, *v++ = x->h, *v++ = x->w;
			if (e.ks.pending) keys_input(&e, KEY_ESC, 0);
			int m0 = e.mode, p0 = e.ks.pending, v0 = e.ks.visual, z0 = e.layout->zoom;
			mouse(KEY_MOUSE_LEFT, pr, pc);
			if (argc > 3) e.carry = NULL;   /* control: nothing is ever held by its name */
			held = e.carry;
			for (unsigned i = rnd(4); i; i--) mouse(KEY_MOUSE_DRAG, (int)rnd((unsigned)rows), (int)rnd((unsigned)cols));
			int esc = 0;
			if (!rnd(6)) keys_input(&e, (esc = (int)rnd(2)) ? KEY_ESC : 'j', 0);
			if (!rnd(10)) core_split(&e, 1, 0);
			if (!rnd(3)) mouse(KEY_MOUSE_DRAG, (int)rnd((unsigned)rows), (int)rnd((unsigned)cols));
			int was = e.onto != NULL;
			mouse(KEY_MOUSE_RELEASE, (int)rnd((unsigned)rows), (int)rnd((unsigned)cols));
			if (e.carry || e.onto || e.drag) { printf("seed %llu step %d: still held after release: carry=%d onto=%d drag=%d mode=%d pending=%d visual=%d held-at-press=%d esc=%d\n", (unsigned long long)s, k, e.carry != NULL, e.onto != NULL, e.drag != NULL, e.mode, e.ks.pending, e.ks.visual, held != NULL, esc); printf("at press: mode=%d pending=%d visual=%d zoom=%d\n", m0, p0, v0, z0); return 1; }
			v = lay2;
			for (Win *x = e.wins; x && v < lay2 + 60; x = x->next) *v++ = x->y, *v++ = x->x, *v++ = x->h, *v++ = x->w;
			moved += was; dropped = was;
			if (was) { int i = 0, j = 0, n = 0; for (Win *x = e.wins; x; x = x->next, n++) { if (x == held) i = n; } (void)j; T("%d DROP: the window held is now number %d, dock was lit\n", k, i); }
			(void)first; (void)held; (void)esc; (void)trunc;
		}
		}
		draw();
		if (getenv("RV_TRACE")) { for (Win *w = e.wins; w; w = w->next) printf("    %s y=%d x=%d h=%d w=%d pane=%s\n", w == e.win ? ">" : " ", w->y, w->x, w->h, w->w, w->pane == &left ? "left" : w->pane ? "below" : "-"); }
		if (!tiles()) { printf("seed %llu step %d: the windows do not tile the screen: step kind %d, a drop %d, screen %dx%d layout %dx%d top %d cmdheight rows-size %d\n", (unsigned long long)s, k, what, dropped, rows, cols, e.layout->size[0], e.layout->size[1], e.layout->top, e.rows - e.layout->size[0]);
			for (Win *w = e.wins; w; w = w->next) printf("  y=%d x=%d h=%d w=%d vsep=%d pane=%d\n", w->y, w->x, w->h, w->w, w->frame->vsep, w->pane != NULL);
			return 1; }
		nw = 0;
		for (Win *w = e.wins; w; w = w->next) nw++;
		if (nw > 5) core_only(&e);
		while (e.tabs->next && e.tabs->next->next) core_tabclose(&e, e.tabs->next);
		if (e.mode == MODE_CMDLINE || e.mode == MODE_INSERT) keys_input(&e, KEY_ESC, 0);
	}
	printf("ok: %d steps, %d presses on a name that can move, %d releases with a place lit\n", steps, names, moved);
	return 0;
}
