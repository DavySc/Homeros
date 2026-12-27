/* Scrolling, as Neovim's move.c, with closed folds (fold.h), without
   'smoothscroll' (none is on; a window with folds and 'conceallevel'
   take the fold paths, see concealed()), except where CTRL-D, CTRL-U, CTRL-F and
   CTRL-B switch 'smoothscroll' on for the moment as Neovim does.  Filler
   lines are an image's rows below its line (image.h), as Neovim's
   virt_lines: the filler of the line after it.  Lines are
   counted from 0 here and from 1 in Neovim: Neovim's "lnum == 1" is "l == 0",
   its w_botline (the line below the window) is bot, at most the line count. */
#include <stdlib.h>
#include "core_int.h"
#include "debug.h"
#include "fold.h"
#include "git.h"
#include "image.h"
#include "lsp.h"
#include "uni.h"

typedef long lnr;
#define HUGE 1000000000

static long p_so = SCROLLOFF;
/* get_scrolloff_value(), but dragging - 1 while e->dragging, where Neovim's
   update_topline(), scroll_cursor_top(), scroll_cursor_bot() and
   cursor_correct() use mouse_dragging - 1 ("When dragging with the mouse,
   don't scroll that quickly") */
static long so_value(const Editor *e) { return e->dragging ? e->dragging - 1 : p_so; }
/* 'smoothscroll': off, but on while scroll_with_sms() runs */
static int p_sms;

static size_t digits(size_t n) { size_t d = 1; while (n >= 10) { n /= 10; d++; } return d; }

/* 'signcolumn' auto, Neovim's default: two cells while the buffer has a
   sign: a diagnostic's (vim.diagnostic's signs) or nvim-dap's; for
   gitsigns' from the first frame of a file in a repository (git_signs) */
int win_signw(const Win *w)
{
	int n;
	lsp_diags(w->buf->lsp, &n);
	return n || git_signs(w->buf) || debug_signs(w->buf) ? 2 : 0;
}

/* win_col_off(): the sign column, then number_width() + 1 with number and
   relativenumber (numberwidth 4), unless the buffer has nonumber */
int win_numw(const Win *w)
{
	size_t d = digits(buf_lines(w->buf));
	return win_signw(w) + (w->buf->nonumber ? 0 : (d < 3 ? 3 : (int)d) + 1);
}

static int width1(const Win *w) { return w->w - win_numw(w); }

static lnr nlines(const Win *w) { return (lnr)buf_lines(w->buf); }

/* hasFolding(): line l is in a closed fold, its lines [*a, *z] */
static int folded(const Win *w, lnr l, lnr *a, lnr *z)
{
	size_t x, y;
	if (!w->fold || l < 0 || l >= nlines(w) || !fold_closed(w->fold, (size_t)l, &x, &y)) return 0;
	if (a) *a = (lnr)x;
	if (z) *z = (lnr)y;
	return 1;
}

/* the first line of the closed fold l is in, else l (foldAdjustCursor()) */
static size_t fold_first(const Win *w, size_t l)
{
	lnr a = (lnr)l;
	folded(w, a, &a, NULL);
	return (size_t)a;
}

/* win_lines_concealed(): a window with folds (hasAnyFolding(): any with
   foldmethod=expr, closed fold or not) takes the paths Neovim takes for
   folds.  'conceallevel' 2 does too (measured: a 4-row window keeps its
   top where it otherwise scrolls), but only an Org window has it, as
   Davy's orgmode sets it there, and every Org window has folds */
static int concealed(const Win *w) { return w->fold != NULL; }

/* get_cursor_rel_lnum(): the relative number of line l, a closed fold
   counting as one line where there are folds */
size_t win_rel(const Win *w, size_t l)
{
	lnr cur = (lnr)w->line, from = (lnr)l < cur ? (lnr)l : cur, to = (lnr)l < cur ? cur : (lnr)l;
	if ((lnr)l == cur || !concealed(w)) return (size_t)(to - from);
	size_t n = 0;
	for (; from < to; from++, n++) folded(w, from, NULL, &from);
	return n - (from > to);   /* to in a closed fold: one too many */
}

/* the line's width, linetabsize() */
static long linesize(const Win *w, lnr l) { return (long)win_vcol_end(w, (size_t)l); }

/* plines_win_nofill(): screen lines of line l, 1 in a closed fold
   (lineFolded()) */
static int plines_lim(const Win *w, lnr l, int limit)
{
	if (!w->wrap || w->w == 0 || folded(w, l, NULL, NULL)) return 1;
	long col = linesize(w, l);
	if (col == 0) return 1;
	long width = width1(w);
	if (width <= 0) return 32000 > w->h && limit ? w->h : 32000;
	if (col <= width) return 1;
	long n = (col - width + width - 1) / width + 1;
	if (limit && n > w->h) return w->h;
	return n > HUGE ? HUGE : (int)n;
}

/* FoldTall: checkSmall()'s plines_win_nofold() > 1, which ignores 'wrap':
   a long line can be a closed fold of one line in a 'nowrap' window
   (measured: :1foldclose on a 62-column line, 40 columns, nowrap) */
int win_tall(void *w, size_t l)
{
	long c = linesize(w, (lnr)l);
	return c > 0 && c > width1(w);
}


/* The image below line l (image.h), as wide as the text, over Mocha's
   base with its text colour for LaTeX, as the windows draw */
int win_image(const Win *w, size_t l)
{
	/* a new window has no width while its height is set (win_split_ins()),
	   where Neovim's virt_lines count all the same: the screen's then */
	const struct Frame *f = w->frame;
	/* a float (a hover) shows none; C, SQL and the rest stop here, before
	   image_line reads the line */
	if (!f || !w->buf->images) return 0;
	while (f->parent) f = f->parent;
	int cols = w->w > 0 ? width1(w) : f->size[COLS] - win_numw(w);
	/* a window narrower than its number column counts the rows too, as
	   virt_lines do, and shows none of them (draw.c's filler()) */
	return image_line(w->buf->text, w->buf->syn, w->buf->path, l, cols > 1 ? cols : 1, 255, core_pixw, core_pixh, 0xcdd6f4, 0x1e1e2e);
}

/* win_get_fill(): the filler rows above line l, decor_virt_lines() of the
   image below line l - 1 (also below the last line, l = the line count),
   none when l - 1 is in a closed fold (apply_folds) */
int win_fill(const Win *w, size_t l)
{
	int c, r = 0;
	if (l >= 1 && l <= buf_lines(w->buf)) image_size(win_image(w, l - 1), &c, &r);
	return r && !folded(w, (lnr)l - 1, NULL, NULL) ? r : 0;
}
static int fill(const Win *w, lnr l) { return win_fill(w, (size_t)l); }

/* plines_win_full(): line l's rows with its filler, w_topfill's for the
   top line; a closed fold is one row with the filler above its first
   line, *last its last line */
static int plines_full(const Win *w, lnr l, lnr *last, int limit)
{
	if (last) *last = l;
	folded(w, l, &l, last);
	return plines_lim(w, l, limit) + (l == (lnr)w->top ? w->frame->s.topfill : fill(w, l));
}

/* plines_win_col(): screen lines up to col of line l, a tab under the
   cursor in normal mode counted to its end.  Its callers pass a byte
   column but it counts that many characters, which reaches further on a
   line with multi-byte characters: copied (measured, review of PR 20, 5) */
static int plines_col(Editor *e, Win *w, lnr l, size_t col)
{
	if (!w->wrap || w->w == 0) return 1 + fill(w, l);   /* with the filler above */
	LineIt it;
	const unsigned char *s = NULL;
	size_t v, i, k;
	lit_init(&it, w->buf, (size_t)l);
	i = v = lit_plain(&it, col);
	while ((k = lit_next(&it, &s))) {
		if (i >= col) break;
		v += (size_t)core_cellw(w, s, k, 0, v);
		i++;
	}
	if (k && *s == '\t' && e->mode != MODE_INSERT) v += (size_t)core_cellw(w, s, k, 0, v) - 1;
	long width = width1(w);
	if (width <= 0) return 9999;
	int lines = 1 + fill(w, l);
	if ((long)v > width) lines += (int)(((long)v - width) / width) + 1;
	return lines;
}

/* screen lines of l (a closed fold: 1, *last its last line), less those
   skipcol hides when it is the top line (plines_correct_topline()) */
static int plines_top(const Win *w, lnr l, lnr *last, int limit)
{
	int n = plines_full(w, l, last, 0);
	if (l == (lnr)w->top && w->skipcol) {
		long wd = width1(w);
		if ((long)w->skipcol >= wd && wd > 0) n -= (int)(((long)w->skipcol - wd) / wd + 1);
	}
	if (limit && n > w->h) return w->h;
	return n;
}

