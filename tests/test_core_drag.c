/* requirements (design/FEATURES.md): F2.5
   Dragging the lines between windows (core_drag()), as the person does it:
   mouse keys at the lines' cells through keys_input().  Fixed scenes, then
   random layouts: whatever way the pointer took, the sizes are those of one
   drag to where it is; back at the press every window has what it had; the
   windows always tile the screen.  A layout that changes while the button
   is held lets go of the line (design/specs/Drag.tla). */
#include <string.h>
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

int main(void)
{
	char path[] = "/tmp/core_dragXXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha beta\ngamma\ndelta\n", 23) == 23 && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));

	/* three columns: a line pushes the next window once its neighbour is
	   down to a column, and everything comes back with the pointer */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0));
	draw();
	CHECK(WIDTHS(59, 59, 60));
	Win *cw = e.win;
	press(5, 59);
	drag(5, 69);
	CHECK(WIDTHS(69, 49, 60) && e.win == cw && !e.ks.visual);
	drag(5, 129);
	CHECK(WIDTHS(129, 1, 48));
	drag(5, 179);
	CHECK(WIDTHS(176, 1, 1));
	drag(5, 0);
	CHECK(WIDTHS(1, 117, 60));
	drag(5, 59);
	CHECK(WIDTHS(59, 59, 60));
	drag(8, 79);
	/* the line held is lavender along its whole height, the other one not */
	CHECK(at(5, 79)->face == FACE_WIN_SEPARATOR_HELD && at(47, 79)->face == FACE_WIN_SEPARATOR_HELD && at(5, 119)->face == FACE_WIN_SEPARATOR);
	release(8, 79);
	CHECK(WIDTHS(79, 39, 60) && e.win == cw && !e.drag && at(5, 79)->face == FACE_WIN_SEPARATOR);
	/* what the pointer is over: each line that moves, but not the last row's */
	CHECK(at(5, 79)->attr == ATTR_COL_LINE && at(5, 78)->attr != ATTR_COL_LINE && at(48, 20)->attr == ATTR_NONE);

	/* Esc puts the line back and nothing else; the button still down, a
	   drag and its release do nothing more */
	press(5, 79);
	drag(5, 99);
	CHECK(WIDTHS(99, 19, 60));
	keys_input(&e, KEY_ESC, 0);
	CHECK(WIDTHS(79, 39, 60) && !e.drag);
	drag(5, 120);
	release(5, 120);
	CHECK(WIDTHS(79, 39, 60) && e.win == cw && !e.ks.visual);
	/* any other key lets go where the line is, and does what it does */
	press(5, 79);
	drag(5, 89);
	keys_input(&e, 'j', 0);
	CHECK(WIDTHS(89, 29, 60) && !e.drag && e.win->line == 1);
	release(5, 89);

	/* a double click on a line makes its windows equal (the
	   first click entered the window left of it, as Neovim's does) */
	press(6, 89);
	release(6, 89);
	press(6, 89);
	CHECK(WIDTHS(60, 59, 59));
	release(6, 89);
	CHECK(!e.ks.visual);   /* the line has left the pointer */
	CHECK(WIDTHS(60, 59, 59));

	/* a window split between two quick presses puts its line under the
	   second, a double click that finds the windows even: a drag from
	   there selects text and moves no line (the review of PR 328) */
	fresh(24, 81);
	press(5, 40);
	release(5, 40);
	CHECK(!core_split(&e, 1, 0));
	draw();
	press(5, 40);
	drag(5, 46);
	CHECK(WIDTHS(40, 40) && !e.drag);
	release(5, 46);
	CHECK(WIDTHS(40, 40));

	/* the window losing the focus is no key: the line stays held.  The
	   windows inside the one squeezed keep their shares, edges rounded */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 0, 0) && !core_split(&e, 1, 0));
	draw();
	CHECK(WIDTHS(59, 120, 59, 60));
	press(5, 59);
	drag(5, 104);
	keys_input(&e, KEY_FOCUS, 0);
	CHECK(e.drag && WIDTHS(104, 75, 37, 37));
	drag(5, 100);
	release(5, 100);
	CHECK(WIDTHS(100, 79, 39, 39));

	/* status lines, among them one across two windows; the last one stays */
	fresh(50, 180);
	CHECK(!core_split(&e, 0, 0) && !core_win_goto(&e, 'k', 1) && !core_split(&e, 1, 0));
	draw();
	CHECK(HEIGHTS(23, 23, 24) && WIDTHS(89, 90, 180));
	press(23, 120);
	drag(20, 120);
	CHECK(HEIGHTS(20, 20, 27) && at(20, 5)->face == FACE_STATUS_LINE_HELD && at(20, 150)->face != FACE_STATUS_LINE && at(48, 90)->face != FACE_STATUS_LINE_HELD);
	release(20, 120);
	CHECK(HEIGHTS(20, 20, 27) && at(20, 5)->attr == ATTR_ROW_LINE && at(20, 89)->attr == ATTR_ROW_LINE && at(20, 179)->attr == ATTR_ROW_LINE);
	press(48, 5);
	drag(40, 5);
	release(40, 5);
	CHECK(HEIGHTS(20, 20, 27) && e.rows - e.layout->size[ROWS] == 1);
	/* pressed and let go, a status line still enters its window */
	press(48, 5);
	release(48, 5);
	CHECK(e.win == e.wins->next->next);

	/* the layout changes while the button is held: the line is let go of
	   and the window it was may be gone (ASan) */
	for (int how = 0; how < 6; how++) {
		static int v[64], w[64];
		fresh(50, 180);
		CHECK(!core_split(&e, 1, 0) && !core_split(&e, 0, 0) && !core_win_goto(&e, 't', 1));
		press(5, e.win->w);
		drag(5, 70);
		CHECK(e.drag);
		if (how == 0) CHECK(!core_close(&e, 0));
		else if (how == 1) CHECK(!core_split(&e, 1, 0));
		else if (how == 2) core_equal(&e);
		else if (how == 5) CHECK(!core_win_move(&e, 'x', 0));
		else if (how == 3) { CHECK(!grid_resize(&g, 40, 120)); draw(); }
		else {
			/* another frame drawn meanwhile changes nothing */
			Tab *cur = e.tab;
			CHECK(!core_tabnew(&e, NULL) && !e.drag);
			core_tab_enter(&e, cur);
			press(5, 70);   /* where a quick drag ended: no double click */
			core_draw(&e, cur->next, &g);
			CHECK(e.drag);
			core_tab_enter(&e, cur->next);
		}
		CHECK(!e.drag);
		draw();
		snap(v);
		drag(5, 30);
		release(5, 30);
		snap(w);
		CHECK(same(v, w));
	}
	CHECK(!core_tabonly(&e));

	/* random layouts and ways */
	int n = 0;
	for (int k = 0; k < 4000; k++) {
		static int was[256], to[256], now[256];
		fresh(50, 180);
		for (int i = (int)rnd(7) + 1; i--;) {
			core_split(&e, (int)rnd(2), 0);
			if (rnd(2)) core_resize(&e, (int)rnd(2), (long)rnd(30) - 15, 0);
			core_win_goto(&e, 'w', 1 + (long)rnd(2));
		}
		draw();
		int area = snap(was), full = e.layout->size[ROWS] * e.cols;
		CHECK(area == full);
		Win *w = e.wins;
		for (int i = (int)rnd(8); i-- && w->next;) w = w->next;
		int vert = (int)rnd(2), by = (int)rnd(200) - 100;
		core_drag_start(&e, w, vert, 0);
		if (!e.drag) continue;
		n++;
		core_drag(&e, by);
		CHECK(snap(to) == full);
		for (int i = 0; i < 4; i++) { core_drag(&e, (int)rnd(400) - 200); CHECK(snap(now) == full); }
		core_drag(&e, by);
		snap(now);
		CHECK(same(to, now));
		core_drag(&e, 0);
		snap(now);
		CHECK(same(was, now));
		core_drag_start(&e, w, vert, 1);
		CHECK(!e.drag);
		CHECK(snap(now) == full);
	}
	CHECK(n > 1000);
	grid_free(&g);
	core_free(&e);
	unlink(path);
	printf("test_core_drag: fixed scenes, and %d lines in random layouts\n", n);
	return 0;
}
