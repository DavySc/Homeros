/* Windows and splits: Neovim's frame tree (window.c) with laststatus=2
   (every window has a status line), equalalways, splitbelow, splitright,
   winheight 1, winminheight 1, winwidth 20, winminwidth 1. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "core_int.h"
#include "fold.h"
#include "sql.h"

enum { WM = 1, STATUS = 1 };   /* winminheight, winminwidth */
/* Neovim has a function for each direction (frame_setheight(),
   frame_setwidth(), ...); here one function takes the axis a: ROWS for
   heights, COLS for widths. */
/* 'winheight' and 'winwidth': a split with a size sets them while it enters
   the new window, as win_split_ins() does */
static int p_wsz[2] = { 1, 20 };
enum { WSP_VERT = 1, WSP_TOP = 2, WSP_BOT = 4, WSP_ABOVE = 8 };

static Frame *frame_new(int layout)
{
	Frame *f = calloc(1, sizeof *f);
	if (f) f->layout = layout;
	return f;
}

void layout_free(Frame *f)
{
	for (Frame *c = f ? f->child : NULL, *nx; c; c = nx) { nx = c->next; layout_free(c); }
	free(f);
}

/* frame2win(): the top left window of f */
static Win *frame2win(Frame *f)
{
	while (!f->win) f = f->child;
	return f->win;
}

static int has_win(Frame *f, Win *w)
{
	if (f->win) return f->win == w;
	for (Frame *c = f->child; c; c = c->next) if (has_win(c, w)) return 1;
	return 0;
}

static int cmdheight(Editor *e) { return e->rows - e->layout->size[ROWS] - e->layout->top; }
/* tabline_height() with 'showtabline' 1: the terminal shows a tabline
   while there are two tab pages; an OS window per tab page shows none */
int tabline_height(const Editor *e) { return e->tabline && e->tabs->next; }

/* the layout whose children lie one after another on axis a */
static int along(int a) { return a == COLS ? FR_ROW : FR_COL; }
/* a leaf's status line or separator, part of its frame's size */
static int edge(const Frame *f, int a) { return a == COLS ? f->vsep : STATUS; }
static int *wsize(Win *w, int a) { return a == COLS ? &w->w : &w->h; }
static int *wpos(Win *w, int a) { return a == COLS ? &w->x : &w->y; }
static void fix_size(Win *w, int a) { w->frame->size[a] = *wsize(w, a) + edge(w->frame, a); }
static void win_new_size(Editor *e, Win *w, int size, int a)
{
	if (a == COLS) win_new_width(e, w, size);
	else win_new_height(e, w, size);
}

/* frame_minheight(), frame_minwidth(): next_curwin gets winheight or
   winwidth instead of the minimum */
static int minsize(Frame *f, Win *next, int a)
{
	if (f->win) return (f->win == next ? p_wsz[a] : WM) + edge(f, a);
	int m = 0;
	for (Frame *c = f->child; c; c = c->next) {
		int n = minsize(c, next, a);
		if (f->layout == along(a)) m += n;
		else if (n > m) m = n;
	}
	return m;
}

/* frame_fixed_height(), frame_fixed_width(): a tool pane keeps its size
   where Neovim's 'winfixheight' and 'winfixwidth' do */
static int pane_axis(const ToolPane *p) { return p->how == 'j' ? ROWS : COLS; }
static int fixed(const Frame *f, int a)
{
	if (f->win) return f->win->pane && pane_axis(f->win->pane) == a;
	int all = f->layout == along(a);
	for (Frame *c = f->child; c; c = c->next) if (fixed(c, a) != all) return !all;
	return all;
}

static void win_comp_pos(Editor *e);

/* A zoomed window only looks as large as the frame: the frames keep every
   size, so what changes or leaves the layout first puts it back */
void core_unzoom(Editor *e)
{
	Frame *t = e->layout;
	if (!t->zoom) return;
	Frame *f = e->win->frame;
	f->vsep = t->zoom - 1;
	t->zoom = 0;
	for (int a = ROWS; a <= COLS; a++) win_new_size(e, e->win, f->size[a] - edge(f, a), a);
	win_comp_pos(e);
}

/* the mouse's line or window */
static void let_go(Editor *e)
{
	e->drag = NULL;
	e->carry = e->onto = NULL;
}

void core_zoom(Editor *e)
{
	Frame *t = e->layout, *f = e->win->frame;
	if (t->zoom || t->win) { core_unzoom(e); return; }
	let_go(e);
	t->zoom = 1 + f->vsep;
	f->vsep = 0;
	for (int a = ROWS; a <= COLS; a++) win_new_size(e, e->win, t->size[a] - edge(f, a), a);
	e->win->y = t->top;
	e->win->x = 0;
}

/* what a drag or layout_resize() worked from no longer holds */
static void sizes_changed(Editor *e)
{
	core_unzoom(e);
	let_go(e);
	e->layout->fitted = 0;
}

/* frame_new_height(), frame_new_width() */
static void new_size(Editor *e, Frame *f, int size, int first, int a)
{
	sizes_changed(e);
	if (f->win) {
		if (a == COLS) {
			Frame *p = f;
			while (p->parent && !(p->parent->layout == FR_ROW && p->next)) p = p->parent;
			if (!p->parent) f->vsep = 0;
		}
		win_new_size(e, f->win, size - edge(f, a), a);
	} else if (f->layout != along(a)) {
		Frame *c;
		do {
			for (c = f->child; c; c = c->next) {
				new_size(e, c, size, first, a);
				if (c->size[a] > size) { size = c->size[a]; break; }
			}
		} while (c);
	} else {
		Frame *c = f->child;
		if (!first) while (c->next) c = c->next;
		int extra = size - f->size[a];
		if (extra < 0) {
			while (c) {
				int m = minsize(c, NULL, a);
				if (c->size[a] + extra < m) {
					extra += c->size[a] - m;
					new_size(e, c, m, first, a);
				} else {
					new_size(e, c, c->size[a] + extra, first, a);
					break;
				}
				c = first ? c->next : c->prev;
				if (!c) size -= extra;
			}
		} else if (extra > 0) new_size(e, c, c->size[a] + extra, first, a);
	}
	f->size[a] = size;
}

/* frame_set_vsep() */
static void set_vsep(Editor *e, Frame *f, int add)
{
	if (f->win) {
		if (add && !f->vsep) {
			if (f->win->w > 0) win_new_width(e, f->win, f->win->w - 1);
			f->vsep = 1;
		} else if (!add && f->vsep) {
			win_new_width(e, f->win, f->win->w + 1);
			f->vsep = 0;
		}
	} else if (f->layout == FR_COL) {
		for (Frame *c = f->child; c; c = c->next) set_vsep(e, c, add);
	} else {
		Frame *c = f->child;
		while (c->next) c = c->next;
		set_vsep(e, c, add);
	}
}

/* frame_comp_pos(), win_comp_pos() */
static void comp_pos(Frame *f, int *row, int *col)
{
	if (f->win) {
		Win *w = f->win;
		w->y = *row;
		w->x = *col;
		*row += w->h + STATUS > f->size[ROWS] ? f->size[ROWS] : w->h + STATUS;
		*col += w->w + f->vsep;
		return;
	}
	int r0 = *row, c0 = *col;
	for (Frame *c = f->child; c; c = c->next) {
		if (f->layout == FR_ROW) *row = r0;
		else *col = c0;
		comp_pos(c, row, col);
	}
	/* the frame is a rectangle: what follows starts past all of it */
	if (f->layout == FR_ROW) *row = r0 + f->size[ROWS];
	else *col = c0 + f->size[COLS];
}