/* comp_botline(): the line below the window; also the cursor line's row
   and height, whether it is in a closed fold, the empty rows below the
   text and the filler rows of the line below the window that fit */
typedef struct { lnr bot; int empty, crow, cheight, folded, filler; } Bot;

/* w_botline, w_empty_rows and w_filler_rows as they are */
static Bot stored(const Win *w) { const WinState *s = &w->frame->s; return (Bot){ (lnr)s->bot, s->empty, 0, 0, 0, s->filler }; }

/* set_empty_rows() */
static void set_empty_rows(const Win *w, Bot *b, int used)
{
	b->filler = 0;
	b->empty = used == 0 ? 0 : w->h - used;
	if (used && b->bot < nlines(w)) {
		b->filler = fill(w, b->bot);
		if (b->empty > b->filler) b->empty -= b->filler;
		else { b->filler = b->empty; b->empty = 0; }
	}
}

static Bot comp_botline(const Win *w)
{
	Bot b = { 0, 0, 0, 0, 0, 0 };
	const WinState *s = &w->frame->s;
	lnr l = (lnr)w->top, n = nlines(w), cur = (lnr)w->line;
	int done = 0;
	/* VALID_CROW: Neovim's comp_botline() starts at the cursor line, at
	   w_cline_row as scrolldown() left it; from the top the rows can
	   differ (virt trace case 100, seed 31 case 100: 3 CTRL-Y) */
	if (s->pcrow && s->ptop == w->top && s->pfill == s->topfill && s->pline == w->line) {
		l = (lnr)w->line;
		done = s->pcrow - 1;
	}
	for (; l < n; l++) {
		lnr last;
		int k = plines_top(w, l, &last, 1);
		/* curs_rows(): a changed line's height is plines_win_full(),
		   which skipcol does not shorten; a closed fold's is 1 */
		if (l <= cur && last >= cur) {
			b.crow = done;
			b.folded = folded(w, l, NULL, NULL);
			b.cheight = plines_full(w, cur, NULL, 1);
		}
		if (done + k > w->h) break;
		done += k;
		l = last;
	}
	b.bot = l;
	set_empty_rows(w, &b, done);
	return b;
}

/* validate_botline_win() */
static void validate_botline(Win *w)
{
	WinState *s = &w->frame->s;
	if (s->bv & BOT_EXACT) return;
	Bot b = comp_botline(w);
	s->bot = (size_t)b.bot;
	s->empty = b.empty;
	s->filler = b.filler;
	s->bv = BOT_EXACT | BOT_AP;
}

size_t win_botline(Editor *e, Win *w, int *empty)
{
	(void)e;
	Bot b = comp_botline(w);
	if (empty) *empty = b.empty;
	return (size_t)b.bot;
}

void win_check_cursor(Win *w)
{
	size_t n = buf_lines(w->buf);
	if (w->line >= n) w->line = n - 1;
	if (w->top >= n) w->top = n - 1;
	/* check_cursor_col(): outside Insert mode (no window is entered in
	   it) on the first byte of a character (mb_adjust_cursor()), at most
	   the last; a reload or an undo can leave the column anywhere */
	LineIt it;
	const unsigned char *c;
	size_t p, last = 0, k;
	lit_init(&it, w->buf, w->line);
	p = lit_plain(&it, w->col);
	while ((k = lit_next(&it, &c)) && p + k <= w->col) { last = p; p += k; }
	w->col = k ? p : last;
}

/* lineoff_T: a line, a closed fold as one, or its fill-th filler row,
   and its height */
typedef struct { lnr l; int fill, height; } Loff;

/* topline_back_winheight(): one filler row up, else the line above, a
   closed fold at its first line */
static void topline_back(const Win *w, Loff *lp, int limit)
{
	if (lp->fill < fill(w, lp->l)) { lp->fill++; lp->height = 1; return; }
	lp->l--;
	lp->fill = 0;
	lp->height = lp->l < 0 ? HUGE : folded(w, lp->l, &lp->l, NULL) ? 1 : plines_lim(w, lp->l, limit);
}

/* botline_forw(): one filler row down, else the line below, a closed
   fold at its last line */
static void botline_forw(const Win *w, Loff *lp)
{
	if (lp->fill < fill(w, lp->l + 1)) { lp->fill++; lp->height = 1; return; }
	lp->l++;
	lp->fill = 0;
	lp->height = lp->l >= nlines(w) ? HUGE : folded(w, lp->l, NULL, &lp->l) ? 1 : plines_lim(w, lp->l, 1);
}

void core_set_top(Win *w, size_t top)
{
	WinState *s = &w->frame->s;
	lnr l = (lnr)top;
	folded(w, l, &l, NULL);        /* the first of a closed fold */
	s->bot += (size_t)l - w->top;  /* approximate w_botline */
	if (s->bot > buf_lines(w->buf)) s->bot = buf_lines(w->buf);
	if ((size_t)l != w->top) s->topfill = 0;   /* the filler stays on the same top line */
	w->top = (size_t)l;
	s->topvalid = 0;      /* scrolloff is still to be checked */
	s->bv &= ~BOT_EXACT;
}

/* changed_line_abv_curs_win() with invalidate_botline_win() (changed_lines()) */
void win_invalidate(Win *w) { w->frame->s.topvalid = 0; w->frame->s.bv = 0; w->frame->s.sideok = 0; }

/* check_cursor_moved(): the view is looked at again once the cursor
   leaves its line or 'wrap' changes; w_botline once skipcol changes */
static void check_moved(Win *w)
{
	WinState *s = &w->frame->s;
	if (w->line != s->vline || w->wrap != s->wrap) {
		s->topvalid = 0;
		s->vline = w->line;
		s->vskip = w->skipcol;
		s->wrap = w->wrap;
	} else if (w->skipcol != s->vskip) {
		s->bv = 0;
		s->vskip = w->skipcol;
	}
}

static void set_valid(Win *w)
{
	check_moved(w);
	w->frame->s.topvalid = 1;
}

/* check_topfill(): no more filler rows than leave the top line room */
static void check_topfill(Win *w, int down)
{
	WinState *s = &w->frame->s;
	if (s->topfill <= 0) return;
	int n = plines_lim(w, (lnr)w->top, 1);
	if (s->topfill + n <= w->h) return;
	if (down && w->top > 0) { w->top--; s->topfill = 0; }
	else s->topfill = w->h - n > 0 ? w->h - n : 0;
}

/* scroll_cursor_halfway() */
void scroll_halfway(Editor *e, Win *w, int atend, int prefer_above)
{
	(void)e;
	Loff lo = { (lnr)w->line, 0, 0 }, bo = { (lnr)w->line, 0, 0 };
	folded(w, lo.l, &lo.l, &bo.l);
	int used = plines_lim(w, lo.l, 1), topfill = 0;
	lnr top = lo.l;
	while (top > 0) {
		int done = 0, above = 0, below = 0;
		for (int round = 1; round <= 2; round++) {
			if (prefer_above ? (round == 2 && below < above) : (round == 1 && below <= above)) {
				if (bo.l < nlines(w) - 1) {
					botline_forw(w, &bo);
					used += bo.height;
					if (used > w->h) { done = 1; break; }
					below += bo.height;
				} else {
					below++;
					if (atend) used++;
				}
			}
			if (prefer_above ? (round == 1 && below >= above) : (round == 1 && below > above)) {
				topline_back(w, &lo, 1);
				used = lo.height == HUGE ? HUGE : used + lo.height;
				if (used > w->h) { done = 1; break; }
				above += lo.height;
				top = lo.l;
				topfill = lo.fill;
			}
		}
		if (done) break;
	}
	w->top = (size_t)top;
	/* only with 'smoothscroll' (reset_skipcol()): without it a line taller
	   than the window keeps its view (second review of PR 20, B3) */
	if (p_sms && w->wrap) w->skipcol = 0;
	w->frame->s.topfill = topfill;
	check_topfill(w, 0);
	w->frame->s.topvalid = 1;
	w->frame->s.bv = 0;
}

