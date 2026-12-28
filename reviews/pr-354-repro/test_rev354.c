/* review probe for PR 354: prints the view after each step */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "../src/core/core_int.h"
static Editor e; static Grid g; static char file[64];
static void frame(void) { core_update(&e); core_draw(&e, NULL, &g); }
static void show(const char *tag)
{
	printf("%-12s skipcol=%-3zu top=%zu line=%zu col=%zu cur=(%d,%d) |", tag, e.win->skipcol, e.win->top, e.win->line, e.win->col, g.crow, g.ccol);
	for (int r = e.win->y; r < e.win->y + e.win->h; r++) {
		for (int c = 0; c < g.cols; c++) { const Cell *x = &g.c[r * g.cols + c]; if (x->len && x->len <= 4) printf("%.*s", x->len, x->ch); else if (x->len) printf("?"); }
		printf("/");
	}
	printf("\n");
}
static void step(const char *tag, int key) { if (key) keys_feed(&e, key, 0); frame(); show(tag); }
static void open_text(const char *text, int rows, int cols)
{
	strcpy(file, "/tmp/rev354XXXXXX.txt");
	int fd = mkstemps(file, 4);
	CHECK(fd >= 0 && write(fd, text, strlen(text)) == (ssize_t)strlen(text) && !close(fd));
	CHECK(!core_open(&e, file) && !grid_resize(&g, rows, cols));
	layout_resize(&e, rows, cols);
	core_set_wrap(&e, 1);
	frame();
}
static void close_text(void) { core_free(&e); grid_free(&g); unlink(file); }
static void fillline(char *b, int n, const char *tail) { for (int i = 0; i < n; i++) b[i] = (char)('a' + i % 26); strcpy(b + n, tail); }
int main(void)
{
	char t[2048];
	const char *which = getenv("CASE"); int c = which ? atoi(which) : 0;
	for (int rows = 4; rows <= 6; rows++) {
		if (c == 1) {   /* the PR's state, with a line below */
			open_text("", rows, 20); int h = e.win->h, w1 = e.win->w - win_numw(e.win);
			printf("-- rows %d: h=%d w1=%d numw=%d\n", rows, h, w1, win_numw(e.win));
			fillline(t, w1 * h, "\nsecond line\nthird\n"); core_edit(&e, 0, 0, t, strlen(t));
			frame(); show("open");
			step("A", 'A'); step("frame", 0); step("frame", 0); step("y", 'y'); step("BS", KEY_BS); step("frame", 0); step("frame", 0);
			step("y", 'y'); step("BS", KEY_BS); step("Esc", KEY_ESC); step("frame", 0);
			step("A", 'A'); step("Esc", KEY_ESC); step("j", 'j'); step("k", 'k'); step("A", 'A'); step("Esc", KEY_ESC);
			close_text();
		}
		if (c == 2) {   /* a longer line cut back to exactly the window by Ctrl-U / Ctrl-W, the cursor past the end */
			open_text("", rows, 20); int h = e.win->h, w1 = e.win->w - win_numw(e.win);
			printf("-- rows %d: h=%d w1=%d\n", rows, h, w1);
			fillline(t, w1 * h, ""); memset(t + w1 * h - 1, 0, 1); t[w1 * h - 1] = ' ';   /* ends in a space */
			char tail[400]; memset(tail, 'z', sizeof tail); tail[w1 * 5 + 3] = 0;
			strcat(t, tail); strcat(t, "\nsecond line\n"); core_edit(&e, 0, 0, t, strlen(t));
			frame(); show("open");
			step("A", 'A'); step("frame", 0); step("C-w", 23); step("frame", 0); step("frame", 0); step("y", 'y'); step("BS", KEY_BS); step("frame", 0);
			step("Esc", KEY_ESC);
			close_text();
		}
		if (c == 3) {   /* the window grows under a skipped view */
			open_text("", rows, 20); int h = e.win->h, w1 = e.win->w - win_numw(e.win);
			printf("-- rows %d: h=%d w1=%d\n", rows, h, w1);
			fillline(t, w1 * (h + 2), "\nsecond line\n"); core_edit(&e, 0, 0, t, strlen(t));
			step("A", 'A'); step("frame", 0);
			CHECK(!grid_resize(&g, rows + 2, 20)); layout_resize(&e, rows + 2, 20);
			step("taller", 0); step("frame", 0); step("frame", 0);
			CHECK(!grid_resize(&g, rows + 4, 20)); layout_resize(&e, rows + 4, 20);
			step("taller", 0); step("frame", 0);
			CHECK(!grid_resize(&g, rows + 2, 20)); layout_resize(&e, rows + 2, 20);
			step("back", 0); step("frame", 0);
			step("Esc", KEY_ESC);
			close_text();
		}
		if (c == 4) {   /* narrower: the line no longer fills exactly */
			open_text("", rows, 20); int h = e.win->h, w1 = e.win->w - win_numw(e.win);
			printf("-- rows %d: h=%d w1=%d\n", rows, h, w1);
			fillline(t, w1 * h, "\nsecond line\n"); core_edit(&e, 0, 0, t, strlen(t));
			step("A", 'A'); step("frame", 0);
			CHECK(!grid_resize(&g, rows, 30)); layout_resize(&e, rows, 30);
			step("wider", 0); step("frame", 0);
			CHECK(!grid_resize(&g, rows, 20)); layout_resize(&e, rows, 20);
			step("back", 0); step("frame", 0); step("frame", 0);
			step("Esc", KEY_ESC);
			close_text();
		}
		if (c == 5) {   /* two rows more than the window, cut back to exactly the window by Ctrl-W */
			open_text("", rows, 20); int h = e.win->h, w1 = e.win->w - win_numw(e.win);
			printf("-- rows %d: h=%d w1=%d\n", rows, h, w1);
			fillline(t, w1 * h, ""); t[w1 * h - 1] = ' ';
			char tail[400]; memset(tail, 'z', sizeof tail); tail[w1 * 2 - 2] = 0;
			strcat(t, tail); strcat(t, "\nsecond line\nthird\n"); core_edit(&e, 0, 0, t, strlen(t));
			frame(); show("open");
			step("A", 'A'); step("frame", 0); step("C-w", 23); step("frame", 0); step("frame", 0); step("y", 'y'); step("BS", KEY_BS); step("frame", 0);
			step("Esc", KEY_ESC);
			close_text();
		}
	}
	printf("test_rev354: done\n");
	return 0;
}