static void win_comp_pos(Editor *e) { int r = e->layout->top, c = 0; comp_pos(e->layout, &r, &c); }

/* get_maximum_wincount() */
static int max_wincount(Frame *f, int height)
{
	if (f->layout != FR_COL) return height / (WM + STATUS);
	int n = 0;
	for (Frame *c = f->child; c; c = c->next) {
		if (height < WM + STATUS) break;
		height -= WM + STATUS;
		n++;
	}
	return n + height / (WM + STATUS);
}

/* win_equal_rec(): top gets the place at[] and the size sz[] (ROWS, COLS) */
static void equal_rec(Editor *e, Win *next, int current, Frame *top, int dir, const int at[2], const int sz[2])
{
	int extra_sep = 0, totwincount = 0, next_size = 0, room = 0, has_next = 0;
	if (top->win) {
		Win *w = top->win;
		if (top->size[ROWS] != sz[ROWS] || w->y != at[ROWS] || top->size[COLS] != sz[COLS] || w->x != at[COLS])
			for (int a = ROWS; a <= COLS; a++) { *wpos(w, a) = at[a]; new_size(e, top, sz[a], 0, a); }
		return;
	}
	/* children lie along axis a; dir 'v' equalizes only heights, 'h' only widths */
	int a = top->layout == FR_ROW ? COLS : ROWS, keep = a == COLS ? 'v' : 'h';
	int pos[2] = { at[ROWS], at[COLS] }, left[2] = { sz[ROWS], sz[COLS] };
	top->size[ROWS] = sz[ROWS];
	top->size[COLS] = sz[COLS];
	if (dir != keep) {
		int n = minsize(top, NULL, a), m = minsize(top, next, a);
		if (a == COLS) {
			extra_sep = at[COLS] + sz[COLS] == e->cols;
			totwincount = (n + extra_sep) / (WM + 1);
		} else totwincount = max_wincount(top, n);
		room = sz[a] - m;
		has_next = has_win(top, next);
		int wh = p_wsz[a];
		if (room < 0) {
			next_size = wh + room;
			room = 0;
			for (Frame *c = top->child; c; c = c->next) c->fix = minsize(c, NULL, a);
		} else {
			next_size = -1;
			for (Frame *c = top->child; c; c = c->next) {
				if (!fixed(c, a)) continue;
				/* it keeps its size if possible, and uses up no room of the others */
				int n = minsize(c, NULL, a);
				c->fix = c->size[a];
				if (has_win(c, next)) {
					room += wh - WM;
					next_size = 0;
					if (c->fix < wh) c->fix = wh;
				} else totwincount -= a == COLS ? (n + (c->next ? 0 : extra_sep)) / (WM + 1) : max_wincount(c, n);
				room -= c->fix - n;
				if (room < 0) {
					c->fix += room;
					room = 0;
				}
			}
			if (next_size >= 0) ;
			else if (!has_next) next_size = 0;
			else if (totwincount > 1 && (room + (totwincount - 2)) / (totwincount - 1) > wh) {
				next_size = (room + wh + (totwincount - 1) * WM + (totwincount - 1)) / totwincount;
				room -= next_size - wh;
			} else next_size = wh;
		}
		if (has_next) totwincount--;
	}
	for (Frame *c = top->child; c; c = c->next) {
		int wincount = 1, size;
		if (!c->next) size = left[a];
		else if (dir == keep) size = c->size[a];
		else if (fixed(c, a)) size = c->fix, wincount = 0;
		else {
			int n = minsize(c, NULL, a), m = minsize(c, next, a);
			/* Neovim adds extra_sep for the last frame, which the first branch takes */
			wincount = a == COLS ? n / (WM + 1) : max_wincount(c, n);
			int hnc = has_next && has_win(c, next);
			if (hnc) wincount--;
			size = totwincount ? (wincount * room + totwincount / 2) / totwincount : room;
			if (hnc) {
				next_size -= p_wsz[a] - (m - n);
				if (a == COLS && next_size < 0) next_size = 0;
				size += next_size;
				room -= size - next_size;
			} else room -= size;
			size += n;
		}
		if (!current || dir != keep || top->parent || size != c->size[a] || has_win(c, next)) {
			int csz[2] = { left[ROWS], left[COLS] };
			csz[a] = size;
			equal_rec(e, next, current, c, dir, pos, csz);
		}
		pos[a] += size;
		left[a] -= size;
		totwincount -= wincount;
	}
}

static void win_equal(Editor *e, Win *next, int current, int dir)
{
	equal_rec(e, next ? next : e->win, current, e->layout, dir, (int[2]){ e->layout->top, 0 },
	          (int[2]){ e->layout->size[ROWS], e->cols });
}

/* ---- window list ---- */

static Win **win_link(Editor *e, Win *w)
{
	Win **p = &e->wins;
	while (*p != w) p = &(*p)->next;
	return p;
}

static void win_unlink(Editor *e, Win *w) { *win_link(e, w) = w->next; }

static void win_append(Editor *e, Win *after, Win *w)
{
	Win **p = after ? &after->next : &e->wins;
	w->next = *p;
	*p = w;
}

static Win *win_prev(Editor *e, Win *w)
{
	Win *p = e->wins;
	if (p == w) return NULL;
	while (p->next != w) p = p->next;
	return p;
}

static void frame_insert(Frame *before, Frame *f)
{
	f->next = before;
	f->prev = before->prev;
	before->prev = f;
	if (f->prev) f->prev->next = f;
	else f->parent->child = f;
}

static void frame_append(Frame *after, Frame *f)
{
	f->prev = after;
	f->next = after->next;
	after->next = f;
	if (f->next) f->next->prev = f;
}

static void frame_remove(Frame *f)
{
	if (f->prev) f->prev->next = f->next;
	else f->parent->child = f->next;
	if (f->next) f->next->prev = f->prev;
}

void layout_init(Editor *e, Win *w, int ch)
{
	Frame *f = frame_new(FR_LEAF);
	if (!f) return;
	f->win = w;
	w->frame = f;
	f->s.vline = (size_t)-1;
	f->s.bot = 1;                       /* win_init_empty(): w_botline 2 */
	e->layout = f;
	f->top = tabline_height(e);
	f->size[ROWS] = e->rows - ch - f->top;   /* win_alloc_firstwin(): ROWS_AVAIL */
	f->size[COLS] = e->cols;
	w->h = f->size[ROWS] - STATUS;
	w->w = f->size[COLS];
	w->y = f->top;
}

/* the sizes as chosen, which a drag and layout_resize() work from */
static void keep(Frame *f)
{
	memcpy(f->was, f->size, sizeof f->was);
	f->entered = 0;
	for (Frame *c = f->child; c; c = c->next) keep(c);
}

/* f gets size on axis a, its frames their share of it as kept (VS Code's
   proportional layout), none below its minimum: the size f had then gives
   every frame back what it had.  Tool panes keep theirs and share only what
   the others leave them: what they had, if less than ROOM, else that */