/* scroll_cursor_top() */
static void scroll_cursor_top(Editor *e, Win *w, int min_scroll, int always)
{
	lnr old = (lnr)w->top;
	int old_fill = w->frame->s.topfill;
	long off = so_value(e);
	int scrolled = 0, used = plines_full(w, (lnr)w->line, NULL, 1);   /* w_cline_height, with the filler above */
	if ((lnr)w->line < old) scrolled = used;
	lnr top, bot;
	if (folded(w, (lnr)w->line, &top, &bot)) top--, bot++;
	else top = (lnr)w->line - 1, bot = (lnr)w->line + 1;
	lnr new_top = top + 1;
	int extra = fill(w, (lnr)w->line);   /* the filler above hides first */
	while (top >= 0) {
		int i = plines_lim(w, top, 1);
		folded(w, top, &top, NULL);
		if (top < (lnr)w->top) scrolled += i;
		if ((new_top >= (lnr)w->top || scrolled > min_scroll) && extra >= off) break;
		used += i;
		if (extra + i <= off && bot + 1 < nlines(w)) used += plines_full(w, bot, &bot, 1);
		if (used > w->h) break;
		extra += i;
		new_top = top;
		top--;
		bot++;
	}
	if (used > w->h) scroll_halfway(e, w, 0, 0);
	else {
		size_t oskip = w->skipcol;
		if (new_top < (lnr)w->top || always) w->top = (size_t)new_top;
		if (w->top > w->line) w->top = w->line;
		int *tf = &w->frame->s.topfill;
		*tf = fill(w, (lnr)w->top);
		if (*tf > 0 && extra > off) *tf = *tf - (extra - off) > 0 ? *tf - (int)(extra - off) : 0;
		check_topfill(w, 0);
		if ((lnr)w->top != old) w->skipcol = 0;
		else if (w->top == w->line && w->skipcol >= win_vcol(e, w, NULL, NULL)) w->skipcol = 0;
		if ((lnr)w->top != old || w->skipcol != oskip || *tf != old_fill) w->frame->s.bv = 0;
		w->frame->s.topvalid = 1;
	}
}

static int scrollup(Editor *e, Win *w, long count);

/* scroll_cursor_bot(): the cursor line near the bottom with scrolloff, or
   with set_topbot (zb) right at it */
static void scroll_cursor_bot(Editor *e, Win *w, int min_scroll, int set_topbot)
{
	lnr cln = (lnr)w->line, n = nlines(w);
	WinState *s = &w->frame->s, old = *s;
	size_t old_top = w->top, old_skip = w->skipcol;
	int old_fill = s->topfill;
	Bot b;
	if (set_topbot) {
		int used = 0;
		lnr last = cln;
		folded(w, cln, NULL, &last);
		Loff lo = { last + 1, 0, 0 };
		for (;;) {
			topline_back(w, &lo, 0);
			if (lo.height == HUGE || used + lo.height > w->h) break;
			s->topfill = lo.fill;
			w->top = (size_t)lo.l;
			used += lo.height;
		}
		b.bot = last + 1;
		set_empty_rows(w, &b, used);
		s->bot = (size_t)b.bot;
		s->empty = b.empty;
		s->filler = b.filler;
		s->bv = BOT_EXACT | BOT_AP;
		if (w->top != old_top || s->topfill != old_fill || w->skipcol) w->skipcol = 0;
	} else {
		validate_botline(w);
		b.bot = (lnr)s->bot;
		b.empty = s->empty;
		b.filler = s->filler;
	}
	int used = plines_lim(w, cln, 1), scrolled = 0, extra = 0;
	if (cln >= b.bot) {
		scrolled = used;
		if (cln == b.bot) scrolled -= b.empty;
	}
	Loff lo = { cln, 0, 0 }, bo = { cln, 0, 0 };
	folded(w, cln, &lo.l, &bo.l);
	/* the filler rows of the line below the window that do not fit */
	int below = fill(w, b.bot) - b.filler;
	long so = so_value(e);
	while (lo.l > 0) {
		if ((((scrolled <= 0 || scrolled >= min_scroll) && extra >= so) || bo.l + 1 >= n)
		    && lo.l <= b.bot && (lo.l < b.bot || lo.fill >= below))
			break;
		lnr lo_before = lo.l, bo_before = bo.l;
		topline_back(w, &lo, 1);
		used = lo.height == HUGE ? HUGE : used + lo.height;
		if (used > w->h) break;
		/* the empty rows once, when a line, or a closed fold, crosses
		   w_botline (0.12.6) */
		if (lo.l >= b.bot && (lo.l > b.bot || lo.fill <= below)) {
			scrolled += lo.height;
			if (lo.l == b.bot && lo_before > b.bot) scrolled -= b.empty;
		}
		if (bo.l + 1 < n) {
			botline_forw(w, &bo);
			used += bo.height;
			if (used > w->h) break;
			if (extra < so || scrolled < min_scroll) {
				extra += bo.height;
				if (bo.l >= b.bot || (bo.l + 1 == b.bot && bo.fill > b.filler)) {
					scrolled += bo.height;
					if (bo.l >= b.bot && bo_before < b.bot) scrolled -= b.empty;
				}
			}
		}
	}
	long line_count = 0;
	if (scrolled <= 0) line_count = 0;
	else if (used > w->h) line_count = used;
	else {
		Loff f = { (lnr)w->top - 1, s->topfill, 0 };
		int i;
		for (i = 0; i < scrolled && f.l < b.bot;) {
			botline_forw(w, &f);
			i += f.height;
			line_count++;
		}
		if (i < scrolled) line_count = 9999;   /* below the window: don't scroll */
	}
	if (line_count >= w->h && line_count > min_scroll) scroll_halfway(e, w, 0, 1);
	else if (line_count > 0) scrollup(e, w, line_count);
	/* topline unchanged: w_botline and w_empty_rows as they were */
	if (set_topbot && w->top == old_top && w->skipcol == old_skip) {
		s->bot = old.bot;
		s->empty = old.empty;
		s->filler = old.filler;
		s->bv = old.bv;
	}
	s->topvalid = 1;
}


/* check_top_offset(): fewer than scrolloff screen lines above the cursor */
static int check_top_offset(const Editor *e, const Win *w)
{
	long so = so_value(e);
	if ((lnr)w->line < (lnr)w->top + so || concealed(w)) {
		Loff lo = { (lnr)w->line, 0, 0 };
		int n = w->frame->s.topfill;   /* always this context */
		while (n < so) {
			topline_back(w, &lo, 1);
			if (lo.l < (lnr)w->top || (lo.l == (lnr)w->top && lo.fill > 0)) break;
			n += lo.height;
		}
		if (n < so) return 1;
	}
	return 0;
}

/* sms_marker_overlap(): the cells of the "<<<" marker past the number
   column */
static long overlap(const Win *w) { int nw = win_numw(w); return nw > 3 ? 0 : 3 - nw; }

/* changed_common(): lines [l1, l2) became xtra more; skipcol goes when the
   top line ends before its "<<<" or the change ends above the top */
void win_changed(Win *w, size_t l1, size_t l2, long xtra)
{
	if (w->skipcol && ((long)l2 + xtra - 1 < (long)w->top
	                   || (w->top >= l1 && w->top < l2 && linesize(w, (lnr)w->top) <= (long)w->skipcol + overlap(w))))
		w->skipcol = 0;
}

