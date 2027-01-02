/* The left button and the wheel in Normal, Visual and Insert mode: Neovim 0.12's
   mouse.c (do_mouse(), jump_to_mouse(), check_multiclick()) with its
   defaults 'mouse' nvi, 'mousemodel' popup_setpos, 'mousetime' 500 and
   'selection' inclusive.  No modifier key reaches here, so Ctrl, Shift and
   Alt clicks, the middle and right buttons, the tabline and folds are not
   built.  A status line or separator is dragged by core_drag(), a
   window by the name on its status line by core_carry().  The wheel scrolls
   the window under it (do_mousescroll()); Shift and Ctrl with it, a page,
   are not built. */
#include "k.h"
#include "loop.h"

enum { MOUSE_FOCUS = 1, MOUSE_MAY_VIS = 2, MOUSE_DID_MOVE = 4, MOUSE_MAY_STOP_VIS = 8, MOUSE_RELEASED = 16 };
enum { IN_UNKNOWN, IN_BUFFER, IN_STATUS_LINE, IN_SEP_LINE, CURSOR_MOVED = 0x100 };

static int got_click;          /* a press came, so drags and the release count */
static int clicks;             /* check_multiclick()'s orig_num_clicks */
static Pos orig_cursor;        /* where a multi-click selection began */
static int press_row, press_col;   /* the cell of the last press */
static int did_drag, status_off, sep_off, prev_row = -1, prev_col = -1;

/* check_multiclick(): a press on the cell of the last mouse key within
   'mousetime' of the last press is one more click, up to 4; drags and
   releases keep the count, the wheel's keys are not seen */
static int mrow = -1, mcol = -1;   /* mouse_row, mouse_col: the cell of the last mouse key, the wheel's too */
static int orow = -1, ocol = -1;   /* orig_mouse_row, orig_mouse_col: without the wheel's */
static long long t0;               /* the last press */
static void multiclick(int row, int col, int press)
{
	if (press) {
		long long t = loop_now();
		clicks = row == orow && col == ocol && t - t0 < 500000000LL && clicks != 4 ? clicks + 1 : 1;
		t0 = t;
	}
	mrow = orow = row;
	mcol = ocol = col;
}

/* k.h: a fresh session's mouse, so a fuzz input replays alone */
void mouse_reset(void)
{
	got_click = clicks = did_drag = status_off = sep_off = 0;
	prev_row = prev_col = mrow = mcol = orow = ocol = -1;
	t0 = 0;
}

/* get_mouse_class(): blanks 0, word characters 2, the operator
   characters - + * / % < > & | ^ ! = 1 (so "->" and "+=" go together), any
   other ASCII character its own class, others utf_class() */
static int mouse_class(Pos p)
{
	int c = gchar(p);
	if (c >= 0x80) return cls_of(c);
	if (c == ' ' || c == '\t') return 0;
	if (cls_of(c) == 2) return 2;
	return has("-+*/%<>&|^!=", c) ? 1 : c;
}

static void find_start_of_word(Pos *pos)
{
	int cls = mouse_class(*pos);
	while (pos->col > 0) {
		Pos p = { pos->lnum, head(ml_get(pos->lnum), pos->col - 1), 0 };
		if (mouse_class(p) != cls) break;
		*pos = p;
	}
}

static void find_end_of_word(Pos *pos)
{
	int cls = mouse_class(*pos);
	for (long n = ml_len(pos->lnum); pos->col < n;) {
		Pos p = { pos->lnum, pos->col + clen(ml_get(pos->lnum), n, pos->col), 0 };
		if (mouse_class(p) != cls) break;
		*pos = p;
	}
}