static const int ROOM[] = { 10, 20 };   /* rows, columns */
static void win_setsize(Editor *e, Win *w, int size, int a);
static void fit(Editor *e, Frame *f, int size, int a)
{
	int need = minsize(f, NULL, a);
	if (size < need) size = need;   /* the screen is too small for the windows */
	if (f->win) { if (f->size[a] != size) win_new_size(e, f->win, size - edge(f, a), a); }
	else if (f->layout != along(a)) for (Frame *c = f->child; c; c = c->next) fit(e, c, size, a);
	else {
		struct { long sum, cum; int size, need, at; } g[2] = { 0 };   /* the panes are g[1] */
		int mixed = !fixed(f, a), room = 0;
		for (Frame *c = f->child; c; c = c->next) {
			int k = mixed && fixed(c, a), m = minsize(c, NULL, a), least = c->was[a] < ROOM[a] ? c->was[a] : ROOM[a];
			g[k].sum += c->was[a];
			g[k].need += m;
			if (!k) room += least > m ? least : m;
		}
		g[1].size = size - room < g[1].sum ? size - room : (int)g[1].sum;
		if (g[1].size < g[1].need) g[1].size = g[1].need;
		g[0].size = size - g[1].size;
		for (Frame *c = f->child; c; c = c->next) {
			int k = mixed && fixed(c, a), m = minsize(c, NULL, a);
			g[k].cum += c->was[a];
			g[k].need -= m;
			int end = (int)((2 * g[k].cum * g[k].size + g[k].sum) / (2 * g[k].sum));   /* its far edge, rounded */
			if (end > g[k].size - g[k].need) end = g[k].size - g[k].need;
			if (end < g[k].at + m) end = g[k].at + m;
			fit(e, c, end - g[k].at, a);
			g[k].at = end;
		}
	}
	f->size[a] = size;
}

void layout_fit(Editor *e)
{
	for (int a = ROWS; a <= COLS; a++) fit(e, e->layout, e->layout->size[a], a);
	win_comp_pos(e);
}

/* win_enter_ext(): the current window is at least winwidth wide, which is
   no size chosen: on a resized frame the kept ones stay.  One that was
   given less while it was the current one keeps that */
static void win_setsize(Editor *e, Win *w, int size, int a);
static void give_room(Editor *e)
{
	Frame *t = e->layout, *f = e->win->frame;
	int fitted = t->fitted;
	for (int a = ROWS; a <= COLS; a++)
		if (*wsize(e->win, a) < p_wsz[a] && !fixed(f, a) && (!fitted || t->entered || f->was[a] - edge(f, a) >= p_wsz[a])) win_setsize(e, e->win, p_wsz[a], a);
	t->fitted = fitted;
}

/* win_new_screensize(), and win_new_screen_rows() when the tabline comes
   or goes: the top frame takes the screen, the command line keeps its height */
void layout_resize(Editor *e, int rows, int cols)
{
	int ch = cmdheight(e) > 0 ? cmdheight(e) : 1, top = tabline_height(e);   /* 0: the windows did not fit */
	if (rows == e->rows && cols == e->cols && top == e->layout->top) return;
	int zoom = e->layout->zoom;
	core_unzoom(e);
	e->rows = rows;
	e->cols = cols;
	e->layout->top = top;
	if (rows - ch - top < 2) ch = rows - top > 2 ? rows - top - 2 : 1;
	if (!e->layout->fitted) keep(e->layout);
	e->layout->fitted = 1;
	let_go(e);
	/* (the room a window entered since was given stays on the axis that does not change) */
	if (e->layout->size[ROWS] != rows - ch - top) fit(e, e->layout, rows - ch - top, ROWS);
	if (e->layout->size[COLS] != cols) fit(e, e->layout, cols, COLS);
	give_room(e);
	win_comp_pos(e);
	if (zoom) core_zoom(e);
}

/* ---- entering ---- */

/* win_enter_ext(): prevwin, then make w current and at least winwidth wide */
void win_enter(Editor *e, Win *w)
{
	if (w == e->win) return;
	if (e->win) core_unzoom(e);
	e->prev = e->win;
	e->win = w;
	e->buf = w->buf;
	win_check_cursor(w);
	/* win_enter_ext()'s changed_line_abv_curs(): the view is looked at
	   again with the window's real botline (review of PR 20, 6) */
	w->frame->s.topvalid = 0;
	/* (Neovim's "else if (w_height == 0)" is dead: winheight is at least 1) */
	e->layout->entered = 1;
	give_room(e);
}

/* ---- splitting ---- */

/* win_init(): the new window starts as a copy of the old one */
static void win_copy_view(Win *n, const Win *o);
static void win_init(Win *n, Win *o)
{
	win_copy_view(n, o);
	n->frame->s.wrow = o->frame->s.wrow;
	n->frame->s.fraction = o->frame->s.fraction;
	n->frame->s.prev_fraction_row = o->frame->s.prev_fraction_row;
	n->frame->s.vline = (size_t)-1;   /* w_valid = 0, w_valid_cursor not set */
	n->frame->s.bot = 1;              /* win_alloc(): w_botline 2; splitkeep=cursor copies none */
	n->frame->s.wrap = n->wrap;
	n->frame->s.allwrap = o->frame->s.allwrap;   /* win_copy_options() */
}

/* what win_init() copies of the window itself */
static void win_copy_view(Win *n, const Win *o)
{
	n->buf = o->buf;
	n->alt = o->alt;
	n->line = o->line; n->col = o->col; n->want = o->want;
	n->top = o->top; n->left = o->left;
	fold_free(n->fold);   /* SPC 5 m copies over a split's own copy */
	n->fold = o->fold ? fold_dup(o->fold, n) : NULL;   /* copyFoldingState() */
	n->wrap = o->wrap;
	n->conceal = o->conceal;   /* win_copy_options() */
	memcpy(n->jump, o->jump, (size_t)o->njump * sizeof o->jump[0]);   /* copy_jumplist() */
	n->njump = o->njump;
	n->jumpidx = o->jumpidx;
	n->pcmark = o->pcmark;                                            /* win_init() */
	n->changeidx = o->changeidx;
}

static void flatten(Editor *e, Frame *f);

/* win_split_ins(): new_wp is a window being moved (CTRL-W HJKL), else a new
   one is made; dir is the direction the moved window's frame was removed in,
   and to_flatten the frame left alone there, flattened only once the split
   cannot fail on room, so that a failed move can be undone */