/* update_topline() */
static void update_topline(Editor *e, Win *w)
{
	long so = so_value(e);
	lnr n = nlines(w);
	int check_botline = 0;
	if (w->h == 0) { w->top = w->line; return; }
	check_moved(w);
	if (w->frame->s.topvalid) return;
	w->frame->s.topvalid = 1;
	if (n == 1 && !linesize(w, 0)) {          /* buf_is_empty() */
		w->top = 0;
		w->skipcol = 0;
		w->frame->s.bot = 1;
		w->frame->s.bv = BOT_EXACT | BOT_AP;
		return;
	}
	lnr old_top = (lnr)w->top;
	int old_fill = w->frame->s.topfill, check_topline = 0;
	if (w->top > 0 || w->skipcol > 0) {
		if (w->line < w->top) check_topline = 1;
		else if (check_top_offset(e, w)) check_topline = 1;
		else if (w->skipcol > 0 && w->line == w->top) {
			/* the cursor's first cell against skipcol and the "<<<" marker */
			size_t v;
			win_vcol(e, w, &v, NULL);
			if ((long)w->skipcol + overlap(w) > (long)v) check_topline = 1;
		}
	}
	/* more filler rows than the top line has */
	if (!check_topline && w->frame->s.topfill > fill(w, (lnr)w->top)) check_topline = 1;
	if (check_topline) {
		int half = w->h / 2 - 1;
		if (half < 2) half = 2;
		long d = (lnr)w->top + so - (lnr)w->line;
		/* logical lines from the cursor to topline + so, to the last
		   line or half */
		if (concealed(w)) {
			d = 0;
			for (lnr l = (lnr)w->line; l < (lnr)w->top + so; l++) {
				if (l >= n - 1 || ++d >= half) break;
				folded(w, l, NULL, &l);
			}
		}
		if (d >= half) scroll_halfway(e, w, 0, 0);
		else { scroll_cursor_top(e, w, 1, 0); check_botline = 1; }   /* 'scrolljump' 1 */
	} else {
		w->top = fold_first(w, w->top);   /* the top line is the first of a closed fold */
		check_botline = 1;
	}
	if (check_botline) {
		/* an approximate w_botline is used as it is */
		if (!(w->frame->s.bv & BOT_AP)) validate_botline(w);
		Bot b = stored(w);
		if (b.bot < n) {
			if ((lnr)w->line < b.bot) {
				if ((lnr)w->line >= b.bot - so || concealed(w)) {
					int k = b.empty + b.filler;
					Loff lo = { (lnr)w->line, 0, 0 };
					folded(w, lo.l, NULL, &lo.l);   /* in a fold: its last line */
					while (lo.l < b.bot && (lo.l + 1 < b.bot || lo.fill == 0)) {
						k += lo.height;
						if (k >= so) break;
						botline_forw(w, &lo);
					}
					if (k >= so) check_botline = 0;
				} else check_botline = 0;
			}
			if (check_botline) {
				long d = (lnr)w->line - b.bot + 1 + so;
				/* logical lines from the cursor back to botline - so */
				if (concealed(w)) {
					d = 0;
					for (lnr l = (lnr)w->line; l >= b.bot - so; l--) {
						if (l < 0 || ++d > w->h + 1) break;
						folded(w, l, &l, NULL);
					}
				}
				if (d <= w->h + 1) scroll_cursor_bot(e, w, 1, 0);   /* 'scrolljump' 1 */
				else scroll_halfway(e, w, 0, 0);
			}
		}
	}
	if ((lnr)w->top != old_top || w->frame->s.topfill != old_fill) w->skipcol = 0;
}

/* curs_columns(): the cursor's row and column in the window; scrolls
   sideways without wrap, sets skipcol for a line taller than the window */
static void curs_columns(Editor *e, Win *w, int may_scroll)
{
	update_topline(e, w);
	Bot b = comp_botline(w);
	size_t start, end;
	/* in a closed fold the cursor is in the first column */
	size_t vcol = b.folded ? (start = end = w->left) : win_vcol(e, w, &start, &end);
	if (b.folded) {   /* VALID_VIRTCOL, which keys' validate_virtcol() reads */
		w->vc.line = w->line, w->vc.col = w->col, w->vc.v = vcol;
		w->vc.mode = e->mode, w->vc.ok = 3;
	}
	int extra = win_numw(w);
	long wcol = (long)vcol + extra, endcol = (long)end + extra;
	long wrow = b.crow;
	long w1 = w->w - extra, w2 = 0;
	int did_sub = 0;
	if (w1 <= 0) {
		wcol = w->w - 1;
		wrow = w->h - 1 - (w->wrap ? 0 : b.empty);
	} else if (w->wrap && w->w) {
		w2 = w1;
		if (w->line == w->top && w->skipcol > 0 && wcol >= (long)w->skipcol) {
			if ((long)w->skipcol <= w1) wcol -= w2;
			else wcol -= w2 * (((long)w->skipcol - w1) / w2 + 1);
			did_sub = 1;
		}
		if (wcol >= w->w) {
			long k = (wcol - w->w) / w2 + 1;
			wcol -= k * w2;
			wrow += k;
		}
	} else if (may_scroll) {
		long off_left = (long)start - (long)w->left;
		long off_right = endcol - (long)w->left - w->w + 1;
		/* validate_cursor() scrolls only for a cursor or view that moved:
		   a tab across the left edge stays as it was scrolled to (third
		   review of PR 20, c_narrow_0) */
		WinState *s = &w->frame->s;
		int valid = s->sideok && s->sline == w->line && s->scol == w->col && s->sleft == w->left
		            && s->sw == w->w;
		if (!valid && (off_left < 0 || off_right > 0)) {
			long diff = off_left < 0 ? -off_left : off_right;
			long nl;
			/* sidescroll 1, sidescrolloff 0 */
			if (diff >= w1 / 2 || off_right >= off_left) nl = wcol - extra - w1 / 2;
			else nl = off_left < 0 ? (long)w->left - diff : (long)w->left + diff;
			if (nl < 0) nl = 0;
			w->left = (size_t)nl;
		}
		s->sideok = 1; s->sline = w->line; s->scol = w->col; s->sleft = w->left; s->sw = w->w;
		wcol -= (long)w->left;
	} else if (wcol > (long)w->left) wcol -= (long)w->left;
	else wcol = 0;
	/* past the filler rows, w_topfill's at the top */
	wrow += w->line == w->top ? w->frame->s.topfill : fill(w, (lnr)w->line);
	long so = p_so;
	size_t prev_skip = w->skipcol;
	long plines = 0;
	if ((wrow >= w->h || ((prev_skip > 0 || wrow + so >= w->h)
	                      && (plines = plines_lim(w, (lnr)w->line, 0)) - 1 >= w->h))
	    && w->h && w->line == w->top && w2 > 0 && w->w) {
		long ex = 0, n;
		if ((long)w->skipcol + so * w2 > (long)vcol) ex = 1;
		if (!plines) plines = plines_lim(w, (lnr)w->line, 0) + fill(w, (lnr)w->line);   /* plines_win() */
		plines--;
		n = plines > wrow + so ? wrow + so : plines;
		if (n >= w->h + (long)w->skipcol / w2 - so) ex += 2;
		if (ex == 3 || w->h <= so * 2) {
			n = (long)vcol / w2;
			n = n > w->h / 2 ? n - w->h / 2 : 0;
			if (n > plines - w->h + 1) n = plines - w->h + 1;
			w->skipcol = n > 0 ? (size_t)(w1 + (n - 1) * w2) : 0;
		} else if (ex == 1) {
			ex = ((long)w->skipcol + so * w2 - (long)vcol + w2 - 1) / w2;
			if (ex > 0) {
				if (ex * w2 > (long)w->skipcol) ex = (long)w->skipcol / w2;
				w->skipcol -= (size_t)(ex * w2);
			}
		} else if (ex == 2) {
			long ec = (n - w->h + 1) * w2;
			while (ec > (long)vcol) ec -= w2;
			if (ec > (long)w->skipcol) w->skipcol = (size_t)ec;
		}
		if (did_sub) wrow -= ((long)w->skipcol - (long)prev_skip) / w2;
		else wrow -= (long)w->skipcol / w2;
		if (wrow >= w->h) {
			ex = wrow - w->h + 1;
			w->skipcol += (size_t)(ex * w2);
			wrow -= ex;
		}
	} else if (!p_sms) w->skipcol = 0;
	w->frame->s.wrow = (int)wrow;
	w->frame->s.wcol = (int)wcol;
	w->frame->s.crow = b.crow;
	w->frame->s.cheight = b.cheight;
}

void win_update(Editor *e, Win *w) { curs_columns(e, w, 1); }

/* the end of do_ecmd(): curwin_init()'s topline 1, then update_topline()
   with 'scrolloff' 999, which centres the cursor line */
void win_ecmd_topline(Editor *e, Win *w)
{
	w->top = 0;
	w->skipcol = 0;
	w->frame->s.topfill = 0;
	w->frame->s.topvalid = 0;
	w->frame->s.bot = 1;           /* curwin_init(): w_botline 2, w_valid 0 */
	w->frame->s.bv = 0;
	p_so = 999;
	update_topline(e, w);
	p_so = SCROLLOFF;
}
static unsigned frames;   /* frames drawn (win_drawn()) */

/* win_update(): skipcol made valid, then w_botline as drawn.
   update_topline() may have used an approximate one, so for the current
   window a drawn value that differs looks at the view again, once
   (drawscreen.c, "There is a trick with w_botline") */
