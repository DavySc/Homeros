/* Review of PR 357: scenes around a tool pane's kept size.  Copy to tests/,
   `make test TESTS=rv4`; prints, checks nothing. */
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
static void keys(const char *s) { for (; *s; s++) { draw(); keys_input(&e, *s == '^' ? (*++s & 31) : (unsigned char)*s, 0); } draw(); }

int main(void)
{
	char path[] = "/tmp/rv4XXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha\n", 6) == 6 && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));

	/* A: results below a query; the query zoomed with C-w _; SPC r twice */
	{
		static ToolPane res = { .how = 'j' };
		int nr = 0;
		puts("A: C-w _ in the window above a pane, then the pane closed and opened");
		fresh(50, 180);
		core_pane(&e, &nr, &res, 0); show("pane opened below");
		keys("^w_"); show("C-w _ in the query");
		core_pane(&e, &nr, &res, -1); show("pane closed");
		keys("^w="); show("C-w =");
		core_pane(&e, &nr, &res, 0); show("pane opened again");
		printf("  res.size %d shown %d\n", res.size, res.shown);
	}
	/* B: the explorer at the left; C-w | in a text window; closed, opened */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("B: C-w | in a window beside a left pane, then the pane closed and opened");
		fresh(50, 180);
		core_split(&e, 1, 0);
		core_pane(&e, &nr, &left, 0); show("pane opened");
		keys("^w|"); show("C-w | in a text window");
		core_pane(&e, &nr, &left, -1); show("pane closed");
		keys("^w="); show("C-w =");
		core_pane(&e, &nr, &left, 0); show("pane opened again");
		printf("  left.size %d shown %d\n", left.size, left.shown);
	}
	/* C: squeezed by the frame, another window sized by hand there, the
	   pane closed there, the frame back, the pane opened */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("C: frame shrunk, a text window sized by hand, the pane closed, frame back, opened");
		fresh(50, 180);
		core_split(&e, 1, 0);
		core_pane(&e, &nr, &left, 0); show("pane opened");
		frame(50, 70); show("frame 70 columns");
		keys("^w>"); show("C-w > in a text window");
		core_pane(&e, &nr, &left, -1); show("pane closed");
		frame(50, 180); show("frame 180 columns");
		core_pane(&e, &nr, &left, 0); show("pane opened again");
		printf("  left.size %d shown %d\n", left.size, left.shown);
	}
	/* D: opened in a small frame, the frame grows */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("D: opened in 60 columns, the frame grows to 180");
		fresh(50, 60);
		core_pane(&e, &nr, &left, 0); show("pane opened");
		frame(50, 180); show("frame 180 columns");
		core_pane(&e, &nr, &left, -1);
		core_pane(&e, &nr, &left, 0); show("closed and opened");
		printf("  left.size %d shown %d\n", left.size, left.shown);
	}
	/* E: the window above the pane closed: the pane has the column; then split above again */
	{
		static ToolPane res = { .how = 'j' };
		int nr = 0;
		puts("E: the only window above a pane closed, then a split, then closed and opened");
		fresh(50, 180);
		core_split(&e, 1, 0);
		core_pane(&e, &nr, &res, 0); show("pane opened below the right window");
		core_close(&e, 0); show("the window above it closed");
		core_win_goto(&e, 'b', 1); show("in the pane");
		core_split(&e, 0, 0); show("split of the pane");
		core_win_goto(&e, 'b', 1);
		core_close(&e, 0); show("pane closed");
		core_pane(&e, &nr, &res, 0); show("pane opened again");
		printf("  res.size %d shown %d\n", res.size, res.shown);
	}
	/* F: a pane from a pane (Cell value from results), closed */
	{
		static ToolPane res = { .how = 'j' }, cell = { .how = 'j' };
		int nr = 0, n2 = 0;
		puts("F: a pane opened from a pane, closed, and again");
		fresh(50, 180);
		core_pane(&e, &nr, &res, 1); show("results, cursor in it");
		core_pane(&e, &n2, &cell, 1); show("cell value from it");
		core_close(&e, 0); show("cell value closed");
		core_pane(&e, &n2, &cell, 1); show("cell value again");
		core_close(&e, 0); show("closed");
		core_pane(&e, &nr, &res, -1); show("results closed");
		printf("  res.size %d shown %d cell.size %d shown %d\n", res.size, res.shown, cell.size, cell.shown);
	}
	/* G: pane's window given another buffer, the pane asked for again */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("G: :enew in the pane's window, then the pane asked for");
		fresh(50, 180);
		core_pane(&e, &nr, &left, 1); show("pane, cursor in it");
		keys(":enew\r"); show(":enew in it");
		core_win_goto(&e, 'b', 1);
		core_pane(&e, &nr, &left, 0); show("pane asked for again");
	}
	/* H: a tab page copied from a pane (SPC 5 2) */
	{
		static ToolPane left = { .how = 'H', .usual = 40 };
		int nr = 0;
		puts("H: pane closed when it is the last but one, C-w o in pane");
		fresh(50, 180);
		core_pane(&e, &nr, &left, 1); show("pane, cursor in it");
		keys("^wo"); show("C-w o in the pane");
		printf("  pane? %d\n", e.win->pane != NULL);
		core_split(&e, 1, 0); show("split");
		core_split(&e, 1, 0); show("split");
		printf("  left.size %d shown %d\n", left.size, left.shown);
	}
	unlink(path);
	return 0;
}