static Win *split_ins(Editor *e, int size, int flags, Win *new_wp, int dir, Frame *to_flatten)
{
	Win *old = flags & WSP_TOP ? e->wins : flags & WSP_BOT ? NULL : e->win, *w = new_wp;
	if (flags & WSP_BOT) { old = e->wins; while (old->next) old = old->next; }
	sizes_changed(e);
	int vertical = flags & WSP_VERT, toplevel = flags & (WSP_TOP | WSP_BOT);
	/* the split is on axis a; the new window's separator or status line is 1 */
	int a = vertical ? COLS : ROWS, do_equal = 0, nsz = size, old_size = *wsize(old, a);
	Frame *of = old->frame;
	int mins = minsize(toplevel ? e->layout : of, NULL, a), avail = e->layout->size[a];
	if (!toplevel && e->layout->set) avail = of->size[a];   /* 'noequalalways': the room of the window split */
	else if (!toplevel)
		for (Frame *pf = of, *p = of->parent; p; pf = p, p = p->parent)
			if (p->layout == along(a))
				for (Frame *c = p->child; c; c = c->next) if (c != pf) mins += minsize(c, NULL, a);
	if (avail < WM + 1 + mins) { core_msg(e, "E36: Not enough room"); return NULL; }
	if (!nsz) nsz = old_size / 2;
	if (nsz > avail - mins - 1) nsz = avail - mins - 1;
	if (nsz < WM) nsz = WM;
	if (old_size - nsz - 1 < WM) do_equal = 1;
	win_set_fraction(old);
	if (fixed(of, a)) {   /* the room comes from the windows beside a tool pane, if they have it */
		win_setsize(e, old, old_size + nsz + 1, a);
		old_size = *wsize(old, a);
	}
	if (!do_equal && !e->layout->set && size == 0 && of->parent)
		for (Frame *c = of->parent->child; c; c = c->next)
			if (c->win && c->win != old && (*wsize(c->win, a) > nsz || *wsize(c->win, a) > old_size - nsz - 1)) {
				do_equal = 1;
				break;
			}
	/* splitbelow and splitright: the new window goes after the old one */
	int after = !(flags & (WSP_TOP | WSP_ABOVE));
	if (!new_wp) {
		if (!(w = calloc(1, sizeof *w)) || !(w->frame = frame_new(FR_LEAF))) {
			free(w);
			core_msg(e, "out of memory");
			return NULL;
		}
		w->frame->win = w;
		win_init(w, e->win);
	}
	win_append(e, after ? old : win_prev(e, old), w);
	if (to_flatten) {
		flatten(e, to_flatten);
		of = old->frame;
	}
	Frame *cur;
	int before;
	Frame *top = e->layout;
	if (toplevel) {
		if ((top->layout == FR_COL && !vertical) || (top->layout == FR_ROW && vertical)) {
			cur = top->child;
			if (flags & WSP_BOT) while (cur->next) cur = cur->next;
		} else cur = top;
		before = flags & WSP_TOP;
	} else {
		cur = of;
		before = !after;
	}
	int layout = vertical ? FR_ROW : FR_COL;
	if (!cur->parent || cur->parent->layout != layout) {
		/* cur becomes the parent of a copy of itself */
		Frame *c = frame_new(FR_LEAF);
		if (!c) { win_unlink(e, w); if (!new_wp) { fold_free(w->fold); free(w->frame); free(w); } core_msg(e, "out of memory"); return NULL; }
		*c = *cur;
		cur->layout = layout;
		c->parent = cur;
		c->next = c->prev = NULL;
		cur->child = c;
		cur->win = NULL;
		if (c->win) c->win->frame = c;
		else for (Frame *g = c->child; g; g = g->next) g->parent = c;
		if (cur == of) of = c;
		cur = c;
	}
	Frame *nf = w->frame;
	nf->parent = cur->parent;
	if (before) frame_insert(cur, nf);
	else frame_append(cur, nf);
	nf->s.fraction = old->frame->s.fraction;
	/* across the split (axis o) the new window takes old's place, or the
	   whole of cur at the top level */
	int o = !a;
	if (a == COLS) w->scroll = e->win->scroll;
	else nf->vsep = toplevel ? 0 : of->vsep;
	*wpos(w, o) = toplevel ? 0 : *wpos(old, o);
	win_new_size(e, w, toplevel ? cur->size[o] - edge(nf, o) : *wsize(old, o), o);
	nf->size[o] = cur->size[o];
	win_new_size(e, w, nsz, a);
	if (a == COLS) {
		nf->vsep = before ? 1 : of->vsep;
		of->vsep |= !before;
	}
	if (toplevel) {
		if (a == COLS && flags & WSP_BOT) set_vsep(e, cur, 1);
		new_size(e, cur, cur->size[a] - nsz - (a == ROWS ? STATUS : (flags & WSP_TOP) != 0), flags & WSP_TOP, a);
	} else win_new_size(e, old, old_size - (nsz + 1), a);
	if (before) { *wpos(w, a) = *wpos(old, a); *wpos(old, a) += nsz + 1; }
	else *wpos(w, a) = *wpos(old, a) + *wsize(old, a) + 1;
	fix_size(old, a);
	fix_size(w, a);
	if (toplevel) win_comp_pos(e);
	if (do_equal || dir)
		win_equal(e, w, 1, vertical ? (dir == 'v' ? 'b' : 'h') : (dir == 'h' ? 'b' : 'v'));
	int *opt = &p_wsz[a], keep = *opt;
	if (size) *opt = size;
	win_enter(e, w);
	*opt = keep;
	return w;
}

int core_split(Editor *e, int vertical, int size)
{
	return split_ins(e, size, vertical ? WSP_VERT : 0, NULL, 0, NULL) ? 0 : -1;
}

int core_pane(Editor *e, int *nr, ToolPane *p, int go)
{
	Buf *b = *nr ? core_buf_find(e, *nr) : NULL;
	long w = b ? core_buf_shown(e, *nr) : 0;
	if (w && go < 0) {   /* from the window: the one above took its room */
		int in = e->buf->nr == *nr;
		Win *from = e->win;
		if (core_win_goto(e, 'w', w) || core_close(e, 0)) return -1;
		return in || e->win == from ? 0 : core_win_goto(e, 'p', 1);
	}
	if (w && !go) return 0;
	if (w) return core_win_goto(e, 'w', w);
	int a = pane_axis(p);
	assert(a == ROWS || p->usual > 0);   /* a double click on its line gives it that */
	/* sizes set, a split has only the window's own room: a line's, make it more */
	if (a == ROWS && e->layout->set && e->win->h < 3) win_setsize(e, e->win, e->rows / 3, a);
	int room = p->how == 'H' ? e->cols : *wsize(e->win, a);
	int n = p->size ? p->size : p->usual ? p->usual : room / 2, most = room / 2 > room - 1 - ROOM[a] ? room / 2 : room - 1 - ROOM[a];
	if (!split_ins(e, n < most ? n : most, a == ROWS ? 0 : p->how == 'H' ? WSP_VERT | WSP_TOP : WSP_VERT, NULL, 0, NULL)) return -1;
	if (b ? core_buf_goto(e, *nr) : edit_split(e, "")) return -1;
	*nr = e->buf->nr;
	e->win->pane = p;
	if (!e->layout->set) core_equal(e);
	return go > 0 ? 0 : core_win_goto(e, 'p', 1);
}

/* ---- closing ---- */

/* frame_flatten(): a parent left with one child becomes that child */
static void flatten(Editor *e, Frame *f)
{
	if (f->next || f->prev) return;
	Frame *p = f->parent;
	p->layout = f->layout;
	p->child = f->child;
	for (Frame *c = f->child; c; c = c->next) c->parent = p;
	p->win = f->win;
	if (f->win) {
		p->win->frame = p;
		p->vsep = f->vsep;
		p->s = f->s;
	}
	free(f);
	Frame *g = p->parent;
	if (g && g->layout == p->layout) {
		/* p's children join g in p's place */
		if (g->child == p) g->child = p->child;
		p->child->prev = p->prev;
		if (p->prev) p->prev->next = p->child;
		for (Frame *c = p->child;; c = c->next) {
			c->parent = g;
			if (!c->next) {
				c->next = p->next;
				if (p->next) p->next->prev = c;
				break;
			}
		}
		free(p);
	}
	(void)e;
}

/* win_altframe(), winframe_find_altwin(): the frame that gets the closed
   window's space, one that is no tool pane if it can be */
static Frame *altframe(Frame *f)
{
	int a = f->parent->layout == along(COLS) ? COLS : ROWS;
	Frame *p = f->prev, *n = f->next, *to = p ? p : n;   /* splitbelow and splitright */
	if (p && n && fixed(p, a) && !fixed(n, a)) to = n;
	if (to->win && fixed(to, a))
		for (; p || n; p = p ? p->prev : p, n = n ? n->next : n) {
			if (p && !fixed(p, a)) return p;
			if (n && n->win && !fixed(n, a)) return n;
		}
	return to;
}

