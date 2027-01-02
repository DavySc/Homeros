/* requirements (design/FEATURES.md): F1.10 F2.5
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
	e.win->pane = NULL;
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
	CHECK(HEIGHTS(20, 20, 27) && at(20, 40)->attr == ATTR_ROW_LINE && at(20, 89)->attr == ATTR_ROW_LINE && at(20, 179)->attr == ATTR_ROW_LINE);
	press(48, 5);
	drag(40, 5);
	release(40, 5);
	CHECK(HEIGHTS(20, 20, 27) && e.rows - e.layout->size[ROWS] == 1);
	/* pressed and let go, a status line still enters its window */
	press(48, 5);
	release(48, 5);
	CHECK(e.win == e.wins->next->next);

	/* until a size is set by hand, splits stay even */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0) && !core_split(&e, 1, 0) && WIDTHS(44, 44, 44, 45));
	CHECK(!core_close(&e, 0) && WIDTHS(59, 59, 60));
	/* then a split and a close touch only their neighbour ('noequalalways'),
	   and the frame's size changes every window's in proportion, back to
	   the column with the frame's old size */
	core_win_goto(&e, 't', 1);
	core_resize(&e, 1, 40, 1);
	core_win_goto(&e, 'w', 2);
	core_resize(&e, 1, 49, 1);
	CHECK(WIDTHS(40, 49, 89) && !core_win_goto(&e, 'b', 1) && !core_split(&e, 1, 0));
	CHECK(WIDTHS(40, 49, 44, 44) && !core_close(&e, 0) && WIDTHS(40, 49, 89));
	frame(50, 90);
	CHECK(WIDTHS(20, 24, 44));   /* edges at 20.5, 45.5 and 90 */
	frame(50, 7);
	CHECK(WIDTHS(1, 1, 3));
	frame(3, 2);
	frame(50, 180);
	CHECK(WIDTHS(40, 49, 89) && e.rows - e.layout->size[ROWS] == 1);
	/* on the smaller frame, clicking a line and entering a window too
	   narrow for the cursor ('winwidth') set no size; a drag does */
	frame(50, 45);
	press(5, e.wins->w);
	CHECK(e.drag);
	release(5, e.wins->w);
	core_win_goto(&e, 't', 1);
	CHECK(e.win->w == 20);
	frame(50, 180);
	CHECK(WIDTHS(40, 49, 89));
	/* nor does a line held still, or slid along, or put back by Esc */
	frame(50, 90);
	press(5, 20);
	drag(9, 20);
	release(9, 20);
	press(5, 20);
	keys_input(&e, KEY_ESC, 0);
	release(5, 20);
	frame(50, 180);
	CHECK(WIDTHS(40, 49, 89));
	/* the room given on entering is there after the next resize too, also
	   where only the rows change, and goes with the frame's old size */
	frame(50, 45);
	core_win_goto(&e, 't', 1);
	CHECK(WIDTHS(20, 1, 22));
	frame(40, 45);
	CHECK(WIDTHS(20, 1, 22));
	frame(40, 46);
	CHECK(WIDTHS(20, 1, 23));
	core_win_goto(&e, 'w', 2);
	int w0 = e.wins->w;
	CHECK(e.win->w == 20);
	frame(50, 46);
	CHECK(WIDTHS(w0, 20, 24 - w0));
	core_win_goto(&e, 't', 1);
	frame(50, 180);
	CHECK(WIDTHS(40, 49, 89));
	/* windows that change places on the smaller frame are a size chosen */
	frame(50, 90);
	CHECK(!core_win_move(&e, 'x', 0) && WIDTHS(24, 20, 44));
	frame(50, 180);
	CHECK(WIDTHS(49, 41, 88) && !core_win_move(&e, 'x', 0));
	frame(50, 90);
	press(7, e.wins->w);
	drag(7, 30);
	release(7, 30);
	CHECK(WIDTHS(30, 14, 44));
	frame(50, 180);
	CHECK(WIDTHS(61, 29, 88));   /* 31, 15 and 44 of 90, twice, less the lines */
	/* CTRL-W = evens the frame out, and splits stay even again */
	core_equal(&e);
	CHECK(WIDTHS(60, 59, 59) && !core_split(&e, 1, 0) && WIDTHS(44, 45, 44, 44));
	press(5, 44);   /* a line put back is no size set */
	keys_input(&e, KEY_ESC, 0);
	release(5, 44);
	CHECK(!core_close(&e, 0) && WIDTHS(60, 59, 59) && !core_split(&e, 1, 0) && WIDTHS(44, 45, 44, 44));
	/* a drag sets a size too, and one window left has none */
	press(7, 44);
	drag(7, 50);
	release(7, 50);
	CHECK(!core_win_goto(&e, 'b', 1) && !core_split(&e, 1, 0) && WIDTHS(50, 39, 44, 21, 22));
	fresh(50, 180);
	core_resize(&e, 1, 5, 1);   /* the only window has no size to set */
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0) && WIDTHS(59, 59, 60));
	/* a window made narrow by hand gets room once it is entered on the
	   smaller frame, and not by a resize while it was the current one */
	core_win_goto(&e, 't', 1);
	core_resize(&e, 1, 5, 1);
	frame(50, 90);
	CHECK(WIDTHS(2, 56, 30));
	core_win_goto(&e, 'b', 1);
	core_win_goto(&e, 't', 1);
	frame(50, 91);
	CHECK(e.win->w == 20);
	/* CTRL-W K takes the window's height along */
	fresh(50, 180);
	CHECK(!core_split(&e, 0, 0));
	core_resize(&e, 0, 10, 1);
	CHECK(HEIGHTS(37, 10) && !core_win_move(&e, 'K', 0) && HEIGHTS(10, 37));
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0));
	/* a window with no room for two, as Neovim's: E36, nothing moves */
	core_resize(&e, 1, 2, 1);
	CHECK(core_split(&e, 1, 0) && !strncmp(e.msg, "E36:", 4) && WIDTHS(59, 117, 2));

	/* a tool pane, left of all: 40 columns, the others even beside it,
	   whatever is split, closed or evened out, and in a smaller frame */
	static ToolPane left = { .how = 'H', .usual = 40 }, below = { .how = 'j' };
	int ln = 0, bn = 0;
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0));
	cw = e.win;
	CHECK(!core_pane(&e, &ln, &left, 1) && e.win == e.wins && e.prev == cw && WIDTHS(40, 69, 69));
	CHECK(!core_win_goto(&e, 'p', 1) && !core_split(&e, 1, 0) && WIDTHS(40, 46, 45, 46));
	CHECK(!core_close(&e, 0) && WIDTHS(40, 69, 69));
	core_equal(&e);
	CHECK(WIDTHS(40, 69, 69));
	frame(50, 121);
	CHECK(WIDTHS(40, 39, 40));
	frame(50, 70);   /* the others at 20 with their line: it gives way */
	CHECK(WIDTHS(29, 19, 20));
	frame(50, 180);
	CHECK(WIDTHS(40, 69, 69));
	/* a size it gets from another window's keys or line, from a click on its
	   line on a smaller frame or from a drag put back is not its own: it
	   opens at 40 again (review of PR 357) */
	for (int how = 0; how < 6; how++) {
		fresh(50, 180);
		CHECK(!core_split(&e, 1, 0) && !core_pane(&e, &ln, &left, 0) && WIDTHS(40, 69, 69));
		if (how == 0) core_resize(&e, 1, 0, 1), core_equal(&e);
		else if (how == 1) {
			press(5, 110);
			drag(5, 10);
			release(5, 10);
		} else if (how == 2) {
			frame(50, 70);
			core_resize(&e, 1, 3, 0);
		} else if (how == 3) {
			frame(50, 70);
			press(5, 29);
			release(5, 29);
		} else {
			press(5, 40);
			if (how == 4) drag(5, 20);
			if (how == 4) keys_input(&e, KEY_ESC, 0);
			release(5, how == 4 ? 20 : 40);
		}
		CHECK(how > 3 || e.wins->w < 30);
		CHECK(!core_pane(&e, &ln, &left, -1));
		frame(50, 180);
		core_equal(&e);
		CHECK(!core_pane(&e, &ln, &left, 0) && e.wins->w == 40 && !left.size);
	}
	/* asked for from a window with less room, it has the frame's */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0));
	core_resize(&e, 1, 30, 1);
	CHECK(!core_pane(&e, &ln, &left, 0) && e.wins->w == 40 && !core_pane(&e, &ln, &left, -1));
	/* and leaves sizes set as they are */
	CHECK(WIDTHS(149, 30));
	/* a key ends a drag too, where the line is */
	fresh(50, 180);
	CHECK(!core_pane(&e, &ln, &left, 0));
	press(7, 40);
	drag(7, 60);
	keys_input(&e, 'l', 0);
	release(7, 60);
	CHECK(left.size == 60 && !core_pane(&e, &ln, &left, -1));
	left.size = 0;
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_pane(&e, &ln, &left, 1) && WIDTHS(40, 69, 69));
	/* dragged, it opens at that size from then on, but in a frame too
	   small for it, which it does not take for a size set by hand */
	press(5, 40);
	drag(5, 52);
	release(5, 52);
	CHECK(WIDTHS(52, 57, 69) && !core_pane(&e, &ln, &left, -1) && WIDTHS(110, 69));
	fresh(50, 60);
	CHECK(!core_pane(&e, &ln, &left, 0) && WIDTHS(39, 20) && !core_pane(&e, &ln, &left, -1));
	CHECK(!core_split(&e, 0, 0));
	core_resize(&e, 0, 9, 1);          /* sizes set: no evening gives the others their room */
	CHECK(!core_pane(&e, &ln, &left, 1) && e.wins->w == 39 && !core_pane(&e, &ln, &left, -1));
	fresh(50, 180);
	CHECK(!core_pane(&e, &ln, &left, 1) && WIDTHS(52, 127));
	/* closed while zoomed, or in a frame that squeezed it, it keeps its size too */
	core_zoom(&e);
	CHECK(!core_close(&e, 0) && !core_pane(&e, &ln, &left, 0) && WIDTHS(52, 127));
	frame(50, 50);
	CHECK(WIDTHS(29, 20) && !core_pane(&e, &ln, &left, -1));
	fresh(50, 180);
	CHECK(!core_pane(&e, &ln, &left, 0) && WIDTHS(52, 127));
	/* a double click gives it its usual size */
	draw();
	press(6, 52);
	release(6, 52);
	press(6, 52);
	release(6, 52);
	CHECK(WIDTHS(40, 139) && !left.size);
	/* the room of a window closed beside it goes to the next one, or past it */
	CHECK(!core_win_goto(&e, 'b', 1) && !core_split(&e, 1, 0) && !core_split(&e, 0, 0) && !core_win_goto(&e, 'h', 1));
	core_resize(&e, 1, 50, 1);
	CHECK(WIDTHS(40, 50, 88, 88) && !core_close(&e, 0) && WIDTHS(40, 139, 139) && !core_win_goto(&e, 'b', 1) && !core_close(&e, 0));
	CHECK(!core_win_move(&e, 'x', 0) && !core_win_goto(&e, 'b', 1) && e.win->pane && WIDTHS(139, 40));
	CHECK(!core_split(&e, 1, 0));
	core_resize(&e, 1, 30, 1);
	CHECK(e.wins->next->pane && WIDTHS(108, 40, 30) && !core_close(&e, 0) && WIDTHS(138, 41));   /* its line too */
	/* below: half the window, which a split beside it leaves alone, its
	   usual size half of both; a window split off it is an ordinary one */
	fresh(50, 180);
	CHECK(!core_pane(&e, &bn, &below, 0) && HEIGHTS(23, 24) && !core_split(&e, 0, 0) && HEIGHTS(11, 11, 24));
	/* C-w _ above it leaves it a line: half again when opened again, CTRL-W = or not */
	core_resize(&e, 0, 0, 1);
	CHECK(!core_close(&e, 0));
	core_resize(&e, 0, 0, 1);
	CHECK(HEIGHTS(46, 1) && !core_pane(&e, &bn, &below, -1) && !core_pane(&e, &bn, &below, 0) && HEIGHTS(23, 24));
	CHECK(!core_win_goto(&e, 'b', 1));
	core_resize(&e, 0, 12, 1);
	CHECK(HEIGHTS(35, 12) && !core_pane(&e, &bn, &below, -1) && !core_pane(&e, &bn, &below, 0) && HEIGHTS(35, 12));
	frame(20, 180);
	CHECK(HEIGHTS(9, 8));
	frame(50, 180);
	CHECK(HEIGHTS(35, 12) && !core_win_goto(&e, 'b', 1) && !core_split(&e, 1, 0) && !e.win->pane);
	/* its height is set by the line above it with the window beside it */
	draw();
	press(35, 100);
	drag(30, 100);
	release(30, 100);
	CHECK(HEIGHTS(30, 17, 17) && below.size == 17);
	press(30, 100);
	drag(35, 100);
	release(35, 100);
	/* the windows beside a pane keep its height with it, as :Compare's
	   results: a window split and closed above, evened, and another pane
	   opened and closed between */
	int mn = 0;
	static ToolPane other = { .how = 'j', .usual = 9 };
	CHECK(!core_win_goto(&e, 't', 1) && !core_split(&e, 0, 0));
	core_equal(&e);
	CHECK(HEIGHTS(17, 17, 12, 12) && !core_close(&e, 0) && HEIGHTS(35, 12, 12));
	CHECK(!core_pane(&e, &mn, &other, 1) && HEIGHTS(25, 9, 12, 12) && !core_close(&e, 0) && HEIGHTS(35, 12, 12));

	/* from a window of one line: at its side it keeps its size; below, the
	   results squeezed to a line give the Cell value room, and their size
	   is not theirs by hand */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 0, 0));
	core_resize(&e, 0, 1, 1);
	CHECK(!core_pane(&e, &ln, &left, 0) && e.win->h == 1 && e.win->w == 90);
	fresh(50, 180);
	below.size = 0;
	CHECK(!core_split(&e, 0, 0) && !core_pane(&e, &bn, &below, 0));
	core_resize(&e, 0, 0, 1);
	CHECK(!core_win_goto(&e, 'b', 1) && e.win->h == 1 && !core_pane(&e, &mn, &other, 1) && e.win->h > 2 && e.prev->h > 2 && !below.size && !core_win_goto(&e, 't', 1));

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

	/* zoomed, the current window has the frame alone; again, or anything
	   that changes the layout or the current window, puts it back */
	static int v[64], w[64];
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 0, 0) && !core_split(&e, 1, 0) && !core_win_goto(&e, 'b', 1));
	draw();
	snap(v);
	for (int how = 0; how < 7; how++) {
		core_win_goto(&e, 'b', 1);
		Win *z = e.win;
		core_zoom(&e);
		draw();
		CHECK(z->y == 0 && z->x == 0 && z->h == 48 && z->w == 180 && at(10, 89)->face != FACE_WIN_SEPARATOR && at(48, 5)->attr == ATTR_NONE);
		CHECK(core_mouse_win(&e, &(int){ 3 }, &(int){ 5 }) == z);
		if (how == 0) core_zoom(&e);
		else if (how == 1) core_win_goto(&e, 'h', 1);
		else if (how == 2) CHECK(!core_split(&e, 1, 0) && !core_close(&e, 0));
		else if (how == 3) { core_resize(&e, 1, 3, 0); core_resize(&e, 1, -3, 0); }
		else if (how == 4) core_equal(&e);
		else if (how == 5) CHECK(!core_win_move(&e, 'x', 0) && !core_win_goto(&e, 'b', 1) && !core_win_move(&e, 'x', 0));
		else {   /* a line that is not there is not held; the frame resized: zoomed still */
			press(48, 100);
			drag(30, 100);
			release(30, 100);
			CHECK(!e.drag && z->h == 48);
			frame(30, 100);
			CHECK(z->h == 28 && z->w == 100);
			frame(50, 180);
			core_zoom(&e);
		}
		CHECK(!e.layout->zoom);
		snap(w);
		CHECK(how == 5 || same(v, w));
		snap(v);
	}
	/* from the top right one the window below is the right one's, its place
	   and not the zoomed one decides */
	fresh(50, 180);
	CHECK(!core_split(&e, 0, 0) && !core_split(&e, 1, 0) && !core_win_goto(&e, 't', 1) && !core_split(&e, 1, 0));
	draw();
	core_zoom(&e);
	core_win_goto(&e, 'j', 1);
	CHECK(!e.layout->zoom && e.win->x == 90 && e.win->y > 0);
	snap(v);
	/* a tool pane open under it: filled unasked (go 0) it stays hidden,
	   entered it is seen (SQL's results, the explorer, git's text) */
	static int below_nr;
	fresh(50, 180);
	CHECK(!core_pane(&e, &below_nr, &below, 0));
	core_zoom(&e);
	CHECK(!core_pane(&e, &below_nr, &below, 0) && e.layout->zoom);
	CHECK(!core_pane(&e, &below_nr, &below, 1) && !e.layout->zoom && e.win->pane == &below);
	CHECK(!core_close(&e, 0));
	fresh(50, 180);
	CHECK(!core_split(&e, 0, 0) && !core_split(&e, 1, 0) && !core_win_goto(&e, 'k', 1));
	snap(v);
	/* a line hidden under it is not held */
	core_win_goto(&e, 'b', 1);
	core_win_goto(&e, 'k', 1);
	core_zoom(&e);
	press(48, 100);
	CHECK(!e.drag && at(48, 5)->attr == ATTR_NONE);
	release(48, 100);
	core_zoom(&e);
	/* a double click on a status line, and one on the zoomed window's */
	draw();
	Win *z = e.wins;
	int line = z->y + z->h;
	press(line, 30); release(line, 30); press(line, 30);
	drag(line - 6, 30);   /* the line under the pointer went with the zoom */
	release(line - 6, 30);
	CHECK(e.win == z && z->w == 180 && z->h == 48);
	press(48, 100); release(48, 100); press(48, 100); release(48, 100);
	snap(w);
	CHECK(e.win == z && same(v, w));
	/* closed while zoomed, the window between two leaves them their line */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0) && !core_win_goto(&e, 'h', 1));
	core_zoom(&e);
	CHECK(!core_close(&e, 0) && WIDTHS(90, 89) && e.wins->next->x == 91);
	/* the only window has nothing to hide */
	fresh(50, 180);
	core_zoom(&e);
	CHECK(!e.layout->zoom);

	/* under the terminal's tabline; the status line says so */
	e.tabline = 1;
	CHECK(!core_tabnew(&e, NULL) && !core_split(&e, 0, 0));
	core_zoom(&e);
	draw();
	int c = 0;
	while (c < 180 && memcmp(at(48, c)->ch, "(", 1)) c++;
	CHECK(e.win->y == 1 && e.win->h == 47 && c < 180);
	CHECK(!core_tabonly(&e));
	e.tabline = 0;
	fresh(50, 180);

	/* window mode: every key is CTRL-W's, with its count, until Esc */
	static const char *const seq = "\x17 v>>>3<h>\x17w";
	for (const char *s = seq; *s; s++) {
		keys_input(&e, *s, 0);
		CHECK(e.ks.pending);   /* a tool's buffer leaves the keys alone (git_key()) */
		draw();
		keys_draw(&e, &g);
	}
	CHECK(WIDTHS(90, 89) && e.win == e.wins->next && at(46, 1)->bg == FACE_NORMAL_FLOAT);
	core_goto(&e, 0, 0);
	keys_input(&e, KEY_ESC, 0);
	keys_input(&e, 'j', 0);
	draw();
	keys_draw(&e, &g);
	CHECK(e.win == e.wins->next && e.win->line == 1 && at(46, 1)->bg != FACE_NORMAL_FLOAT);
	/* the mouse works on in it, and a half typed count goes with Esc */
	for (const char *s = "\x17 5"; *s; s++) keys_input(&e, *s, 0);
	press(5, 90); drag(5, 100); release(5, 100);
	CHECK(WIDTHS(100, 79));
	keys_input(&e, KEY_ESC, 0);
	keys_input(&e, 'k', 0);
	CHECK(e.win->line == 0 && WIDTHS(100, 79));
	/* what ends it, a half typed count too; the panel shows while it is on;
	   CTRL-O does not start it */
	static const struct { const char *keys; int on; } ends[] = { { "\x17 \x7f", 1 }, { "\x17  ", 1 }, { "\x17 :\x1b", 1 }, { "\x17 5\x1b", 2 }, { "i\x0f\x17 \x1b", 0 } };
	for (int i = 0; i < 5; i++) {
		for (const char *s = ends[i].keys; *s; s++) {
			keys_input(&e, *s, 0);
			draw();
			keys_draw(&e, &g);
			CHECK((at(46, 1)->bg == FACE_NORMAL_FLOAT) == (s > ends[i].keys && s <= ends[i].keys + ends[i].on));
		}
		CHECK(!e.ks.pending && e.mode == MODE_NORMAL);
	}

	/* a window is moved by the name on its status line, over which the
	   pointer is a hand: near a side of another it gets that half, shown in
	   Visual's background first */
	for (const char *d = "HLKJx"; *d; d++) {
		int col = *d == 'H' ? 122 : *d == 'L' ? 178 : 150, row = *d == 'K' ? 2 : *d == 'J' ? 46 : 25;
		fresh(50, 180);
		CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0));
		core_goto(&e, 1, 0);
		core_resize(&e, 1, 60, 1);
		draw();
		CHECK(WIDTHS(59, 59, 60) && at(48, 3)->attr == ATTR_NAME && at(48, 30)->attr == ATTR_NONE && at(48, 119)->attr != ATTR_NAME);
		Win *a = e.wins, *c = e.win;
		press(48, 3);
		CHECK(e.carry == a && at(48, 30)->face == FACE_STATUS_LINE_HELD);
		drag(30, 20);   /* over itself: nothing */
		CHECK(!e.onto);
		drag(row, col);
		int in = 0;
		for (int i = 0; i < 48 * 180; i++) in += g.c[i].bg == FACE_VISUAL;
		CHECK(e.onto == c && e.dock == *d && e.win == c && in == (*d == 'x' ? 48 * 60 : *d == 'H' || *d == 'L' ? 48 * 30 : 24 * 60) && at(row, col)->bg == FACE_VISUAL);
		release(row, col);
		CHECK(e.win == a && !e.carry && !e.onto && e.buf == a->buf);
		if (*d == 'H') CHECK(WIDTHS(119, 30, 29) && e.wins->next == a && a->next == c);
		if (*d == 'L') CHECK(WIDTHS(119, 29, 30) && c->next == a);
		if (*d == 'K') CHECK(WIDTHS(119, 60, 60) && HEIGHTS(48, 24, 23) && a->next == c && a->y == 0 && c->y == 25);
		if (*d == 'J') CHECK(WIDTHS(119, 60, 60) && HEIGHTS(48, 23, 24) && c->next == a && c->y == 0 && a->y == 24);
		if (*d == 'x') CHECK(WIDTHS(59, 59, 60) && e.wins == c && c->x == 0 && c->w == 59 && a->x == 120 && a->w == 60 && c->line == 1 && a->line == 0);
	}
	/* scrolled sideways under the pointer, the cursor taken along, then moved:
	   j goes on in the column the wheel left, as after CTRL-W h */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0));
	draw();
	core_set_wrap(&e, 0);
	e.wins->wrap = 0;
	mouse(KEY_WHEEL_RIGHT, 5, 5);
	press(48, 3); drag(2, 150); release(2, 150);
	CHECK(e.win->col == 6 && e.win->y == 0 && e.wins->next->y > 0);
	keys_input(&e, 'j', 0);
	CHECK(e.win->line == 1 && e.win->col == 4);
	core_goto(&e, 0, 0);
	core_set_wrap(&e, 1);
	/* a click on a name enters its window; Esc, any key, and letting go over
	   the window itself move nothing */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0));
	press(48, 3); drag(48, 5); release(48, 5);
	CHECK(e.win == e.wins && !e.carry && at(48, 30)->face == FACE_STATUS_LINE);
	snap(v);
	press(48, 93); drag(20, 120); release(20, 120);   /* let go over itself */
	CHECK(e.win == e.wins && e.win->line == 0);
	for (int how = 0; how < 3; how++) {
		press(48, 93);
		drag(20, 20);
		CHECK(e.onto == e.wins);
		if (how < 2) keys_input(&e, how ? 'j' : KEY_ESC, 0);
		else drag(20, 120);
		CHECK(!e.onto && !e.carry == (how < 2));
		draw();
		release(20, how == 2 ? 120 : 20);
		snap(w);
		CHECK(same(v, w) && !e.carry && e.win == e.wins && e.win->line == (how > 0));
	}
	/* over the command line nothing is dropped */
	press(48, 93);
	drag(49, 20);
	CHECK(e.carry && !e.onto);
	release(49, 20);
	/* an operator's click holds nothing, and a press lets go of what one
	   without its release held: a drag over text selects */
	for (int lost = 0; lost < 2; lost++) {
		if (!lost) keys_input(&e, 'y', 0);
		press(48, 93 + lost);
		CHECK(!e.carry == !lost);
		if (lost) drag(20, 20);
		else release(48, 93);
		press(0, 10 + lost);
		CHECK(!e.carry && !e.onto);
		drag(0, 7);
		release(0, 7);
		snap(w);
		CHECK(same(v, w) && e.ks.visual == 'v');
		keys_input(&e, KEY_ESC, 0);
		core_goto(&e, 0, 0);
	}
	keys_input(&e, 'y', 0);
	press(5, 89);
	CHECK(!e.drag);
	release(5, 89);
	/* a double click on a name zooms, and its release moves no cursor */
	fresh(50, 180);
	CHECK(!core_split(&e, 0, 0) && !core_win_goto(&e, 'k', 1));
	draw();
	for (int i = 0, r = e.win->h; i < 2; i++) press(r, 12), release(r, 12);
	CHECK(e.layout->zoom && e.win == e.wins && e.win->line == 0 && e.win->col == 0);
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0));
	/* a drop ends Visual mode; what :set gave a window goes along */
	core_win_goto(&e, 'b', 1);
	core_set_wrap(&e, 0);
	keys_input(&e, 'v', 0);
	press(48, 103); drag(24, 45);
	CHECK(e.ks.visual && e.dock == 'x');
	release(24, 45);
	CHECK(!e.ks.visual && e.win == e.wins && !e.win->frame->s.allwrap && e.win->next->frame->s.allwrap);
	core_set_wrap(&e, 1);
	core_win_move(&e, 'x', 0);
	/* another frame drawn meanwhile changes nothing */
	Tab *front = e.tab;
	CHECK(!core_tabnew(&e, NULL));
	core_tab_enter(&e, front);
	cw = e.wins->next;
	press(48, 93); drag(20, 20);
	core_draw(&e, front->next, &g);
	CHECK(e.carry == cw && e.onto == e.wins && e.dock == 'H');
	release(20, 20);
	CHECK(e.wins == cw && !core_win_move(&e, 'x', 0) && !core_tabonly(&e));
	/* zoomed it is not moved by its name */
	core_zoom(&e);
	draw();
	CHECK(!e.win->namew);
	core_zoom(&e);
	/* windows swapped on a smaller frame leave their places the sizes they
	   have on the larger one */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 1, 0));
	core_resize(&e, 1, 89, 1);
	core_win_goto(&e, 't', 1);
	core_resize(&e, 1, 40, 1);
	frame(50, 91);
	snap(v);
	cw = e.wins->next->next;
	press(48, cw->x + cw->name); drag(24, 10);
	CHECK(e.carry == cw && e.dock == 'x');
	release(24, 10);
	snap(w);
	CHECK(e.wins == cw && same(v, w));
	frame(50, 180);
	CHECK(WIDTHS(40, 49, 89));
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_win_goto(&e, 'h', 1));
	/* a window closed while held is let go; the only one is not held */
	press(48, 93);
	drag(20, 20);
	CHECK(e.onto && !core_close(&e, 0) && !e.carry && !e.onto);
	release(20, 20);
	press(48, 25);
	CHECK(!e.carry && at(48, 25)->attr == ATTR_NONE);
	release(48, 25);
	/* no room, with sizes set by hand: everything stays */
	fresh(50, 180);
	CHECK(!core_split(&e, 1, 0) && !core_split(&e, 0, 0));
	core_resize(&e, 0, 2, 1);
	core_win_goto(&e, 'k', 1);
	draw();
	snap(v);
	press(48, 3);
	drag(46, 150);
	CHECK(e.dock == 'K' && e.onto == e.win->next);
	release(46, 150);
	snap(w);
	CHECK(same(v, w) && !e.carry && e.win == e.wins->next && !strcmp(e.msg, "E36: Not enough room"));
	/* a tool pane dropped keeps its size, beside a window or in its place */
	for (int how = 0; how < 2; how++) {
		fresh(50, 180);
		int nr = 0;
		CHECK(!core_pane(&e, &nr, &left, 1));
		int size = e.win->w;
		Win *pane = e.win, *other_win = pane->next;
		draw();
		e.carry = pane;
		core_carry(&e, 25, how ? 178 : 110);
		CHECK(e.dock == (how ? 'L' : 'x'));
		core_drop(&e);
		draw();
		CHECK(e.win == pane && other_win->next == pane && pane->w == size && pane->x == 180 - size);
	}

	/* every command that changes the windows or enters one, zoomed at
	   random: the windows tile the screen, or the current one has it */
	fresh(50, 180);
	int zooms = 0, drops = 0;
	for (int k = 0; k < 5000; k++) {
		static const char mv[] = "xrRHJKL", to[] = "wWpjkhltb";
		static ToolPane *const p[] = { &left, &below, &other };
		static int nr[3];
		Tab *cur = e.tab;
		int i = (int)rnd(3);
		if (rnd(2)) core_zoom(&e);
		zooms += e.layout->zoom != 0;
		switch (rnd(15)) {
		case 0: case 1: core_split(&e, (int)rnd(2), (int)rnd(3) * 5); break;
		case 2: core_new(&e, (int)rnd(2)); break;
		case 3: if (e.wins->next) core_close(&e, 0); break;
		case 4: core_win_goto(&e, to[rnd(9)], 1 + (long)rnd(2)); break;
		case 5: core_win_move(&e, mv[rnd(7)], (long)rnd(3)); break;
		case 6: core_resize(&e, (int)rnd(2), (long)rnd(60) - 30, (int)rnd(2)); break;
		case 7: core_equal(&e); break;
		case 8: core_pane(&e, &nr[i], p[i], (int)rnd(3) - 1); break;
		case 9: CHECK(!core_buf_goto(&e, e.bufs->nr)); break;
		case 10: if (!rnd(4)) core_only(&e); break;
		case 11: core_tabnew(&e, NULL); if (rnd(2)) core_tab_enter(&e, cur); break;
		case 12: core_win_to_tab(&e, (int)rnd(3)); break;
		case 13:
			for (Win *x = e.wins; x && !e.carry && !e.layout->zoom; x = x->next) if (rnd(2)) e.carry = x;
			if (!e.carry || (core_carry(&e, (int)rnd(50), (int)rnd(180)), !e.onto)) { e.carry = NULL; break; }
			drops++;
			core_drop(&e);
			CHECK(!e.carry && !e.onto);
			break;
		default: core_tab_enter(&e, e.tab->next ? e.tab->next : e.tabs);
		}
		if (e.tabs->next && e.tabs->next->next) core_tabclose(&e, e.tabs->next);
		for (Tab *t = e.tabs, *nx; t; t = nx) {   /* each frame drawn, as the main loop does */
			nx = t->next;
			core_draw(&e, t, &g);
		}
		int zoom = e.layout->zoom, nw = 0;
		for (Win *x = e.wins; x; x = x->next) nw++;
		CHECK(!zoom || (e.wins->next && e.win->y == 0 && e.win->x == 0 && e.win->w == 180 && e.win->h + 1 == e.layout->size[ROWS]));
		if (zoom) core_zoom(&e);
		CHECK(snap(w) == e.layout->size[ROWS] * 180);
		if (zoom) core_zoom(&e);
		if (nw > 12) core_only(&e);
	}
	CHECK(zooms > 1000 && drops > 50 && !core_tabonly(&e));

	/* random layouts and ways */
	int n = 0;
	for (int k = 0; k < 4000; k++) {
		static int was[256], to[256], now[256];
		fresh(50, 180);
		for (int i = (int)rnd(7) + 1; i--;) {
			core_split(&e, (int)rnd(2), 0);
			if (!rnd(4)) e.win->pane = rnd(2) ? &left : &below;
			if (rnd(2)) core_resize(&e, (int)rnd(2), (long)rnd(30) - 15, 0);
			core_win_goto(&e, 'w', 1 + (long)rnd(2));
			if (!rnd(4)) core_zoom(&e);
		}
		if (e.layout->zoom) core_zoom(&e);
		draw();
		int area = snap(was), full = e.layout->size[ROWS] * e.cols;
		CHECK(area == full);
		/* the frame through any sizes, the smallest too, and back */
		int cmd = e.rows - e.layout->size[ROWS];
		for (int i = 0; i < 3; i++) {
			int zoom = (int)rnd(2);
			if (zoom) core_zoom(&e);
			frame(2 + (int)rnd(80), 1 + (int)rnd(250));
			if (zoom) core_zoom(&e);
			CHECK(snap(now) == e.layout->size[ROWS] * e.layout->size[COLS]);
			CHECK(e.layout->size[COLS] == e.cols || e.cols < 16);   /* 8 windows */
			CHECK(e.layout->size[ROWS] + cmd == e.rows || e.rows < 16 + cmd || cmd > 1);
		}
		frame(50, 180);
		snap(now);
		/* (a frame of a few rows shortens a command line of several for good) */
		CHECK(cmd > 1 || same(was, now));
		full = snap(was);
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