static void drawn(Editor *e, Win *w)
{
	/* win_update()'s start: skipcol, set for another width, rounded
	   down to a row start */
	long w1 = width1(w);
	if (w->skipcol > 0 && w1 > 0)
		w->skipcol = (long)w->skipcol < w1 ? 0 : (size_t)(w1 + ((long)w->skipcol - w1) / w1 * w1);
	WinState *s = &w->frame->s;
	s->pcrow = 0;                  /* the drawn cursor line's row (win_line()) */
	size_t old = s->bot, top = w->top, skip = w->skipcol;
	if (s->frame != frames) { s->frame = frames; s->fbot = old; }
	int tf = s->topfill;
	for (int again = w == e->win; ; again = 0) {
		Bot b = comp_botline(w);
		lnr n = nlines(w);
		/* the filler rows below the last line are drawn, not empty;
		   filler that reaches the window's end leaves win_line() a row
		   past it (wlv.row == endrow), so set_empty_rows() gives -1 */
		int f = b.bot == n ? fill(w, b.bot) : 0;
		if (f && b.empty > 0) b.empty = f < b.empty ? b.empty - f : -1;
		/* a last line cut off ("@@@"): set_empty_rows() before w_botline
		   is set, so with the filler of the line below the one before
		   this frame (measured: Neovim draws once per command, with or
		   without typeahead) */
		if (b.bot < n && b.empty > 0) {
			int rows = b.empty + b.filler, of = s->fbot < (size_t)n ? fill(w, (lnr)s->fbot) : 0;
			b.filler = rows > of ? of : rows;
			b.empty = rows - b.filler;
		}
		s->bot = (size_t)b.bot;
		s->empty = b.empty;
		s->filler = b.filler;
		s->bv |= BOT_EXACT;
		if (!again || s->bot == old) break;
		s->topvalid = 0;
		update_topline(e, w);
		/* the same view: drawn again (a scroll went there and back), so
		   w_botline as drawn, not as the scroll approximated it */
		if (w->top == top && w->skipcol == skip && s->topfill == tf) {
			s->bot = (size_t)b.bot;
			s->empty = b.empty;
			s->filler = b.filler;
			s->bv |= BOT_EXACT;
			break;
		}
		curs_columns(e, w, 1);
	}
}

/* normal_check() runs normal_redraw() after each command in Normal and
   Visual mode, typeahead or not ('lazyredraw' off): update_screen()'s
   win_update() of the current window comes before the next command, not
   inside one (a count or an operator pending) */
void core_update(Editor *e)
{
	/* the fold rows that waited for Insert mode to end (core_folds) */
	if (e->mode != MODE_INSERT)
		FOR_ALL_TAB_WINDOWS(e, w)
			if (w->frame->s.fend > w->frame->s.ftop) core_folds(e, w->buf, (size_t)-1, 0);
	curs_columns(e, e->win, 1);
	if (e->mode != MODE_INSERT && e->mode != MODE_CMDLINE && !e->ks.pending) drawn(e, e->win);
}

/* update_screen(): win_update() of every window.  win_update() calls
   changed_line_abv_curs_win() when w_nrwidth (a new window's first is 0)
   or the sign column changes: the next command's update_topline() looks
   at the view again.  Here, not in drawn(): core_update()'s drawn() comes
   before the draw's own update_topline(), which would use it up a
   command early (measured: seed 56 case 114 then centred at :sp, Neovim
   at the key after) */
void win_drawn(Editor *e)
{
	for (Win *w = e->wins; w; w = w->next) {
		WinState *s = &w->frame->s;
		if (s->nrw != win_numw(w)) { s->nrw = win_numw(w); s->topvalid = 0; }
		drawn(e, w);
	}
	frames++;
}

void win_set_fraction(Win *w)
{
	/* FRACTION_MULT 16384 */
	if (w->h > 1) w->frame->s.fraction = (w->frame->s.wrow * 16384 + 16384 / 2) / w->h;
}

/* scroll_to_fraction() */
static void scroll_to_fraction(Editor *e, Win *w, int prev_height)
{
	int height = w->h;
	if (height > 0 && (height < nlines(w) || w->top > 0)) {
		lnr l = (lnr)w->line;
		int wrow = (w->frame->s.fraction * height - 1) / 16384;
		int line_size = plines_col(e, w, l, w->col) - 1;
		int sline = wrow - line_size;
		if (sline >= 0) {
			int rows = plines_lim(w, l, 0) + fill(w, l);   /* plines_win() */
			if (sline > height - rows) {
				sline = height - rows;
				wrow -= rows - line_size;
			}
		}
		if (sline < 0) {
			wrow = line_size;
			if (wrow >= height && w->w - win_numw(w) > 0) {
				w->skipcol += (size_t)(w->w - win_numw(w));
				wrow--;
				while (wrow >= height) {
					w->skipcol += (size_t)(w->w - win_numw(w));
					wrow--;
				}
			}
		} else if (sline > 0) {
			while (sline > 0 && l > 0) {
				folded(w, l, &l, NULL);
				if (l == 0) {   /* the first line is in a closed fold */
					line_size = 1;
					sline--;
					break;
				}
				l--;
				line_size = plines_lim(w, l, 1) + (l == (lnr)w->top ? w->frame->s.topfill : fill(w, l));
				sline -= line_size;
			}
			/* Neovim's hasFolding() here is left out: l is the line above a
			   fold's start, so the last line of any fold it is in */
			if (sline < 0) {
				l++;
				wrow -= line_size + sline;
			} else if (sline > 0) {
				l = 0;
				wrow -= sline;
			}
		}
		w->frame->s.wrow = wrow;
		core_set_top(w, (size_t)l);
	}
	if (w == e->win) curs_columns(e, w, 0);
	if (prev_height > 0) w->frame->s.prev_fraction_row = w->frame->s.wrow;
	w->frame->s.bv = 0;
}

/* win_new_height() and win_set_inner_size(): keep the cursor at the same
   fraction of the window (splitkeep=cursor) */
void win_new_height(Editor *e, Win *w, int h)
{
	if (h < 0) h = 0;
	if (w->h == h) return;
	int prev = w->h;
	if (h > 0) {
		if (w == e->win) curs_columns(e, w, 1);
		if (w->frame->s.wrow != w->frame->s.prev_fraction_row) win_set_fraction(w);
	}
	w->h = h;
	w->scroll = 0;
	w->skipcol = 0;
	scroll_to_fraction(e, w, prev);
}

void win_new_width(Editor *e, Win *w, int wd)
{
	if (wd < 0) wd = 0;
	if (w->w == wd) return;
	w->w = wd;
	win_invalidate(w);
	if (w == e->win) curs_columns(e, w, 1);
}

void win_cursor_pos(Editor *e, Win *w, int *wrow, int *wcol)
{
	(void)e;
	*wrow = w->frame->s.wrow;
	*wcol = w->frame->s.wcol;
}

/* ---- scrolling commands ---- */

/* one more past the line's end in Insert mode and in Visual mode
   ('selection' inclusive) */
static int one_more(const Editor *e) { return e->mode == MODE_INSERT || e->ks.visual; }

static void coladvance(Editor *e, Win *w)
{
	w->col = core_col_at(e, w->line, w->want, one_more(e));
}

/* cursor_correct(): scrolloff lines above and below the cursor if possible */
static void cursor_correct(Editor *e, Win *w)
{
	long above_wanted = so_value(e), below_wanted = so_value(e);
	if (w->top == 0) {
		above_wanted = 0;
		if (below_wanted > w->h / 2) below_wanted = w->h / 2;
	}
	validate_botline(w);
	Bot b = stored(w);
	if (b.bot == nlines(w) && !e->dragging) {
		below_wanted = 0;
		if (above_wanted > (w->h - 1) / 2) above_wanted = (w->h - 1) / 2;
	}
	lnr cln = (lnr)w->line;
	if (cln >= (lnr)w->top + above_wanted && cln < b.bot - below_wanted && !concealed(w)) return;
	/* 'smoothscroll' without wrap: a cursor line as high as the window stays */
	if (p_sms && !w->wrap && w->frame->s.cheight == w->h) { w->skipcol = 0; return; }
	lnr top = (lnr)w->top, bot = b.bot - 1;
	int above = w->frame->s.topfill, below = b.filler;   /* rows above the top line, below the last */
	while ((above < above_wanted || below < below_wanted) && top < bot) {
		if (below < below_wanted && (below <= above || above >= above_wanted)) {
			below += plines_full(w, bot, NULL, 1);
			folded(w, bot, &bot, NULL);
			bot--;
		}
		if (above < above_wanted && (above < below || below >= below_wanted)) {
			above += plines_lim(w, top, 1);
			folded(w, top, NULL, &top);
			if (top < bot) above += fill(w, top + 1);   /* the filler below it is context */
			top++;
		}
	}
	if (top == bot || bot < 0) w->line = (size_t)top;
	else if (top > bot) w->line = (size_t)bot;
	else {
		if (cln < top && w->top > 0) w->line = (size_t)top;
		if (cln > bot && b.bot < nlines(w)) w->line = (size_t)bot;
	}
	set_valid(w);
}