/* winframe_remove(); returns the window that got the space and sets *dir */
static Win *frame_take_out(Editor *e, Win *w, int *dir, Frame **alt)
{
	Frame *f = w->frame, *a = altframe(f);
	Win *top = frame2win(f->parent);
	int row = top->y, col = top->x;
	*dir = f->parent->layout == FR_COL ? 'v' : 'h';
	if (!f->vsep && f->parent->layout == FR_ROW && f->prev) set_vsep(e, f->prev, 0);
	frame_remove(f);
	int x = *dir == 'v' ? ROWS : COLS;
	new_size(e, a, a->size[x] + f->size[x], a == f->next, x);
	if (a != f->prev) comp_pos(f->parent, &row, &col);
	*alt = a;
	return frame2win(a);
}

static int one_window(Editor *e) { return !e->wins->next; }
static Tab *alt_tab(Editor *e);
static void tab_close_last(Editor *e, Tab *to, int enter);

static void win_forget(Editor *e, Win *w)
{
	/* win_free(): the entry loses its window; of two such entries only the
	   first is ever used, so the later one goes */
	for (int k = 0; k < 2; k++)
	for (Buf *b = k ? buf_unlisted() : e->bufs; b; b = b->next) {
		WinInfo **mine = NULL, **null = NULL, **p;
		size_t k = 0, km = 0, kn = 0;
		for (p = &b->wi; *p; p = &(*p)->next, k++)
			if ((*p)->win == w) { mine = p; km = k; }
			else if (!(*p)->win) { null = p; kn = k; }
		if (!mine) continue;
		(*mine)->win = NULL;
		if (null) {
			WinInfo **d = km > kn ? mine : null, *x = *d;
			*d = x->next;
			fold_free(x->fold);   /* free_wininfo() */
			free(x);
		}
	}
	if (e->prev == w) e->prev = NULL;
	fold_free(w->fold);
	free(w->frame);
	free(w);
}

static int quit_check(Editor *e, int force)
{
	Buf *was = e->buf;
	if (!force && core_modified(was)) {
		core_msg(e, "E37: No write since last change (add ! to override)");
		return -1;
	}
	for (int k = 0; k < 2; k++)
		for (Buf *b = k ? buf_unlisted() : e->bufs; b; b = b->next)
			if (core_modified(b) && b != was) {
				/* check_changed_any() goes to it; :q! drops only the
				   current buffer's changes (Davy, 2026-12-23) */
				if (!core_buf_enter(e, b) && force) core_buf_delete(e, was->nr, 1);
				core_msg(e, "E162: No write since last change for buffer \"%s\"", b->path ? b->path : "[No Name]");
				return -1;
			}
	return !force && sql_txn(e) ? -1 : 0;
}

/* win_close(): w goes; the window that gets its space becomes current if w
   was.  The caller makes sure w is not the last window. */
void win_close(Editor *e, Win *w)
{
	core_unzoom(e);
	Frame *parent = w->frame->parent, *alt;
	int dir, cur = w == e->win;
	core_wininfo_set(w->buf, w, 1);    /* close_buffer() remembers the cursor */
	Win *to = frame_take_out(e, w, &dir, &alt);
	/* core_pane()'s: back to the window before (CTRL-W p), as VS Code's
	   panels, not to the one that got the space */
	if (cur && w->pane && e->prev && e->prev != w) {
		Win *back = e->prev;
		e->prev = to;
		to = back;
	}
	Frame *f = w->frame;
	win_unlink(e, w);
	flatten(e, alt);
	w->frame = f;
	win_forget(e, w);
	if (cur) {
		e->win = to;
		e->buf = to->buf;
		win_check_cursor(to);
	}
	/* equalalways: only the closed window's frame if it holds the current window */
	if (one_window(e)) e->layout->set = 0;   /* nothing left of what was set */
	if (!e->layout->set) win_equal(e, e->win, e->win->frame->parent == parent, dir);
	if (cur) {
		Win *pw = e->prev;
		e->win = NULL;
		win_enter(e, to);
		e->prev = pw;
	}
}

int core_close(Editor *e, int force)
{
	Buf *b = e->buf;
	if (one_window(e) && e->tabs->next) tab_close_last(e, alt_tab(e), 1);
	else if (one_window(e)) {
		if (quit_check(e, force)) return -1;
		e->quit = 1;
		return 0;
	} else win_close(e, e->win);
	/* close_buffer(): :q! of a buffer's last window drops its changes */
	if (!force || !core_modified(b)) return 0;
	FOR_ALL_TAB_WINDOWS(e, w) if (w->buf == b) return 0;
	return core_buf_delete(e, b->nr, 1);
}

/* close_others(): every other window, from the first */
int core_only(Editor *e)
{
	for (Win *w = e->wins, *nx; w; w = nx) {
		nx = w->next;
		if (w != e->win) win_close(e, w);
	}
	return 0;
}

/* ---- moving between windows ---- */

/* win_vert_neighbor(), win_horz_neighbor(): the window count frames away,
   choosing among split frames by the cursor's screen position */
static Win *neighbor(Editor *e, Win *w, int vert, int back, long count)
{
	Frame *found = w->frame;
	int wrow, wcol;
	core_unzoom(e);   /* from its own place, not the zoomed one */
	win_cursor_pos(e, w, &wrow, &wcol);
	while (count--) {
		Frame *f = found, *nf;
		for (;;) {
			if (f == e->layout) return found->win;
			nf = back ? f->prev : f->next;
			if (f->parent->layout == (vert ? FR_COL : FR_ROW) && nf) break;
			f = f->parent;
		}
		for (;;) {
			if (nf->win) { found = nf; break; }
			f = nf->child;
			int o = vert ? COLS : ROWS;
			if (nf->layout == along(o))
				while (f->next && *wpos(frame2win(f), o) + f->size[o] <= *wpos(w, o) + (vert ? wcol : wrow))
					f = f->next;
			if (nf->layout == (vert ? FR_COL : FR_ROW) && back) while (f->next) f = f->next;
			nf = f;
		}
	}
	return found->win;
}

int core_win_goto(Editor *e, int how, long count)
{
	Win *w = NULL;
	switch (how) {
	case 'w': case 'W':
		if (one_window(e) && count != 1) return -1;
		if (count) for (w = e->wins; --count > 0 && w->next;) w = w->next;
		else if (how == 'W') { if (!(w = win_prev(e, e->win))) for (w = e->wins; w->next;) w = w->next; }
		else if (!(w = e->win->next)) w = e->wins;
		break;
	case 'h': case 'l': w = neighbor(e, e->win, 0, how == 'h', count ? count : 1); break;
	case 'k': case 'j': w = neighbor(e, e->win, 1, how == 'k', count ? count : 1); break;
	case 't': w = e->wins; break;
	case 'b': for (w = e->wins; w->next;) w = w->next; break;
	case 'p': if (!(w = e->prev)) return -1; break;
	}
	if (!w) return -1;
	win_enter(e, w);
	return 0;
}

/* core.h; mouse_find_win_inner() */
Win *core_mouse_win(Editor *e, int *row, int *col)
{
	*row -= e->layout->top;
	if (*row < 0) return NULL;
	if (e->layout->zoom) return e->win;
	Frame *f = e->layout;
	while (f->layout != FR_LEAF) {
		int a = f->layout == FR_ROW ? COLS : ROWS, *v = a == COLS ? col : row;
		for (f = f->child; f->next && *v >= f->size[a]; f = f->next) *v -= f->size[a];
	}
	return f->win;
}

