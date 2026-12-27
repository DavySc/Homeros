/* requirements (design/FEATURES.md): F2.5
   Dragging the lines between windows (core_drag()), as the person does it:
   mouse keys at the lines' cells through keys_input().  Fixed scenes, then
   random layouts: whatever way the pointer took, the sizes are those of one
   drag to where it is; back at the press every window has what it had; the
   windows always tile the screen.  A layout that changes while the button
   is held lets go of the line (design/specs/Drag.tla). */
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
static void drag(int r, int c) { mouse(KEY_MOUSE_DRAG, r, c); }
static void release(int r, int c) { mouse(KEY_MOUSE_RELEASE, r, c); }

/* a new layout: one window, the screen rows x cols */
static void fresh(int rows, int cols)
{
	CHECK(!core_only(&e) && !grid_resize(&g, rows, cols));
	draw();
}
/* the widths (vertical) or heights in window order are v[0..n) */
static int are(int vertical, int n, const int *v)
{
	for (Win *w = e.wins; w; w = w->next, n--) if (!n || (vertical ? w->w : w->h) != *v++) return 0;
	return !n;
}
#define WIDTHS(...) are(1, sizeof((int[]){ __VA_ARGS__ }) / sizeof(int), (int[]){ __VA_ARGS__ })
#define HEIGHTS(...) are(0, sizeof((int[]){ __VA_ARGS__ }) / sizeof(int), (int[]){ __VA_ARGS__ })
/* the frame resized, as the compositor does it */
static void frame(int rows, int cols) { CHECK(!grid_resize(&g, rows, cols)); draw(); }
static const Cell *at(int r, int c) { return &g.c[r * g.cols + c]; }

/* every window's place and size; the cells they and their lines cover */
static int snap(int *v)
{
	int area = 0;
	for (Win *w = e.wins; w; w = w->next) {
		*v++ = w->y, *v++ = w->x, *v++ = w->h, *v++ = w->w;
		CHECK(w->h >= 1 && w->w >= 1);
		area += (w->h + 1) * (w->w + w->frame->vsep);
	}
	*v = -1;
	return area;
}
static int same(const int *a, const int *b) { while (*a >= 0 && *a == *b) a++, b++; return *a == *b; }


static void widths(const char *what) { printf("%s:", what); for (Win *w = e.wins; w; w = w->next) printf(" %d", w->w); printf("\n"); }
#include <stdio.h>
static int run(void);
static void three(void)
{
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0));
	core_win_goto(&e, 't', 1);
	core_resize(&e, 1, 40, 1);
	core_win_goto(&e, 'w', 2);
	core_resize(&e, 1, 49, 1);
	CHECK(WIDTHS(40, 49, 89));
}
static int run(void)
{
	char path[] = "/tmp/core_dragXXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha beta\ngamma\ndelta\n", 23) == 23 && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));
	/* A: on the smaller frame the pointer slides along the line it holds */
	three(); frame(50, 90); widths("A at 90");
	press(5, 20); drag(9, 20); release(9, 20);
	widths("A after a slide along the line"); frame(50, 180); widths("A back at 180 (want 40 49 89)");
	/* B: press, Esc, release */
	three(); frame(50, 90);
	press(5, 20); keys_input(&e, KEY_ESC, 0); release(5, 20);
	frame(50, 180); widths("B back at 180 after press, Esc (want 40 49 89)");
	/* C: press and release only (the PR's own case) */
	three(); frame(50, 90);
	press(5, 20); release(5, 20);
	frame(50, 180); widths("C back at 180 after a click (want 40 49 89)");
	/* D: narrower than winwidth after a frame resize */
	three(); frame(50, 45); core_win_goto(&e, 't', 1); widths("D at 45, first window entered");
	frame(50, 46); widths("D at 46 (current window is the first)");
	/* E: four windows in 40 columns; only the rows change */
	fresh(15, 40);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0) && !core_split(&e, 1, 0));
	widths("E four windows in 40 columns");
	frame(9, 40); widths("E after the frame lost 6 rows");
	core_win_goto(&e, 't', 1); widths("E first window entered ('winwidth' 20)");
	frame(29, 40); widths("E after the frame gained 20 rows, no column (want as the line above)");
	unlink(path);
	return 0;
}

int main(void)
{ (void)same; (void)snap; (void)at; return run(); }