/* scrolldown() (CTRL-Y) */
static int scrolldown(Editor *e, Win *w, long count)
{
	long w1 = width1(w), w2 = w1;
	int done = 0;
	int sms = p_sms && w->wrap;
	curs_columns(e, w, 1);         /* validate_cursor(): w_wrow */
	int *tf = &w->frame->s.topfill;
	for (long todo = count; todo > 0; todo--) {
		int can_fill = *tf < w->h - 1 && *tf < fill(w, (lnr)w->top);
		if (w->top == 0 && !can_fill && (!sms || (long)w->skipcol < w1)) break;
		if (sms && (long)w->skipcol >= w1) {
			if ((long)w->skipcol >= w1 + w2) w->skipcol -= (size_t)w2;
			else w->skipcol -= (size_t)w1;
			done++;
		} else if (can_fill) {
			++*tf;
			done++;
		} else {
			w->top--;
			w->skipcol = 0;
			*tf = 0;
			lnr first;
			if (folded(w, (lnr)w->top, &first, NULL)) {
				/* a closed fold counts as one line (byfold) */
				done++;
				w->top = (size_t)first;
			} else if (sms) {
				long size = linesize(w, (lnr)w->top);
				if (size > w1) { w->skipcol = (size_t)w1; size -= w1; }
				while (size > w2) { w->skipcol += (size_t)w2; size -= w2; }
				done++;
			} else done += plines_lim(w, (lnr)w->top, 1);
		}
		w->frame->s.bot -= w->frame->s.bot > 0;   /* approximate w_botline, then invalidate_botline_win() */
		w->frame->s.bv = 0;
	}
	check_topfill(w, 1);
	/* the cursor's last screen row, from w_wrow kept up to date; moved up
	   into the window.  w_wrow is past the cursor line's filler and
	   w_cline_height counts it again: copied */
	WinState *s = &w->frame->s;
	int wrow = s->wrow + done;
	s->pcrow = w->line == w->top ? 1 : s->crow + done + 1;
	s->pfill = s->topfill;
	s->ptop = w->top;
	s->pline = w->line;
	/* a closed fold's height is 1 and its filler, its cursor column the left one */
	if (w->wrap && w->w) {
		check_moved(w);        /* validate_cheight(): a skipcol change drops w_botline */
		wrow += s->cheight - 1 - (folded(w, (lnr)w->line, NULL, NULL) ? 0 : (int)(win_vcol(e, w, NULL, NULL) / (size_t)w->w));
	}
	int moved = 0;
	while (wrow >= w->h && w->line > 0) {
		lnr first;
		if (folded(w, (lnr)w->line, &first, NULL)) {
			wrow--;
			w->line = first > 0 ? (size_t)first - 1 : 0;
		} else {
			wrow -= plines_lim(w, (lnr)w->line, 1) + fill(w, (lnr)w->line);   /* plines_win() */
			w->line--;
		}
		moved = 1;
	}
	if (moved) {
		w->line = fold_first(w, w->line);
		coladvance(e, w);
	}
	if (w->line < w->top) w->line = w->top;
	return moved;
}

/* scrollup() (CTRL-E) */
static int scrollup(Editor *e, Win *w, long count)
{
	lnr n = nlines(w);
	size_t top0 = w->top;
	int sms = p_sms && w->wrap;
	WinState *s = &w->frame->s;
	/* line by line, the filler rows first (win_may_fill()), a closed fold
	   as one (byfold) */
	long w1 = width1(w), w2 = w1, size = sms ? linesize(w, (lnr)w->top) : 0;
	for (long todo = count; todo > 0; todo--) {
		if (s->topfill > 0) { s->topfill--; continue; }
		lnr l = (lnr)w->top;
		folded(w, l, NULL, &l);
		if (l == (lnr)w->top && sms) {
			long add = w->skipcol > 0 ? w2 : w1;
			w->skipcol += (size_t)add;
			if ((long)w->skipcol >= size) {
				if (l == n - 1) { w->skipcol -= (size_t)add; break; }
				l++;
			}
		} else {
			if (l >= n - 1) break;
			l++;
		}
		if (l > (lnr)w->top) {
			w->top = (size_t)l;
			s->topfill = fill(w, l);
			w->skipcol = 0;
			if (todo > 1 && sms) size = linesize(w, l);
		}
	}
	/* zb can leave the top past the last line, on the filler below it */
	if ((lnr)w->top > n - 1) w->top = (size_t)(n - 1);
	check_topfill(w, 0);
	s->bot += w->top - top0;       /* approximate w_botline */
	if (s->bot > (size_t)n) s->bot = (size_t)n;
	s->bv &= ~BOT_EXACT;
	if (w->line < w->top) {
		w->line = w->top;
		coladvance(e, w);
	}
	return w->top != top0;
}

/* cursor_correct_sms(): with 'smoothscroll' (on only inside
   scroll_with_sms() here) the cursor goes to the part of the top line in
   view.  No 'list' or 'showbreak', so sms_marker_overlap() is
   3 - win_col_off() at most. */
static void cursor_correct_sms(Editor *e, Win *w)
{
	if (!w->wrap || w->line != w->top) return;
	long so = p_so, w1 = width1(w), w2 = w1;
	long so_cols = so == 0 ? 0 : w1 + (so - 1) * w2;
	long space = (long)(w->h - 1) * w2;
	long size = so == 0 ? 0 : linesize(w, (lnr)w->top);
	if (w->top == 0 && w->skipcol == 0) so_cols = 0;     /* top of buffer: no scrolloff */
	else if (so_cols > space / 2) so_cols = space / 2;
	while (so_cols > size && so_cols - w2 >= w1 && w1 > 0) so_cols -= w2;
	if (so_cols >= w1 && so_cols > size) so_cols -= w1;
	long ex = w->w - w2, overlap = w->skipcol == 0 ? 0 : ex > 3 ? 0 : 3 - ex;
	long top = (long)w->skipcol + (so_cols ? so_cols : overlap);
	long bot = (long)w->skipcol + w1 + (long)(w->h - 1) * w2 - so_cols;
	long v = (long)win_vcol(e, w, NULL, NULL), col = v;
	if (col < top) {
		if (col < w1) col += w1;
		while (w2 > 0 && col < top) col += w2;
	} else
		while (w2 > 0 && col >= bot) col -= w2;
	if (col == v) return;
	w->want = (size_t)col;
	coladvance(e, w);
	/* coladvance() fails past the line's end: if the cursor is still
	   above the part in view, it goes to the next line */
	if (col > 0 && col >= linesize(w, (lnr)w->line) && w->skipcol > 0 && w->line + 1 < buf_lines(w->buf)
	    && (long)win_vcol(e, w, NULL, NULL) < (long)w->skipcol + overlap) {
		w->line++;
		w->col = 0;
		w->want = 0;
	}
}

/* cursor_down_inner() and cursor_up_inner() (core.h) */
size_t core_line_step(Editor *e, size_t line, long n)
{
	const Win *w = e->win;
	lnr l = (lnr)line, last = nlines(w) - 1;
	if (n > 0) {
		if (l + n >= last) l = last;
		else if (concealed(w))
			while (n--) {
				folded(w, l, NULL, &l);
				if (++l >= last) break;
			}
		else l += n;
	} else if (n < 0) {
		n = -n;
		if (n > l) l = 0;
		else if (concealed(w)) {
			folded(w, l, &l, NULL);
			while (n--) {
				if (--l <= 0) break;
				if (n > 0 || e->mode != MODE_INSERT) folded(w, l, &l, NULL);
			}
			if (l < 0) l = 0;
		} else l -= n;
	}
	return (size_t)(l > last ? last : l);
}

/* scroll_redraw(): scroll, keep scrolloff, and move the cursor at least a
   line if the view could not move; the view then stays (VALID_TOPLINE) */
static void scroll_redraw(Editor *e, Win *w, int up, long count)
{
	size_t ptop = w->top, pskip = w->skipcol, pline = w->line;
	int pfill = w->frame->s.topfill;
	if (up) scrollup(e, w, count);
	else scrolldown(e, w, count);
	cursor_correct(e, w);
	set_valid(w);
	while (w->top == ptop && w->skipcol == pskip && w->frame->s.topfill == pfill) {
		/* cursor_down(1), which fails in a closed fold that ends the
		   buffer, and cursor_up(1) */
		lnr z = (lnr)w->line;
		folded(w, z, NULL, &z);
		if (up) {
			if (w->line > pline || z + 1 >= nlines(w)) break;
		} else if (w->line < pline || ptop == 0 || w->line == 0) break;
		w->line = core_line_step(e, w->line, up ? 1 : -1);
		coladvance(e, w);      /* cursor_down(), cursor_up() */
		set_valid(w);
	}
	if (p_sms) cursor_correct_sms(e, w);
	if (w->line != pline) coladvance(e, w);
}