/* win_exchange() */
static void exchange(Editor *e, long count)
{
	Win *cw = e->win;
	Frame *f;
	if (count) for (f = cw->frame->parent->child; f && --count > 0;) f = f->next;
	else f = cw->frame->next ? cw->frame->next : cw->frame->prev;
	if (!f || !f->win || f->win == cw) return;
	Win *w = f->win, *w2 = win_prev(e, cw);
	Frame *f2 = cw->frame->prev;
	if (win_prev(e, w) != cw) {
		win_unlink(e, cw);
		frame_remove(cw->frame);
		win_append(e, win_prev(e, w), cw);
		frame_insert(f, cw->frame);
	}
	if (w != w2) {
		win_unlink(e, w);
		frame_remove(w->frame);
		win_append(e, w2, w);
		if (!f2) frame_insert(w->frame->parent->child, w->frame);
		else frame_append(f2, w->frame);
	}
	int t = cw->frame->vsep;
	cw->frame->vsep = w->frame->vsep;
	w->frame->vsep = t;
	for (int a = ROWS; a <= COLS; a++) { fix_size(cw, a); fix_size(w, a); }
	win_comp_pos(e);
	win_enter(e, w);
}

/* win_rotate() */
static int rotate(Editor *e, int up, long count)
{
	for (Frame *f = e->win->frame->parent->child; f; f = f->next)
		if (!f->win) { core_msg(e, "E443: Cannot rotate when another window is split"); return -1; }
	while (count--) {
		Frame *f;
		Win *w1, *w2;
		if (up) {                  /* the first becomes the last */
			f = e->win->frame->parent->child;
			w1 = f->win;
			win_unlink(e, w1);
			frame_remove(f);
			Frame *l = f->parent->child;
			while (l->next) l = l->next;
			win_append(e, l->win, w1);
			frame_append(l, f);
			w2 = l->win;
		} else {                   /* the last becomes the first */
			for (f = e->win->frame; f->next;) f = f->next;
			w1 = f->win;
			w2 = win_prev(e, w1);
			win_unlink(e, w1);
			frame_remove(f);
			win_append(e, win_prev(e, f->parent->child->win), w1);
			frame_insert(f->parent->child, f);
		}
		int t = w2->frame->vsep;
		w2->frame->vsep = w1->frame->vsep;
		w1->frame->vsep = t;
		for (int a = ROWS; a <= COLS; a++) { fix_size(w1, a); fix_size(w2, a); }
		win_comp_pos(e);
	}
	return 0;
}

/* win_splitmove(): CTRL-W H J K L, where a count is the new size; or w beside
   window to, half of it (not Neovim's own height for a window above or below) */
static int splitmove(Editor *e, Win *w, Win *to, int flags, int size)
{
	Win *cur = e->win, *prev = win_prev(e, w);
	int h = w->h, dir;
	Frame *alt, *f = w->frame;
	frame_take_out(e, w, &dir, &alt);
	win_unlink(e, w);
	win_comp_pos(e);
	if (to) e->win = to;
	/* curwin stays w, so win_enter() does nothing and 'winheight' /
	   'winwidth' do not apply (measured: 7 CTRL-W K gives the equalized
	   6 lines, in 15 rows) */
	/* sizes set by hand stay: no win_equal() after a drop */
	if (!split_ins(e, size, flags, w, to && e->layout->set ? 0 : dir, alt)) {
		/* winframe_restore(): the frame back where it was, the room back */
		if (f->prev) frame_append(f->prev, f);
		else frame_insert(f->next, f);
		if (!f->vsep && f->parent->layout == FR_ROW && f->prev) set_vsep(e, f->prev, 1);
		int a = dir == 'v' ? ROWS : COLS;
		new_size(e, alt, alt->size[a] - f->size[a], alt == f->next, a);
		win_comp_pos(e);
		win_append(e, prev, w);
		e->win = cur;
		return -1;
	}
	if (!to && !size && !(flags & WSP_VERT)) {
		win_setsize(e, w, h, ROWS);
		if (!e->layout->set) win_equal(e, e->win, e->win == w, 'v');
	}
	return 0;
}

int core_win_move(Editor *e, int how, long count)
{
	if (one_window(e)) return 0;
	sizes_changed(e);
	switch (how) {
	case 'x': exchange(e, count); return 0;
	case 'r': case 'R': return rotate(e, how == 'R', count ? count : 1);
	case 'H': return splitmove(e, e->win, NULL, WSP_VERT | WSP_TOP, (int)count);
	case 'L': return splitmove(e, e->win, NULL, WSP_VERT | WSP_BOT, (int)count);
	case 'K': return splitmove(e, e->win, NULL, WSP_TOP, (int)count);
	case 'J': return splitmove(e, e->win, NULL, WSP_BOT, (int)count);
	}
	return -1;
}

void core_carry(Editor *e, int row, int col)
{
	Win *t = core_mouse_win(e, &row, &col);
	e->onto = NULL;
	if (!t || t == e->carry || row > t->h) return;
	/* how far from each side, in 1 / (2 h w) of the window */
	int h = t->h + 1, w = t->w + 1, d[] = { (2 * col + 1) * h, (2 * (h - row) - 1) * w, (2 * row + 1) * w, (2 * (w - col) - 1) * h }, s = 0;
	for (int i = 1; i < 4; i++) if (d[i] < d[s]) s = i;
	e->onto = t;
	e->dock = 2 * d[s] < h * w ? "HJKL"[s] : 'x';
}

void core_drop(Editor *e)
{
	Win *w = e->carry, *t = e->onto, *two[] = { w, t };
	int d = e->dock, a = d == 'H' || d == 'L' ? COLS : ROWS;
	sizes_changed(e);
	if (d != 'x') {
		splitmove(e, w, t, (a == COLS ? WSP_VERT : 0) | (d == 'H' || d == 'K' ? WSP_ABOVE : 0), w->pane && pane_axis(w->pane) == a ? *wsize(w, a) : 0);
		return;
	}
	/* each takes the other's place, size and turn in the window order */
	Frame *f = w->frame, *g = t->frame;
	Win **p = win_link(e, w), **q = win_link(e, t), *n;
	*p = t; *q = w;
	n = w->next; w->next = t->next; t->next = n;
	WinState s = f->s;
	f->s = g->s; g->s = s;
	f->win = t; t->frame = f;
	g->win = w; w->frame = g;
	int size[2];
	for (int i = 0; i < 2; i++) if (two[i]->pane) size[i] = *wsize(two[i], pane_axis(two[i]->pane));
	for (int i = 0; i < 2; i++)
		for (a = ROWS; a <= COLS; a++) win_new_size(e, two[i], two[i]->frame->size[a] - edge(two[i]->frame, a), a);
	win_comp_pos(e);
	/* but a tool pane keeps its size, where windows beside it can have the rest */
	for (int i = 0; i < 2; i++)
		if (two[i]->pane && two[i]->frame->parent->layout == along(a = pane_axis(two[i]->pane))) win_setsize(e, two[i], size[i], a);
	win_enter(e, w);
}

/* ---- sizes ---- */

/* frame_new_height() on the top frame with set_ch: the command line takes
   what the windows give up (command_height()) */
