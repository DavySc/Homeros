/* Review of PR 357: scenes around a tool pane's kept size.  Copy to tests/,
   `make test TESTS=rv5`; prints, checks nothing. */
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
__attribute__((unused)) static void frame(int rows, int cols) { CHECK(!grid_resize(&g, rows, cols)); draw(); }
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

int main(void)
{
	char path[] = "/tmp/rv5XXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha\n", 6) == 6 && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));
	/* I: a pane below without a usual size: sized by hand, then a double click on its line */
	{
		static ToolPane res = { .how = 'j' };
		int nr = 0;
		puts("I: a pane below, 12 lines by hand, a double click on the line above it");
		fresh(50, 180);
		core_pane(&e, &nr, &res, 1); show("pane opened below, cursor in it");
		core_resize(&e, 0, 12, 1); show("12 lines by hand");
		click2(e.wins->h, 5); show("double click on the line above it");
		core_pane(&e, &nr, &res, -1); core_pane(&e, &nr, &res, 0); show("closed and opened");
		printf("  res.size %d shown %d\n", res.size, res.shown);
	}
	/* J: the explorer asked for from a narrow window */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("J: a left pane opened from the narrowest of three windows");
		fresh(50, 180);
		core_split(&e, 1, 0); core_split(&e, 1, 0);
		core_resize(&e, 1, 30, 1); show("three windows, the current one 30 columns");
		core_pane(&e, &nr, &left, 0); show("pane opened");
	}
	/* K: C-w _ in the pane itself, closed and opened: by hand, kept */
	{
		static ToolPane res = { .how = 'j' };
		int nr = 0;
		puts("K: C-w _ in the pane, closed, opened");
		fresh(50, 180);
		core_pane(&e, &nr, &res, 1);
		keys("^w_"); show("C-w _ in the pane");
		core_pane(&e, &nr, &res, -1); show("closed");
		core_pane(&e, &nr, &res, 0); show("opened");
		printf("  res.size %d shown %d\n", res.size, res.shown);
	}
	/* L: A again, then the way back: C-w = does not give the pane its size */
	{
		static ToolPane res = { .how = 'j' };
		int nr = 0;
		puts("L: after A, what brings the size back");
		fresh(50, 180);
		core_pane(&e, &nr, &res, 0);
		keys("^w_");
		core_pane(&e, &nr, &res, -1);
		core_pane(&e, &nr, &res, 0); show("pane opened again");
		keys("^w="); show("C-w =");
		click2(e.wins->h, 5); show("double click on its line");
	}
	unlink(path);
	return 0;
}