/* jump_to_mouse() for the left button at row, col of the screen */
static int jump_to_mouse(int row, int col, int flags, int *inclusive)
{
	if (flags & MOUSE_RELEASED) {
		/* a status line pressed and let go without a drag focuses its window */
		if ((status_off || sep_off) && !did_drag) flags &= ~(MOUSE_FOCUS | MOUSE_DID_MOVE);
		did_drag = 0;
		if (E->onto) {
			Win *w = W;
			end_visual_mode();
			core_drop(E);
			return W == w ? IN_STATUS_LINE : IN_STATUS_LINE | CURSOR_MOVED;
		}
		core_drag_end(E);
	}
	if ((flags & MOUSE_DID_MOVE) && prev_row == row && prev_col == col) {
		if (status_off) return IN_STATUS_LINE;
		if (sep_off) return IN_SEP_LINE;
		if (flags & MOUSE_MAY_STOP_VIS) end_visual_mode();
		return IN_BUFFER;
	}
	prev_row = row;
	prev_col = col;
	int r = row, c = col;
	Win *wp = core_mouse_win(E, &r, &c), *old_curwin = W;
	if (!wp) return IN_UNKNOWN;
	Pos old_cursor = cur();
	if (!(flags & MOUSE_FOCUS)) {
		status_off = r >= wp->h ? r - wp->h + 1 : 0;
		sep_off = c >= wp->w ? c - wp->w + 1 : 0;
		/* the corner of a status line and a separator is the status
		   line's when a window to the right continues it (stl_connected();
		   every status line here is) */
		if (status_off && sep_off) sep_off = 0;
		int line = status_off || sep_off, release = flags & MOUSE_RELEASED;
		/* a double click makes the windows along a separator equal; a press
		   where a quick drag ended is none, though its count is 2.  Its
		   release is a drag's: the line may have left the pointer */
		int twice = line && clicks == 2 && row == press_row && col == press_col;
		/* an operator's motion holds nothing: its release is ignored */
		if (got_click && status_off && !twice && (unsigned)(c - wp->name) < (unsigned)wp->namew) E->carry = wp;
		else if (got_click && line) core_drag_start(E, wp, sep_off, (did_drag = twice) && sep_off);
		if (status_off && twice) core_zoom(E);
		if (!release) press_row = row, press_col = col;
		if (VIsual_active && (wp->buf != B || (!line && (flags & MOUSE_MAY_STOP_VIS)))) end_visual_mode();
		if ((!line || release) && wp != W) {   /* win_enter() returns for curwin */
			long n = 1;
			for (Win *w = E->wins; w != wp; w = w->next) n++;
			Pos oc = cur();
			core_win_goto(E, 'w', n);
			/* win_goto(): Visual mode (kept only on the same buffer) goes
			   on with the cursor of the window left */
			if (VIsual_active) setcur(oc);
		}
		if (status_off) return W == old_curwin ? IN_STATUS_LINE : IN_STATUS_LINE | CURSOR_MOVED;
		if (sep_off) return W == old_curwin ? IN_SEP_LINE : IN_SEP_LINE | CURSOR_MOVED;
	} else if (E->carry) {
		core_carry(E, row, col);
		did_drag |= E->onto || row != press_row;   /* a pointer that slips along the name still clicks it */
		return IN_STATUS_LINE;
	} else if (status_off || sep_off) {
		/* a drag off the line pressed counts even where the line cannot
		   go: its release then leaves the cursor and the window alone */
		int by = status_off ? row - press_row : col - press_col;
		did_drag |= by;
		core_drag(E, by);
		return status_off ? IN_STATUS_LINE : IN_SEP_LINE;
	} else {
		if (flags & MOUSE_MAY_STOP_VIS) end_visual_mode();
		r = row - W->y;
		c = col - W->x;
	}
	size_t line, v;
	core_mouse_pos(E, r, c, &line, &v);
	/* Visual mode starts before coladvance() moves the cursor */
	if ((flags & MOUSE_MAY_VIS) && !VIsual_active) {
		VIsual = old_cursor;
		VIsual_active = 1;
		VIsual_reselect = 1;
	}
	W->line = line;
	W->want = v;
	set_curswant = W->set_want = 0;   /* w_set_curswant is the window's: a wheel over it while not current set it */
	coladvance((long)v);
	if (inclusive) *inclusive = vcol_of((long)line, (long)W->col) < (long)v;   /* coladvance() failed: past the end */
	return W != old_curwin || W->line != (size_t)old_cursor.lnum || W->col != (size_t)old_cursor.col ? IN_BUFFER | CURSOR_MOVED : IN_BUFFER;
}

/* handle_mouse_event() keeps the cell to the screen */
static int screen_row(int k) { return mouse_row(k) < E->rows ? mouse_row(k) : E->rows - 1; }
static int screen_col(int k) { return mouse_col(k) < E->cols ? mouse_col(k) : E->cols - 1; }

/* k.h; nv_mousescroll(), ins_mousescroll() and do_mousescroll() with
   'mousescroll' "ver:3,hor:6", Neovim's default */