static void top_new_height(Editor *e, int height)
{
	Frame *t = e->layout;
	int ch = cmdheight(e), nch = ch + t->size[ROWS] - height;
	if (nch < 1) nch = 1;
	if (nch != ch) {
		/* command_height(): the last full-width frame gives or takes the lines */
		Frame *f = e->wins->frame;
		Win *l = e->wins;
		while (l->next) l = l->next;
		f = l->frame;
		while (f->size[COLS] != e->cols && f->parent) f = f->parent;
		int old = ch;
		while (nch > old && f) {
			int h = nch - old < f->size[ROWS] - minsize(f, NULL, ROWS) ? nch - old : f->size[ROWS] - minsize(f, NULL, ROWS);
			new_size(e, f, f->size[ROWS] - h, 0, ROWS);
			for (Frame *p = f->parent; p; p = p->parent) p->size[ROWS] -= h;
			old += h;
			f = f->prev;
		}
		if (nch < old && f) {
			new_size(e, f, f->size[ROWS] + old - nch, 0, ROWS);
			for (Frame *p = f->parent; p; p = p->parent) p->size[ROWS] += old - nch;
		}
		ch = nch < old ? nch : old;   /* E36 keeps what could be taken */
		/* setting 'cmdheight' sets w_set_curswant, as for 'wrap' (measured:
		   5l j CTRL-W - k, review of PR 20, 2) */
		if (e->win->want != WANT_EOL) core_set_want(e);
	}
	if (height > e->rows - ch - e->layout->top) height = e->rows - ch - e->layout->top;   /* ROWS_AVAIL */
	new_size(e, t, height, 0, ROWS);
}

/* frame_setheight(), frame_setwidth(): only a height can take lines from
   the command line */
static void setsize(Editor *e, Frame *cur, int size, int a)
{
	if (cur->size[a] == size) return;
	if (!cur->parent) { if (a == ROWS && size > 0) top_new_height(e, size); return; }
	if (cur->parent->layout != along(a)) {
		int m = minsize(cur->parent, NULL, a);
		setsize(e, cur->parent, size > m ? size : m, a);
		return;
	}
	/* a frame as tall as ROWS_AVAIL or as wide as Columns has no parent to grow */
	int room = 0, room_cmdline = 0, panes = 0, full = a == ROWS ? e->cols : e->layout->size[ROWS];
	for (int run = 1; run <= 2; run++) {
		room = panes = 0;
		for (Frame *f = cur->parent->child; f; f = f->next) {
			room += f->size[a];
			if (f != cur) room -= minsize(f, NULL, a);
			if (f != cur && f->win && fixed(f, a)) panes += f->size[a];
		}
		if (a == ROWS && cur->size[COLS] == e->cols) {
			Win *l = e->wins;
			while (l->next) l = l->next;
			room_cmdline = e->rows - cmdheight(e) - (l->y + l->h + STATUS);
			if (room_cmdline < 0) room_cmdline = 0;
		} else room_cmdline = 0;
		if (size <= room + room_cmdline) break;
		if (run == 2 || cur->size[!a] >= full) { size = room + room_cmdline; break; }
		setsize(e, cur->parent, size + minsize(cur->parent, NULL, a) - WM - 1, a);
	}
	int take = size - cur->size[a];
	/* what the tool panes keep: less where the rest has not enough, nothing
	   where they alone can take what this one gives up */
	if (size > room + room_cmdline - panes) panes = room + room_cmdline - size;
	if (take < 0 && room - cur->size[a] < panes + (a == ROWS)) panes = 0;
	if (take > 0 && room_cmdline > 0) {
		if (room_cmdline > take) room_cmdline = take;
		take -= room_cmdline;
		e->layout->size[ROWS] += room_cmdline;
	}
	new_size(e, cur, size, 0, a);
	for (int run = 0; run < 2; run++)
		for (Frame *f = run ? cur->prev : cur->next; f && take; f = run ? f->prev : f->next) {
			int m = minsize(f, NULL, a);
			if (panes > 0 && f->win && fixed(f, a)) {
				if (panes >= f->size[a]) { panes -= f->size[a]; continue; }
				if (f->size[a] - panes > take) panes = f->size[a] - take;
				if (panes < m) panes = m;   /* (Neovim's gets 0 lines) */
				take -= f->size[a] - panes;
				new_size(e, f, panes, 0, a);
				panes = 0;
			} else if (f->size[a] - take < m) { take -= f->size[a] - m; new_size(e, f, m, 0, a); }
			else { new_size(e, f, f->size[a] - take, 0, a); take = 0; }
		}
}

/* win_setheight_win(), win_setwidth_win(): every caller passes curwin */
static void win_setsize(Editor *e, Win *w, int size, int a)
{
	if (size < WM) size = WM;
	setsize(e, w->frame, size + edge(w->frame, a), a);
	win_comp_pos(e);
}

/* a size set by hand along a: the tool panes that are f, or beside each other in it, open with it from now on */
static void pane_keep(Frame *f, int a)
{
	if (f->win && fixed(f, a)) f->win->pane->size = *wsize(f->win, a);
	else if (f->layout != along(a)) for (f = f->child; f; f = f->next) pane_keep(f, a);
}

void core_resize(Editor *e, int vertical, long n, int set)
{
	Win *w = e->win;
	if (n > 100000) n = 100000;
	if (n < -100000) n = -100000;
	int a = vertical ? COLS : ROWS;
	core_unzoom(e);
	e->layout->set |= !one_window(e);
	win_setsize(e, w, set ? (n ? (int)n : a == COLS ? e->cols : e->rows - 1) : *wsize(w, a) + (int)n, a);
	pane_keep(w->frame, a);
}

void core_equal(Editor *e)
{
	core_unzoom(e);
	e->layout->set = 0;
	win_equal(e, NULL, 0, 'b');
}

/* ---- dragging a line ---- */

/* core_int.h */
Frame *line_frame(const Editor *e, const Win *w, int vertical)
{
	if (e->layout->zoom) return NULL;
	Frame *f = w->frame;
	while (f && !(f->next && f->parent->layout == along(vertical ? COLS : ROWS))) f = f->parent;
	return f;
}

void core_drag_start(Editor *e, Win *w, int vertical, int even)
{
	Frame *f = e->drag = line_frame(e, w, vertical);
	if (!f) return;
	if (even) {
		Win *t = frame2win(f->parent);
		for (Frame *c = f; c && c != f->next->next; c = c->next)   /* a tool pane gets its usual size */
			if (c->win && fixed(c, vertical)) c->win->pane->size = 0, win_setsize(e, c->win, c->win->pane->usual, vertical);
		equal_rec(e, e->win, 0, f->parent, vertical ? 'h' : 'v', (int[2]){ t->y, t->x }, f->parent->size);
		win_comp_pos(e);
		let_go(e);   /* even already, no size changed */
	} else if (!e->layout->fitted) keep(e->layout);
}

/* win_drag_status_line(), win_drag_vsep_line(): the frame on one side of
   the line grows, those on the other shrink to their minimum, the nearest
   first; but from the sizes at the press, not the last drag's */
void core_drag(Editor *e, int by)
{
	Frame *f = e->drag;
	if (!f || (!by && e->layout->fitted)) return;   /* held still: the sizes for the larger screen stay */
	if (e->layout->fitted) keep(e->layout);
	e->layout->fitted = 0;
	e->layout->set |= by != 0;
	int a = f->parent->layout == FR_ROW ? COLS : ROWS, back = by < 0, left = back ? -by : by;
	for (Frame *c = back ? f : f->next; c; c = back ? c->prev : c->next) {
		int g = c->was[a] - minsize(c, NULL, a);
		if (g > left) g = left;
		fit(e, c, c->was[a] - g, a);
		left -= g;
	}
	left = (back ? -by : by) - left;
	for (Frame *c = back ? f->next : f; c; c = back ? c->next : c->prev, left = 0) fit(e, c, c->was[a] + left, a);
	win_comp_pos(e);
}

void core_drag_end(Editor *e)
{
	Frame *f = e->drag;
	let_go(e);
	if (!f || e->layout->fitted) return;   /* fitted: it did not move */
	int a = f->parent->layout == FR_ROW ? COLS : ROWS;
	if (f->size[a] != f->was[a]) pane_keep(f, a), pane_keep(f->next, a);
}

