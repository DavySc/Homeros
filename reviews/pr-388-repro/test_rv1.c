/* review of PR 388: is "zoom, then a command" the same as the command alone?
   The same random commands run twice on a fresh layout, once with zooms
   between; after each command the current window and every frame's size
   are compared. */
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"

static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static void mouse(int what, int row, int col) { draw(); keys_input(&e, key_mouse(what, row, col), 0); draw(); }
static void press(int r, int c) { mouse(KEY_MOUSE_LEFT, r, c); }
static void release(int r, int c) { mouse(KEY_MOUSE_RELEASE, r, c); }
static void fresh(int rows, int cols)
{
	CHECK(!core_only(&e) && !grid_resize(&g, rows, cols));
	e.win->pane = NULL;
	core_resize(&e, 0, 0, 1);   /* the command line gives back what a size of the only window gave it */
	draw();
	CHECK(e.win->h == rows - 2);
}

enum { N = 40 };
static int rec[2][N][1 + 64 * 3];
static const char *what[N];
static void snapf(int *v)
{
	int i = 0, k = 0;
	for (Win *w = e.wins; w; w = w->next, i++) if (w == e.win) k = i;
	*v++ = k;
	int zoom = e.layout->zoom;
	for (Win *w = e.wins; w; w = w->next) {
		*v++ = w->frame->size[ROWS], *v++ = w->frame->size[COLS];
		*v++ = zoom && w == e.win ? zoom - 1 : w->frame->vsep;
	}
	*v = -1;
}
static int same(const int *a, const int *b) { while (*a >= 0 && *a == *b) a++, b++; return *a == *b; }

int main(void)
{
	char path[] = "/tmp/rv388XXXXXX";
	int fd = mkstemp(path);
	/* long lines, so the cursor can be anywhere in a window */
	char text[4000];
	int n = 0;
	for (int l = 0; l < 60; l++) { memset(text + n, 'a' + l % 26, 60); n += 60; text[n++] = '\n'; }
	CHECK(fd >= 0 && write(fd, text, (size_t)n) == n && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));

	int differ = 0, gotos = 0, gdiffer = 0, other = 0;
	for (unsigned long long seed = 1; seed <= 3000; seed++) {
		for (int pass = 0; pass < 2; pass++) {
			fresh(50, 180);
			core_goto(&e, 0, 0);
			rng = seed * 2654435761u + 1;
			for (int k = 0; k < N; k++) {
				static const char mv[] = "xrRHJKL", to[] = "wWpjkhltb";
				int z = rnd(2), op = (int)rnd(9), a = (int)rnd(1000), b = (int)rnd(1000);
				if (z && pass) core_zoom(&e);
				draw();
				switch (op) {
				case 0: case 1: core_split(&e, a % 2, b % 3 * 5); what[k] = "split"; break;
				case 2: if (e.wins->next) core_close(&e, 0); what[k] = "close"; break;
				case 3: case 4: core_win_goto(&e, to[a % 9], 1 + b % 2); what[k] = "goto"; break;
				case 5: core_win_move(&e, mv[a % 7], b % 3); what[k] = "move"; break;
				case 6: core_resize(&e, a % 2, b % 60 - 30, a / 2 % 2); what[k] = "resize"; break;
				case 7: core_equal(&e); what[k] = "equal"; break;
				default: core_goto(&e, (size_t)(a % 60), (size_t)(b % 60)); what[k] = "cursor"; break;
				}
				draw();
				snapf(rec[pass][k]);
				int nw = 0;
				for (Win *x = e.wins; x; x = x->next) nw++;
				if (nw > 10) core_only(&e);
			}
		}
		for (int k = 0; k < N; k++) {
			gotos += !strcmp(what[k], "goto");
			if (!same(rec[0][k], rec[1][k])) {
				differ++;
				if (!strcmp(what[k], "goto")) gdiffer++; else other++;
				if (differ <= 5) { for (int q = 0; q < 2; q++) { for (int *v = rec[q][k]; *v >= 0; v++) printf("%d ", *v); printf("| "); } }
				if (differ <= 5) printf("seed %llu step %d (%s): current window %d without zoom, %d with\n", seed, k, what[k], rec[0][k][0], rec[1][k][0]);
				break;   /* what follows differs for that */
			}
		}
	}
	printf("3000 sequences: %d differ first at a goto, %d at another command (%d gotos compared)\n", gdiffer, other, gotos);

	/* a fixed case: two rows of two; from the top right one, zoomed, CTRL-W j */
	for (int zoom = 0; zoom < 2; zoom++) {
		fresh(50, 180);
		core_goto(&e, 0, 0);
		CHECK(!core_split(&e, 0, 0) && !core_split(&e, 1, 0) && !core_win_goto(&e, 't', 1) && !core_split(&e, 1, 0));
		draw();   /* now in the top right window */
		int at = 0, k = 0;
		Win *tr = e.win;
		if (zoom) core_zoom(&e);
		draw();
		core_win_goto(&e, 'j', 1);
		for (Win *w = e.wins; w; w = w->next, k++) if (w == e.win) at = k;
		printf("%s: from the top right window (x %d), CTRL-W j enters window %d at x %d\n", zoom ? "zoomed" : "not zoomed", tr->x, at, e.win->x);
	}

	/* a double click on the status line of the upper of two windows, twice */
	fresh(50, 180);
	CHECK(!core_split(&e, 0, 0) && !core_win_goto(&e, 't', 1));
	draw();
	Win *top = e.win;
	int sr = top->y + top->h;
	press(sr, 30); release(sr, 30); press(sr, 30); release(sr, 30);
	printf("double click on the upper window's line: zoom %d, current is the upper %d, visual %d, line %zu\n", e.layout->zoom != 0, e.win == top, e.ks.visual, e.win->line);
	keys_input(&e, 'j', 0);   /* 500 ms would pass; the harness has no clock: a key between */
	keys_input(&e, 'k', 0);
	printf("after j k: zoom %d\n", e.layout->zoom != 0);
	if (!e.layout->zoom) core_zoom(&e);
	draw();
	press(48, 30); release(48, 30); press(48, 30); release(48, 30);
	printf("double click on the zoomed window's line: zoom %d, current is the upper %d\n", e.layout->zoom != 0, e.win == top);
	unlink(path);
	return 0;
}