void core_scroll(Editor *e, long n)
{
	if (n > 0) scroll_redraw(e, e->win, 1, n);
	else if (n < 0) scroll_redraw(e, e->win, 0, -n);
	core_update(e);
}

/* coladvance() to screen column v: 0 (FAIL) when the character reached
   starts before v */
static int advance(Editor *e, Win *w, long v)
{
	size_t s, x;
	w->col = core_col_at(e, w->line, v < 0 ? 0 : (size_t)v, one_more(e));
	win_vcols(w, w->line, w->col, &s, &x);
	return v >= 0 && (long)s >= v;
}

/* scroll_line_len(): where the line's last character starts */
static long scroll_line_len(Editor *e, Win *w, size_t l)
{
	size_t n, s, x;
	const unsigned char *t = core_line(e, l, &n);
	if (!n) return 0;
	win_vcols(w, l, uni_gprev(t, n, n), &s, &x);
	return (long)s;
}

/* do_mousescroll_horiz(): none with 'wrap' */
static int scroll_horiz(Editor *e, Win *w, long left)
{
	if (w->wrap || (long)w->left == left) return 0;
	/* virtual_active() is Visual block mode ('virtualedit' block) */
	if (e->ks.visual != 22 && left > scroll_line_len(e, w, w->line)) {
		/* find_longest_lnum(): the longest line in view, the nearest the
		   cursor of those */
		lnr cur = (lnr)w->line, best = cur, bot = (lnr)w->frame->s.bot;
		if ((lnr)w->top <= cur && cur < bot) {
			long max = 0;
			best = -1;   /* Neovim's line 0, which the cursor line is nearer */
			for (lnr l = (lnr)w->top; l < bot; l++) {
				long n = scroll_line_len(e, w, (size_t)l);
				if (n > max || (n == max && labs(l - cur) < labs(best - cur))) max = n, best = l;
			}
		}
		w->line = (size_t)best;
		w->col = 0;
	}
	/* set_leftcol(): the cursor onto the first or last column in view,
	   then onto a character that starts there; past the line's end
	   leftcol follows the last one instead */
	w->left = (size_t)left;
	long last = left + width1(w) - 1;
	size_t v = win_vcol(e, w, NULL, NULL), s, x;
	int moved = 0;
	if ((long)v > last) moved = 1, advance(e, w, last);
	else if ((long)v < left) moved = 1, advance(e, w, left);
	win_vcols(w, w->line, w->col, &s, &x);
	if ((long)x > last) moved = 1, advance(e, w, (long)s - 1);
	else if ((long)s < left) {
		moved = 1;
		if (!advance(e, w, (long)x + 1)) w->left = s;
	}
	/* changed_cline_bef_curs(): update_topline() looks again, and the
	   cursor's column is found again in the mode the next key finds */
	w->frame->s.topvalid = w->vc.ok = 0;
	return moved;
}

int core_wheel(Editor *e, Win *w, int horiz, long n)
{
	Win *ow = e->win;
	Buf *ob = e->buf;
	int moved = 0;
	e->win = w, e->buf = w->buf;
	if (horiz) moved = scroll_horiz(e, w, n);
	else if (w != ow) scroll_redraw(e, w, n > 0, n > 0 ? n : -n);
	else core_scroll(e, n);
	e->win = ow, e->buf = ob;
	return moved;
}

/* scroll_with_sms(): scroll with 'smoothscroll' on, then finish a line left
   partly shown */
static int scroll_sms(Editor *e, Win *w, int dir, long count, long *curscount)
{
	size_t pskip = w->skipcol, ptop = w->top;
	int pfill = w->frame->s.topfill;
	p_sms = 1;
	scroll_redraw(e, w, dir > 0, count);
	/* a window narrower than its number column has no text width, where
	   Neovim's arithmetic overflows (measured: skipcol -2147483630 after
	   CTRL-D in a 3-column window with 'number'): nothing to finish */
	if (w->skipcol > 0 && width1(w) > 0) {
		int fix = dir;
		lnr d = (lnr)w->top - (lnr)ptop;
		if ((d < 0 ? -d : d) > (dir < 0)) fix = -dir;
		long w1 = width1(w), w2 = w1;
		long c = 1 + ((long)w->skipcol - w1 - 1) / w2;
		if (fix > 0) c = 1 + (linesize(w, (lnr)w->top) - (long)w->skipcol - w1 + w2 - 1) / w2;
		scroll_redraw(e, w, fix > 0, c);
		*curscount += c * (fix == dir ? 1 : -1);
	}
	p_sms = 0;
	return w->top != ptop || w->skipcol != pskip || w->frame->s.topfill != pfill;
}

static int screengo(Editor *e, Win *w, int dir, long dist);

/* pagescroll() */
/* -1 when neither the view nor the cursor moved: Neovim beeps (measured:
   a mapping stops after CTRL-D or CTRL-F at the end, CTRL-U or CTRL-B at
   the top) */
static int pagescroll(Editor *e, int dir, long count, int half)
{
	Win *w = e->win;
	lnr n = nlines(w);
	size_t pcol = w->col, pwant = w->want, pline = w->line;
	int moved = 0;
	if (half) {
		if (count) w->scroll = (size_t)(count < w->h ? count : w->h);
		long sc = w->scroll ? (long)w->scroll : (w->h / 2 > 1 ? w->h / 2 : 1);
		count = sc < w->h ? sc : w->h;
		long curscount = count;
		if (dir > 0 && ((lnr)w->top + w->h + count > n || concealed(w))) {
			long k = plines_top(w, (lnr)w->top, NULL, 0);
			if (k - count < w->h && (lnr)w->top < n - 1) {
				/* plines_m_win(): a closed fold is one row */
				long max = w->h + count, c = 0;
				lnr l = (lnr)w->top + 1;
				for (; l < n && c < max; l++) c += plines_full(w, l, &l, 0);
				if (l == n) c += fill(w, n);
				k += c < max ? c : max;
			}
			if (k < w->h + count) count = k - w->h;
		}
		if (count > 0) {
			moved = scroll_sms(e, w, dir, count, &curscount);
			w->line = pline;
			w->col = pcol;
			w->want = pwant;
		}
		if (w->wrap) screengo(e, w, dir, curscount);
		else w->line = core_line_step(e, w->line, dir > 0 ? curscount : -curscount);
	} else {
		/* get_scroll_overlap() */
		validate_botline(w);
		Bot b = comp_botline(w);
		int minh = w->h - 2, ov;
		if ((dir < 0 && w->top == 0) || (dir > 0 && b.bot >= n)) ov = minh + 2;
		else {
			Loff lo = { dir > 0 ? b.bot : (lnr)w->top - 1, 0, 0 };
			lo.fill = fill(w, dir > 0 ? b.bot : (lnr)w->top) - (dir > 0 ? b.filler : w->frame->s.topfill);
			lo.height = lo.fill > 0 ? 1 : plines_lim(w, lo.l, 1);
			int h1 = lo.height, h2, h3, h4;
			if (h1 > minh) ov = minh + 2;
			else {
				if (dir > 0) topline_back(w, &lo, 1); else botline_forw(w, &lo);
				h2 = lo.height;
				if (h2 == HUGE || h2 + h1 > minh) ov = minh + 2;
				else {
					if (dir > 0) topline_back(w, &lo, 1); else botline_forw(w, &lo);
					h3 = lo.height;
					if (h3 == HUGE || h3 + h2 > minh) ov = minh + 2;
					else {
						if (dir > 0) topline_back(w, &lo, 1); else botline_forw(w, &lo);
						h4 = lo.height;
						ov = h4 == HUGE || h4 + h3 + h2 > minh || h3 + h2 + h1 > minh ? minh + 1 : minh;
					}
				}
			}
		}
		count *= ov;
		moved = scroll_sms(e, w, dir, count, &count);
		if (moved) {
			validate_botline(w);
			b = comp_botline(w);
			lnr l = dir > 0 ? (lnr)w->top : b.bot - 1;
			w->line = (size_t)(l < 0 ? 0 : l);
		}
	}
	cursor_correct(e, w);
	w->line = fold_first(w, w->line);
	moved = moved || pcol != w->col || pline != w->line;
	/* beginline(BL_SOL | BL_FIX) with nostartofline: back to curswant */
	if (moved) coladvance(e, w);
	core_update(e);
	return moved ? 0 : -1;
}