int do_mousescroll(Oparg *oap, int k)
{
	int what = mouse_what(k), row = screen_row(k), col = screen_col(k);
	mrow = row, mcol = col;   /* where "." puts a click again */
	Win *w = core_mouse_win(E, &row, &col);
	Pos p = cur();
	/* Insert mode's completion popup keeps its window still */
	if (!w || (!oap && w == W && E->npum)) return 0;
	long left = (long)w->left + (what == KEY_WHEEL_RIGHT ? 6 : -6);
	if (what == KEY_WHEEL_UP || what == KEY_WHEEL_DOWN) {
		if (!oap || !checkclearop(oap)) core_wheel(E, w, 0, what == KEY_WHEEL_DOWN ? 3 : -3);   /* nv_scroll_line() */
	} else if (core_wheel(E, w, 1, left < 0 ? 0 : left)) {
		if (w == W) set_curswant = 1;
		else w->set_want = 1;
	}
	return W->line != (size_t)p.lnum || W->col != (size_t)p.col;
}

/* k.h; do_mouse() */
int do_mouse(Oparg *oap, int k)
{
	int what = mouse_what(k), is_click = what == KEY_MOUSE_LEFT, is_drag = what == KEY_MOUSE_DRAG;
	int row = screen_row(k), col = screen_col(k);
	/* the cell and the count come with a key from the window (mouse_row,
	   check_multiclick() in os/input.c), so a click "." stuffs again is
	   one click where the mouse was last */
	if (key_stuffed) row = mrow, col = mcol;
	else multiclick(row, col, is_click);
	int n = key_stuffed ? 1 : clicks;
	if (is_click) core_drag_end(E), got_click = 1;   /* a release may have been lost */
	else {
		if (!got_click) return 0;    /* a drag or release without its press */
		if (!is_drag) got_click = 0;
	}
	int flags = is_click ? 0 : MOUSE_FOCUS | MOUSE_DID_MOVE;
	Win *old_curwin = W;
	if (E->mode == MODE_NORMAL || E->mode == MODE_INSERT) flags |= is_click ? (VIsual_active ? MOUSE_MAY_STOP_VIS : 0) : MOUSE_MAY_VIS;
	/* the press was an operator's motion (d<LeftMouse>): its drag and
	   release are ignored */
	if (!is_drag && oap && oap->op_type != OP_NOP) {
		got_click = 0;
		oap->motion_type = MCHAR;
	}
	if (!is_click && !is_drag) flags |= MOUSE_RELEASED;
	int old_active = VIsual_active;
	flags = jump_to_mouse(row, col, flags, oap ? &oap->inclusive : NULL);
	int in_status_line = (flags & 0xff) == IN_STATUS_LINE, in_sep_line = (flags & 0xff) == IN_SEP_LINE;
	if (in_status_line && is_click) return 0;   /* no click definitions in a status line */
	if (W != old_curwin && oap && oap->op_type != OP_NOP) clearop(oap);
	/* while dragging, 'scrolloff' 0, or 1 on the screen's first row so the
	   text can scroll down */
	if (VIsual_active && is_drag) E->dragging = row == 0 ? 2 : 1;
	if (E->mode == MODE_INSERT && VIsual_active) stuff_key(15);   /* Visual mode from Insert mode: CTRL-O */
	if (in_status_line || in_sep_line) {
	} else if (n > 1 && (E->mode == MODE_NORMAL || E->mode == MODE_INSERT)) {
		if (is_click || !VIsual_active) {
			if (VIsual_active) orig_cursor = VIsual;
			else {
				VIsual = orig_cursor = cur();
				VIsual_active = 1;
				VIsual_reselect = 1;
			}
			VIsual_mode = n == 2 ? 'v' : n == 3 ? 'V' : 22;
		}
		/* a double click selects a word, or with the cursor on a bracket
		   (blanks skipped) the block it starts or ends; a drag goes on by
		   words */
		if (n == 2) {
			int found = 0;
			if (is_click) {
				Pos end_visual = cur(), p;
				while (gchar(end_visual) == ' ' || gchar(end_visual) == '\t') inc(&end_visual);
				if (oap) oap->motion_type = MCHAR;
				if (oap && VIsual_mode == 'v' && cls_of(gchar(end_visual)) < 2 && eq(cur(), VIsual) && findmatch(&p, 0)) {
					setcur(p);
					found = 1;
				}
			}
			if (!found && (is_click || is_drag)) {
				Pos c = cur();
				if (lt(c, orig_cursor)) {
					find_start_of_word(&c);
					find_end_of_word(&VIsual);
				} else {
					find_start_of_word(&VIsual);
					find_end_of_word(&c);
				}
				setcur(c);
			}
			set_curswant = 1;
		}
	} else if (VIsual_active && !old_active) VIsual_mode = 'v';
	if (!is_click && !is_drag) visual_clip();
	return flags & CURSOR_MOVED;
}
