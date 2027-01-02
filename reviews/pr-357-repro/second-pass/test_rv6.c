/* Review of PR 357: scenes around a tool pane's kept size.  Copy to tests/,
   `make test TESTS=rv6`; prints, checks nothing. */
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"

static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static void fresh(int rows, int cols) { CHECK(!core_only(&e) && !grid_resize(&g, rows, cols)); e.win->pane = NULL; draw(); }
static void frame(int rows, int cols) { CHECK(!grid_resize(&g, rows, cols)); draw(); }
static void show(const char *what)
{
	draw();
	printf("%-58s", what);
	for (Win *w = e.wins; w; w = w->next) printf(" %s%dx%d%s", w == e.win ? "[" : "", w->w, w->h, w == e.win ? "]" : "");
	printf("%s%s\n", *e.msg ? "  msg: " : "", e.msg);
	*e.msg = 0;
}
static void mouse(int what, int row, int col) { draw(); keys_input(&e, key_mouse(what, row, col), 0); draw(); }
static void click2(int r, int c) { mouse(KEY_MOUSE_LEFT, r, c); mouse(KEY_MOUSE_RELEASE, r, c); mouse(KEY_MOUSE_LEFT, r, c); mouse(KEY_MOUSE_RELEASE, r, c); }
static void keys(const char *s) { for (; *s; s++) { draw(); keys_input(&e, *s == '^' ? (*++s & 31) : (unsigned char)*s, 0); } draw(); }

static void click(int r, int c) { mouse(KEY_MOUSE_LEFT, r, c); mouse(KEY_MOUSE_RELEASE, r, c); }
int main(void)
{
	char path[] = "/tmp/rv6XXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha\n", 6) == 6 && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));
	(void)click2;
	/* M: a pane squeezed by C-w | elsewhere, then single clicks on lines, no drag */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("M: squeezed by C-w |, then clicks without a drag on its status line, its separator, the next status line");
		fresh(50, 180);
		core_split(&e, 1, 0);
		core_pane(&e, &nr, &left, 0);
		keys("^w|"); show("C-w | in a text window");
		click(48, 0); show("click on the pane's status line"); printf("  left.size %d\n", left.size);
		click(5, 1); show("click on its separator"); printf("  left.size %d\n", left.size);
		click(48, 2); show("click on the next window's status line"); printf("  left.size %d\n", left.size);
		click(48, 100); show("click on the wide window's status line"); printf("  left.size %d\n", left.size);
	}
	/* N: results below; the line above them pressed, the other window entered by the click */
	{
		static ToolPane res = { .how = 'j' };
		int nr = 0;
		puts("N: results squeezed by C-w _, then a click on the query's status line (their line), no drag");
		fresh(50, 180);
		core_pane(&e, &nr, &res, 0);
		keys("^w_"); show("C-w _ in the query");
		click(46, 5); show("click on the line between"); printf("  res.size %d\n", res.size);
		click(48, 5); show("click on the results' status line"); printf("  res.size %d\n", res.size);
		core_win_goto(&e, 't', 1); show("back in the query"); printf("  res.size %d\n", res.size);
	}
	/* O: a drag of the line, a key while held */
	{
		static ToolPane res = { .how = 'j' };
		int nr = 0;
		puts("O: the line above the results dragged 5 up, then j typed while held; then closed and opened");
		fresh(50, 180);
		core_pane(&e, &nr, &res, 0); show("opened");
		mouse(KEY_MOUSE_LEFT, 23, 5); mouse(KEY_MOUSE_DRAG, 18, 5); show("dragged, held");
		keys("j"); show("j"); printf("  res.size %d\n", res.size);
		mouse(KEY_MOUSE_RELEASE, 18, 5);
		core_pane(&e, &nr, &res, -1); core_pane(&e, &nr, &res, 0); show("closed and opened"); printf("  res.size %d\n", res.size);
	}
	/* P: the frame shrunk (fitted), the pane's line dragged there, frame back */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("P: frame at 70 columns, the pane's line dragged 5 right and let go, frame back, closed, opened");
		fresh(50, 180);
		core_split(&e, 1, 0);
		core_pane(&e, &nr, &left, 0);
		frame(50, 70); show("frame 70");
		mouse(KEY_MOUSE_LEFT, 5, 29); mouse(KEY_MOUSE_DRAG, 5, 34); mouse(KEY_MOUSE_RELEASE, 5, 34); show("dragged"); printf("  left.size %d\n", left.size);
		frame(50, 180); show("frame 180");
		core_pane(&e, &nr, &left, -1); core_pane(&e, &nr, &left, 0); show("closed and opened");
	}
	unlink(path);
	return 0;
}