int core_scroll_half(Editor *e, int dir, long count) { return pagescroll(e, dir, count, 1); }
int core_scroll_page(Editor *e, int dir, long count) { return pagescroll(e, dir, count ? count : 1, 0); }

/* nv_zet(): zt zz zb, then set_fraction() from w_wrow as it was: the
   scroll leaves it for the redraw */
void core_scroll_cursor(Editor *e, int how)
{
	Win *w = e->win;
	if (how == 't') scroll_cursor_top(e, w, 0, 1);
	else if (how == 'z') scroll_halfway(e, w, 1, 0);
	else scroll_cursor_bot(e, w, 0, 1);
	core_update(e);
	win_set_fraction(w);
}

/* nv_scroll(): H M L, then cursor_correct() for scrolloff, which Neovim
   leaves out under an operator (so 0) */
size_t core_screen_line(Editor *e, int how, long count, int so)
{
	Win *w = e->win;
	core_update(e);
	validate_botline(w);   /* w_empty_rows as win_update() left it, or comp_botline()'s */
	Bot b = stored(w);
	lnr n = nlines(w), l;
	if (count < 1) count = 1;
	if (how == 'L') {
		l = b.bot - 1;
		if (count - 1 >= b.bot) l = 0;
		else if (concealed(w))   /* a closed fold counts as one screen line */
			for (long k = count - 1; k > 0 && l > (lnr)w->top; k--) {
				folded(w, l, &l, NULL);
				if (l > (lnr)w->top) l--;
			}
		else l -= count - 1;
	} else {
		long k = 0;
		if (how == 'M') {
			/* the filler rows above the window do not count */
			int used = w->frame->s.topfill - fill(w, (lnr)w->top), half = (w->h - b.empty + 1) / 2;
			lnr z;
			for (; (lnr)w->top + k < n - 1; k++) {
				/* half a line's filler rows past the middle: the line before */
				if (k > 0 && used + fill(w, (lnr)w->top + k) / 2 >= half) { k--; break; }
				used += plines_lim(w, (lnr)w->top + k, 1) + fill(w, (lnr)w->top + k);
				if (used >= half) break;
				if (folded(w, (lnr)w->top + k, NULL, &z)) k = z - (lnr)w->top;
			}
			if (k > 0 && used > w->h) k--;
		} else if (concealed(w)) {
			/* a closed fold counts as one screen line, up to the last
			   line in view */
			lnr z = (lnr)w->top;
			for (k = count - 1; k-- > 0 && z < b.bot - 1; z++) folded(w, z, NULL, &z);
			k = z - (lnr)w->top;
		} else k = count - 1;
		l = (lnr)w->top + k < n - 1 ? (lnr)w->top + k : n - 1;
	}
	size_t keep = w->line;
	w->line = (size_t)l;
	if (so) cursor_correct(e, w);
	l = (lnr)w->line;
	w->line = keep;
	return (size_t)l;
}

/* nv_screengo() */
static int screengo(Editor *e, Win *w, int dir, long dist)
{
	long w1 = width1(w), w2 = w->w - win_numw(w), linelen = linesize(w, (lnr)w->line);
	int ok = 1, atend = 0;
	if (w2 == 0) w2 = 1;
	if (w->w) {
		long want = (long)w->want;
		if (w->want == WANT_EOL) {
			atend = 1;
			size_t v = win_vcol(e, w, NULL, NULL);
			if (w1 <= 0) want = 0;
			else {
				want = w1 - 1;
				if ((long)v > want) want += (((long)v - want - 1) / w2 + 1) * w2;
			}
		} else {
			long n = linelen > w1 ? ((linelen - w1 - 1) / w2 + 1) * w2 + w1 : w1;
			if (want > n - 1) want = n - 1;
		}
		while (dist--) {
			if (dir < 0) {
				if (want >= w1 && !folded(w, (lnr)w->line, NULL, NULL)) want -= w2;
				else {
					if (w->line == 0) { ok = 0; break; }
					w->line = core_line_step(e, w->line, -1);
					linelen = linesize(w, (lnr)w->line);
					if (linelen > w1) want += (((linelen - w1 - 1) / w2) + 1) * w2;
				}
			} else {
				long n = linelen > w1 ? ((linelen - w1 - 1) / w2 + 1) * w2 + w1 : w1;
				if (want + w2 < n && !folded(w, (lnr)w->line, NULL, NULL)) want += w2;
				else {
					if ((lnr)w->line >= nlines(w) - 1) { ok = 0; break; }
					w->line = core_line_step(e, w->line, 1);
					want %= w2;
					if (want >= w1) want -= w2;
					linelen = linesize(w, (lnr)w->line);
				}
			}
		}
		w->want = (size_t)want;
	}
	coladvance(e, w);
	if (w->col > 0 && w->wrap) {
		size_t v = win_vcol(e, w, NULL, NULL);
		long want = (long)w->want;
		if ((long)v > want && (want < w1 ? want > w1 / 2 : (want - w1) % w2 > w2 / 2)) {
			size_t len;
			const unsigned char *s = core_line(e, w->line, &len);
			w->col = uni_gprev(s, len, w->col);
		}
	}
	if (atend) w->want = WANT_EOL;
	return ok;
}

int core_screen_move(Editor *e, long n)
{
	Win *w = e->win;
	int r;
	if (!w->wrap) {
		/* cursor_down() and cursor_up(): they fail only at the first line
		   or in the last line, or a closed fold that ends the buffer */
		lnr z = (lnr)w->line;
		folded(w, z, NULL, &z);
		if ((n < 0 && w->line == 0) || (n > 0 && z >= nlines(w) - 1)) return -1;
		w->line = core_line_step(e, w->line, n);
		coladvance(e, w);
		r = 0;
	} else r = screengo(e, w, n < 0 ? -1 : 1, n < 0 ? -n : n) ? 0 : -1;
	core_update(e);
	return r;
}

/* core.h; jump_to_mouse()'s scroll for a drag past the window, then
   mouse_comp_pos(): a closed fold is one row, its first line (no filler
   or concealed lines) */
int core_mouse_pos(Editor *e, int row, int col, size_t *line, size_t *vcol)
{
	Win *w = e->win;
	lnr l, n = nlines(w);
	long count = 0;
	if (row < 0) {
		for (int first = 1; w->top > 0; first = 0) {
			count += plines_lim(w, (lnr)w->top - 1, 1);
			if (!first && count > -row) break;
			lnr t = (lnr)w->top;
			folded(w, t, &t, NULL);
			w->top = t ? (size_t)t - 1 : 0;   /* Neovim's w_topline 0, corrected to the first line */
		}
		w->frame->s.bv = 0;
		row = 0;
	} else if (row >= w->h) {
		for (int first = 1; (lnr)w->top < n - 1; first = 0) {
			count += plines_lim(w, (lnr)w->top, 1);
			if (!first && count > row - w->h + 1) break;
			lnr t = (lnr)w->top;
			int f = folded(w, t, NULL, &t);
			w->top = (size_t)t;   /* hasFolding() sets w_topline to the fold's end */
			if (f && t == n - 1) break;
			w->top++;
		}
		w->frame->s.bv = 0;
		row = w->h - 1;
	} else if (row == 0 && e->dragging && (lnr)w->line == n - 1 && w->line == w->top)
		w->frame->s.topvalid = 0;   /* the top row scrolls back once the text is up as far as it goes */
	int past = 0;
	for (l = (lnr)w->top; row > 0; l++) {
		int c = plines_lim(w, l, 0);
		if (w->skipcol > 0 && l == (lnr)w->top && width1(w) > 0)
			c -= w->skipcol > (size_t)width1(w) ? (int)(((long)w->skipcol - width1(w)) / width1(w)) + 1 : 1;
		if (c > row) break;
		folded(w, l, NULL, &l);
		if (l == n - 1) { past = 1; break; }
		row -= c;
	}
	/* Neovim keeps w_topline on the last line of a closed fold that ends
	   the text, and draws the fold from there; here the top goes back to
	   the fold's first line (test_core_fold.py's known difference) */
	w->top = fold_first(w, w->top);
	int off = win_numw(w);
	long v = col;
	/* in the number column: its line's first cell, but past the last line
	   the column as it is (mouse_comp_pos()) */
	if (!past) v = (col < off ? off : col) + (long)row * (w->w - off) + (l == (lnr)w->top ? (long)w->skipcol : 0);
	if (!w->wrap) v += (long)w->left;
	v -= off;
	*line = (size_t)l;
	*vcol = v < 0 ? 0 : (size_t)v;
	return past;
}