/* ---- tab pages (window.c), each in its own OS window (Emacs's frames) ---- */

static int tab_ids;               /* Tab.id: never reused, so the backend's handle stays unique */

Win *tab_firstwin(const Editor *e, const Tab *t) { return t == e->tab ? e->wins : t->wins; }

/* leave_tabpage() and use_tabpage(), without what goto_tabpage_tp() adds:
   drawing another tab page and closing its windows look at it this way */
void tab_use(Editor *e, Tab *t)
{
	let_go(e);
	Tab *o = e->tab;
	o->win = e->win; o->prev = e->prev; o->wins = e->wins; o->layout = e->layout;
	o->rows = e->rows; o->cols = e->cols;
	e->tab = t;
	e->win = t->win; e->prev = t->prev; e->wins = t->wins; e->layout = t->layout;
	e->rows = t->rows; e->cols = t->cols;
	e->buf = e->win->buf;
}

int tab_first(Editor *e)
{
	tab_ids = 1;
	if (!(e->tab = e->tabs = calloc(1, sizeof *e->tab))) return -1;
	e->tab->key = 'a';
	return 0;
}

/* The first letter no tab page has, f, m, n and o being SPC 5's own keys;
   0 when all 22 are taken */
static char free_key(const Editor *e)
{
	for (const char *c = "abcdeghijklpqrstuvwxyz"; *c; c++) {
		const Tab *t = e->tabs;
		while (t && t->key != *c) t = t->next;
		if (!t) return *c;
	}
	return 0;
}

void tab_free_all(Editor *e)
{
	for (Tab *t = e->tabs, *nx; t; t = nx) {
		nx = t->next;
		if (t != e->tab) {
			for (Win *w = t->wins, *wn; w; w = wn) { wn = w->next; fold_free(w->fold); free(w); }
			layout_free(t->layout);
		}
		free(t);
	}
}

/* enter_tabpage(): the tab page's window as win_enter_ext() with
   WEE_CURWIN_INVALID, its previous window kept */
void core_tab_enter(Editor *e, Tab *t)
{
	int rows = e->rows, cols = e->cols;
	if (t == e->tab) return;
	tab_use(e, t);
	Win *w = e->win, *pw = e->prev;
	e->win = NULL;
	win_enter(e, w);
	e->prev = pw;
	/* then the terminal's one screen keeps its size, and the tabline may
	   have come or gone (win_new_screen_rows(), win_new_screen_cols()) */
	if (e->tabline) layout_resize(e, rows, cols);
}

/* alt_tabpage(): the next tab page, or the one before the last */
static Tab *alt_tab(Editor *e)
{
	if (e->tab->next) return e->tab->next;
	Tab *t = e->tabs;
	while (t->next != e->tab) t = t->next;
	return t;
}

/* close_last_window_tabpage(): the current tab page's only window and the
   tab page go; to becomes current, entered (goto_tabpage_tp()) or, back
   from closing another tab page, as it was */
static void tab_close_last(Editor *e, Tab *to, int enter)
{
	Tab *t = e->tab, **p = &e->tabs;
	Win *w = e->win;
	core_wininfo_set(w->buf, w, 1);    /* close_buffer() remembers the cursor */
	if (enter) core_tab_enter(e, to);
	else tab_use(e, to);
	while (*p != t) p = &(*p)->next;
	*p = t->next;
	win_forget(e, w);                  /* its frame is the tab page's layout */
	free(t);
	layout_resize(e, e->rows, e->cols);   /* win_close_othertab(): the tabline may go */
}

/* win_new_tabpage() after the current one: one window copied from the
   current one, as win_alloc_firstwin(oldwin) */
static int tab_new(Editor *e)
{
	Tab *t = calloc(1, sizeof *t);
	Win *w = calloc(1, sizeof *w), *o = e->win;
	int ch = cmdheight(e);
	if (!t || !w) { free(t); free(w); core_msg(e, "out of memory"); return -1; }
	t->id = tab_ids++;
	t->key = free_key(e);
	t->next = e->tab->next;
	e->tab->next = t;
	t->win = t->wins = w;
	t->rows = e->rows;
	t->cols = e->cols;
	tab_use(e, t);
	layout_init(e, w, ch);
	if (!e->layout) { core_msg(e, "out of memory"); return -1; }
	win_init(w, o);
	/* win_alloc_firstwin() sizes the window without a status line, and
	   last_status() then takes one through win_new_height(): the cursor
	   keeps its fraction of the window (measured: :tab split of a narrow
	   window scrolls as nvim's does).  Known difference: when the command
	   line leaves the window no room for a status line, Neovim gives E36
	   and draws none; here it keeps one (core_screens seeds 14 and 16) */
	e->buf = w->buf;
	w->h += STATUS;
	win_new_height(e, w, w->h - STATUS);
	/* curwin is set, not entered: no win_enter_ext(), so no 'winheight' */
	e->prev = NULL;
	return 0;
}

/* ex_splitview() gives the window left the new buffer as its alternate
   only when win_valid(), which looks in the current tab page: never here */
int core_tabnew(Editor *e, const char *path)
{
	return tab_new(e) ? -1 : path ? edit_split(e, path) : 0;
}

int core_tabclose(Editor *e, Tab *t)
{
	Tab *cur = e->tab;
	if (!e->tabs->next) { core_msg(e, "E784: Cannot close last tab page"); return -1; }
	if (!t) t = cur;
	/* tabpage_close(): the other windows first, then the last one */
	if (t != cur) tab_use(e, t);
	core_only(e);
	tab_close_last(e, t == cur ? alt_tab(e) : cur, t == cur);
	return 0;
}

int core_tabonly(Editor *e)
{
	while (e->tabs->next) core_tabclose(e, e->tabs == e->tab ? e->tabs->next : e->tabs);
	return 0;
}

int core_win_to_tab(Editor *e, int n)
{
	Win *wp = e->win;
	Tab *old = e->tab, *to = NULL;
	if (!n) {
		/* do_window() 'T': a new tab page with a copy, then the window goes */
		if (one_window(e)) { core_msg(e, "Already only one window"); return 0; }
		if (tab_new(e)) return -1;
		to = e->tab;
	} else {
		/* SPC 5 m {n} (DESIGN.md, New approaches): a split in tab page n
		   takes the window's view, then the window goes */
		to = e->tabs;
		while (to && --n > 0) to = to->next;
		if (!to || to == old) return -1;
		core_tab_enter(e, to);
		if (core_split(e, 0, 0)) { core_tab_enter(e, old); return -1; }
		win_copy_view(e->win, wp);
		e->win->frame->s.vline = (size_t)-1;
		e->buf = wp->buf;
	}
	tab_use(e, old);
	if (one_window(e)) tab_close_last(e, to, 1);
	else { win_close(e, wp); core_tab_enter(e, to); }
	return 0;
}

/* close_windows()'s other tab pages: their windows on b close, and a tab
   page left without one closes */
void close_othertabs(Editor *e, Buf *b)
{
	Tab *cur = e->tab;
	for (Tab *t = e->tabs, *nx; t; t = nx) {
		nx = t->next;
		if (t == cur) continue;
		tab_use(e, t);
		for (Win *w = e->wins, *wn; w; w = wn) {
			wn = w->next;
			if (w->buf != b) continue;
			if (one_window(e)) { tab_close_last(e, cur, 0); break; }
			win_close(e, w);
		}
		if (e->tab != cur) tab_use(e, cur);
	}
}
