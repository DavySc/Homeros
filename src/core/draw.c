/* Drawing the screen: windows (drawscreen.c win_update(), drawline.c
   win_line()), status lines (statusline.c build_stl_str_hl() with the
   default 'statusline'), the command line and the completion popup
   (popupmenu.c).  Allocates nothing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_int.h"
#include "debug.h"
#include "fold.h"
#include "git.h"
#include "sql.h"
#include "lsp.h"
#include "syntax.h"
#include "uni.h"

/* A cluster into the grid.  One that starts with a character that would
   join a space is drawn on a space (utf_iscomposing_first(),
   schar_from_buf_first()); the grid cuts what is then too long. */
static void put(Grid *g, int r, int c, const unsigned char *s, size_t n, int width)
{
	unsigned char b[1 + GRID_CLUSTER_MAX] = " ";
	if (s[0] >= 0x80) {
		size_t k = uni_len(s, n, 0);
		memcpy(b + 1, s, k);
		if (uni_glen(b, k + 1, 0) > 1) {
			if (n > GRID_CLUSTER_MAX) n = GRID_CLUSTER_MAX;
			memcpy(b + 1, s, n);
			s = b;
			n++;
		}
	}
	grid_put(g, r, c, s, n, width, ATTR_NONE);
}

/* The text area of window w: a cell put at window row r, column c, clipped
   to the window. */
static void wput(Grid *g, const Win *w, int r, int c, const unsigned char *s, size_t n, int width)
{
	if (c >= 0 && c + width <= w->w) put(g, w->y + r, w->x + c, s, n, width);
}

/* Window w's cell at row r, column c, or NULL past the window or the grid:
   a window can reach past a terminal that shrank (see grid_put). */
static Cell *wcell(Grid *g, const Win *w, int r, int c)
{
	int y = w->y + r, x = w->x + c;
	return c >= 0 && c < w->w && y >= 0 && y < g->rows && x >= 0 && x < g->cols ? &g->c[y * g->cols + x] : NULL;
}

static void wputs(Grid *g, const Win *w, int r, int c, const char *s, unsigned char face)
{
	for (; *s; s++, c++) {
		wput(g, w, r, c, (const unsigned char *)s, 1, 1);
		Cell *z = wcell(g, w, r, c);
		if (z) z->face = face;
	}
}

/* face on n cells of screen row r from column c */
static void paint(Grid *g, int r, int c, int n, unsigned char face)
{
	for (; n > 0 && r < g->rows && c < g->cols; n--, c++) if (c >= 0) g->c[r * g->cols + c].face = face;
}

/* Cell j of the character s (k bytes) that takes width cells: a tab is
   spaces, a control character ^X, an invalid byte or what cannot be
   printed in hex (transchar_hex()). */
static void put_cell(Grid *g, const Win *w, int r, int c, const unsigned char *s, size_t k, int j,
                     int width, unsigned char face, unsigned char bg, unsigned char ul)
{
	static const char hex[] = "0123456789abcdef";
	unsigned char b;
	if (*s == '\t') b = ' ';
	else if (*s < 0x20 || *s == 0x7f) b = j ? (unsigned char)(*s == 0x7f ? '?' : *s + 0x40) : '^';
	else if (width >= 4) {
		/* <xx> or <xxxx>: width - 2 hex digits of the byte or code point */
		unsigned c = k == 1 ? *s : uni_cp(s, k, 0);
		for (int d = width - 2 - j; d > 0; d--) c /= 16;
		b = j == 0 ? '<' : j == width - 1 ? '>' : (unsigned char)hex[c % 16];
	}
	else if (j) return;
	else { b = 0; wput(g, w, r, c, s, k, width); }
	if (b) wput(g, w, r, c, &b, 1, 1);
	Cell *z = wcell(g, w, r, c);
	if (z) { z->face = face; z->bg = bg; z->ul = ul; }
}

/* vim.diagnostic with Neovim 0.12's defaults (signs, underline) and
   virtual_text = {current_line = true} (Davy's pick).  The diagnostics
   that start on line l, [*lo, *hi) of the array returned: lsp.h keeps
   them sorted by start, diagnostic_lines() groups them by lnum */
static const LspDiag *diags_on(const Win *w, size_t l, int *lo, int *hi)
{
	int n, a = 0, z;
	const LspDiag *v = lsp_diags(w->buf->lsp, &n);
	const Text *t = w->buf->text;
	/* past the last line: on it (vim.diagnostic.set() clamps the row) */
	size_t ls = text_line_start(t, l), le = l + 1 < text_lines(t) ? text_line_start(t, l + 1) : (size_t)-1;
	for (z = n; a < z; ) {
		int m = (a + z) / 2;
		if (v[m].a < ls) a = m + 1;
		else z = m;
	}
	for (z = a; z < n && v[z].a < le; z++) {}
	*lo = a, *hi = z;
	return v;
}

/* The bytes [*a, *z) d underlines: vim.hl.range() from (lnum, min(col,
   #line - 1)) to (end_lnum, end_col), each row clamped to the last line
   and each column to its line's end, the two swapped if the end comes
   first (an end past the last line can: measured), one character where
   they meet (getregionpos()) */
static void diag_span(const Text *t, const LspDiag *d, size_t *a, size_t *z)
{
	size_t nl = text_lines(t), al = text_line_of(t, d->a), zl = text_line_of(t, d->z);
	size_t ca = d->a - text_line_start(t, al), cz = d->z - text_line_start(t, zl);
	if (al >= nl) al = nl - 1;
	if (zl >= nl) zl = nl - 1;
	size_t s = text_line_start(t, al), n = text_line_start(t, al + 1) - 1 - s;
	size_t es = text_line_start(t, zl), en = text_line_start(t, zl + 1) - 1 - es;
	*a = s + (ca < n ? ca : n ? n - 1 : 0);
	*z = es + (cz < en ? cz : en);
	if (*z < *a) { size_t x = *a; *a = *z; *z = x; }
	else if (*z == *a) (*z)++;
}

/* 0 error .. 3 hint, for the FACE_DIAG_* of each kind (lsp.h: sev is 1
   .. 4; the client maps any other to an error) */
static int sev(const LspDiag *d) { return d->sev - 1; }

/* a sign (one cell, UTF-8 s) and the blank after it, both in face */
static void put_sign(Grid *g, const Win *w, int r, const char *s, unsigned char face)
{
	wput(g, w, r, 0, (const unsigned char *)s, strlen(s), 1);
	Cell *z = wcell(g, w, r, 0);
	if (z) z->face = face;
	wputs(g, w, r, 1, " ", face);
}

/* The number column of line l (get_line_number_str()): relative to the
   cursor line, which shows its own number left-aligned, in CursorLineNr
   ('cursorline', get_line_number_attr()).  Returns the column the "<<<"
   marker reaches (0: none), which the text leaves. */
static int put_number(Grid *g, const Win *w, int r, size_t l, int top_skipped)
{
	char b[40];
	int sg = win_signw(w), nw = win_numw(w) - sg - 1;
	size_t rel = win_rel(w, l);
	unsigned char face = rel ? FACE_LINE_NR : FACE_CURSOR_LINE_NR;
	*b = 0;
	if (nw > 0) {
		snprintf(b, sizeof b, rel ? "%*zu " : "%-*zu ", nw, rel ? rel : l + 1);
		wputs(g, w, r, sg, b, face);
	}
	/* the sign column ('signcolumn' auto: one sign): the highest priority's,
	   nvim-dap's DapStopped (22) and DapBreakpoint (21) with Visual
	   Studio's dot, then vim.diagnostic's (10): the last of those that
	   start on the line (equal priorities: the newest extmark; measured),
	   then gitsigns' (6) */
	int lo, hi, k = sg ? debug_sign(w->buf, l) : 0;
	const LspDiag *v = sg && !k ? diags_on(w, l, &lo, &hi) : NULL;
	if (k) put_sign(g, w, r, k == 2 ? "\xe2\x86\x92" : k == 3 ? "\xe2\x8a\x95" : k == 4 ? "\xe2\x97\x86" : k == 5 ? "\xe2\x97\x8b" : "\xe2\x97\x8f", k == 2 ? FACE_DEBUG_STOPPED : FACE_DEBUG_BREAKPOINT);
	else if (v && hi > lo) {
		char sign[2] = { "EWIH"[sev(&v[hi - 1])], 0 };
		put_sign(g, w, r, sign, (unsigned char)(FACE_DIAG_ERROR + sev(&v[hi - 1])));
	} else if (sg && (k = git_sign(w->buf, l)))
		put_sign(g, w, r, k == '_' ? "\xe2\x96\x81" : "\xe2\x94\x83", k == '+' ? FACE_GIT_ADD : k == '~' ? FACE_GIT_CHANGE : FACE_GIT_DELETE);
	if (!top_skipped) return 0;
	/* skipcol hides the line's start: "  5" becomes "--5" and three '<'
	   follow the digits, over the text's first cells when the digits fill
	   the column (win_line(), draw_lnum_col(); measured on lines 9, 10, 100) */
	int d = 0;
	for (; b[d] == ' '; d++) wputs(g, w, r, sg + d, "-", face);
	while (b[d] >= '0' && b[d] <= '9') d++;
	/* after the row's first digits: none where a sign column starts it,
	   so over it, nor with nonumber: over the text's first cells (measured) */
	if (sg) d = -sg;
	wputs(g, w, r, sg + d, "<<<", FACE_NON_TEXT);
	return sg + d + 3;
}

static int line_rows(const Win *w, size_t l)
{
	int tw = w->w - win_numw(w);
	if (!w->wrap || tw <= 0) return 1;
	size_t v = win_vcol_end(w, l), skip = l == w->top ? w->skipcol : 0;
	return v <= skip ? 1 : (int)((v - skip + (size_t)tw - 1) / (size_t)tw);
}

/* grid_puts() for virtual text: a double-width character cut at the edge
   leaves a blank in its colour (measured) */
static int vt_puts(Grid *g, int y, int x, int end, const char *s, size_t n, int f)
{
	int z = grid_puts(g, y, x, end, s, n, ATTR_NONE, f);
	return z < end && x + grid_width(s, n) > end ? grid_puts(g, y, z, end, " ", 1, ATTR_NONE, f) : z;
}

/* and text with no background of its own (hl_mode combine: on CursorLine) */
static int vt_over(Grid *g, int y, int x, int end, const char *s, int f, unsigned char cl)
{
	int z = vt_puts(g, y, x, end, s, strlen(s), f);
	for (; x < z; x++) g->c[y * g->cols + x].bg = cl;
	return z;
}

/* the texts after a line's end and the blank there (eol virt_text), cut at
   the window's edge: the ne pieces ev (Buf.eol) and a blank, then the
   diagnostics [lo, hi) of v as _get_virt_text_chunks() lays them out: 4
   blanks, a '■' in each one's colour, a blank and the last one's message,
   its "\r" dropped, each "\n" two blanks, each Tab blanks to the row's
   next multiple of 8 (measured) */
static void draw_vt(Grid *g, const Win *w, int row, int nw, int c, const VirtText *ev, int ne, const LspDiag *v, int lo, int hi, unsigned char cl)
{
	int y = w->y + row, end = w->x + w->w < g->cols ? w->x + w->w : g->cols, x = w->x + nw + c;
	if (y >= g->rows || x >= end) return;
	for (int k = 0; k < ne; k++) x = vt_over(g, y, x, end, ev[k].s, ev[k].face, cl);
	if (hi <= lo) return;
	x = vt_over(g, y, x, end, ne ? "     " : "    ", FACE_NONE, cl);
	for (int k = lo; k < hi; k++) x = vt_puts(g, y, x, end, "\xe2\x96\xa0", 3, FACE_DIAG_VT_ERROR + sev(&v[k]));
	int f = FACE_DIAG_VT_ERROR + sev(&v[hi - 1]);
	x = vt_puts(g, y, x, end, " ", 1, f);
	for (const char *m = v[hi - 1].msg; m && *m; ) {
		size_t n = strcspn(m, "\r\n\t");
		x = vt_puts(g, y, x, end, m, n, f);
		if (m[n] == '\n') x = vt_puts(g, y, x, end, "  ", 2, f);
		if (m[n] == '\t') x = vt_puts(g, y, x, end, "        ", (size_t)(8 - (x - w->x - nw) % 8), f);
		m += n + (m[n] != 0);
	}
}

/* An overlay (virt_text_pos 'overlay', win_line()) of the clusters s[0, n),
   reps times, at screen column v of line l from window row r, the overlay
   starting at s0: drawn from the view's first column when s0 is before it
   (leftcol, skipcol; measured: leftcol 1 to 39, the review of PR 56), cut
   at the end of s0's row (measured: the rest of a heading marker that wraps
   stays as typed), under skipcol's "<<<".  Its cells take face and bg, as
   hl_mode 'replace' (measured: a bullet's '.' over a heading's background
   has none).  Returns the column after it. */
static size_t over(Grid *g, const Win *w, int r, size_t skip, int cover, size_t s0, size_t v,
                   const char *s, size_t n, size_t reps, unsigned char face, unsigned char bg)
{
	const unsigned char *u = (const unsigned char *)s;
	int nw = win_numw(w), tw = w->w - nw;
	size_t d = skip > s0 ? skip - s0 : 0, x0 = s0 + d - skip;
	if (s0 == (size_t)-1) return v;   /* a mark past the window's end */
	for (; reps; reps--)
		for (size_t i = 0, k; i < n; i += k) {
			/* file text (an info string) as draw_line draws it: a tab as
			   blanks, a control character as ^X, an invalid byte as <xx>
			   (measured: Neovim's overlay does the same) */
			k = uni_glen(u, n, i);
			int cw = core_cellw(w, u, n, i, v);
			cw -= cw == 3 && u[i] != '\t';
			/* a character that does not fit the row's end: blanks there
			   (measured) */
			size_t e = v + d - skip + (size_t)cw - 1;
			int fit = e / (size_t)tw == x0 / (size_t)tw && (w->wrap || e < (size_t)tw);
			for (int j = 0; j < cw; j++, v++) {
				size_t x = v + d - skip;
				if (x / (size_t)tw != x0 / (size_t)tw || (!w->wrap && x >= (size_t)tw)) return v;
				int row = r + (int)(x / (size_t)tw), c = nw + (int)(x % (size_t)tw);
				if (row >= w->h || (row == r && c < cover)) continue;
				if (fit) put_cell(g, w, row, c, u + i, k, j, cw, face, bg, 0);
				else put_cell(g, w, row, c, (const unsigned char *)" ", 1, 0, 1, face, bg, 0);
			}
		}
	return v;
}

/* Background bg (hl_eol) on line l's cells from screen column b0 to the
   window's edge, on every row, but a '>' filler cell (NonText) an overlay
   left: win_line() gives it extra_attr alone (measured: a heading's and a
   code block's; a '<' takes a code block's) */
static void bar(Grid *g, const Win *w, size_t l, int r, size_t skip, int cover, size_t b0, unsigned char bg)
{
	int nw = win_numw(w), tw = w->w - nw, rows = line_rows(w, l);
	for (int k = 0; k < rows && r + k < w->h; k++)
		for (int c = nw; c < w->w; c++) {
			Cell *z = wcell(g, w, r + k, c);
			if (skip + (size_t)k * (size_t)tw + (size_t)(c - nw) >= b0 && z && !(k == 0 && c < cover) && !(z->face == FACE_NON_TEXT && z->ch[0] == '>'))
				z->bg = bg;
		}
}

/* The first byte of b[i, n) that is not a blank or a tab, or n */
static size_t blanks(const char *b, size_t n, size_t i)
{
	while (i < n && (b[i] == ' ' || b[i] == '\t')) i++;
	return i;
}

/* What render-markdown 8.14 draws over line l (Davy's Neovim, its
   defaults) at conceallevel 0: what it conceals is not drawn yet.  Screen
   columns: a0 of byte md->mark, a1 of the first non-blank from it, b1 of
   md->item, t0 of md->task_col. */
static void draw_md(Grid *g, const Win *w, size_t l, int r, size_t skip, int cover, const SyntaxMd *md,
                    size_t a0, size_t a1, size_t b1, size_t t0)
{
	char b[256];
	size_t n = text_read(w->buf->text, text_line_start(w->buf->text, l), b, sizeof b), v;
	/* the backgrounds first: an overlay's cells take its own */
	unsigned char hb = (unsigned char)(FACE_HEADING_1_BG + md->head - 1);
	if (md->head) bar(g, w, l, r, skip, cover, a0, hb);
	if (md->code == 2) bar(g, w, l, r, skip, cover, a0, FACE_MD_CODE_BG);
	if (md->task) {
		/* checkbox.lua: the icon and its blank, right_pad 1 (never on
		   the cursor line: there the text is as typed) */
		static const char *const icon[] = { "\xf3\xb0\x84\xb1 ", "\xf3\xb0\xb1\x92 ", "\xf3\xb0\xa5\x94 " };
		int k = md->task == ' ' ? 0 : md->task == 'x' ? 1 : 2;
		over(g, w, r, skip, cover, t0, over(g, w, r, skip, cover, t0, t0, icon[k], 5, 1,
		     k == 0 ? FACE_MARKUP_LIST_UNCHECKED : k == 1 ? FACE_MARKUP_LIST_CHECKED : FACE_MARKUP_RAW, 0),
		     " ", 1, 1, FACE_NONE, 0);
	} else if (md->list) {
		/* bullet.lua: from the marker on, a blank per blank character it
		   starts with (a tab too: str.spaces), then the icon by nesting
		   level or, ordered (ordered_icons), the marker's number if above
		   1, else the item's ordinal, and '.'; one wider than the marker
		   is inline text there, before the marker, which the core does not
		   draw yet: it is left as typed rather than hide the item's text */
		char o[24];
		size_t q = blanks(b, n, md->item), x = 0;
		for (size_t j = q; j < n && b[j] >= '0' && b[j] <= '9'; j++) x = x * 10 + (size_t)(b[j] - '0');
		static const char icon[] = "\xe2\x97\x8f\xe2\x97\x8b\xe2\x97\x86\xe2\x97\x87";
		size_t k = md->ordered ? (size_t)snprintf(o, sizeof o, "%zu.", x > 1 ? x : md->index) : 3;
		if (!md->ordered || k <= md->iend - q) over(g, w, r, skip, cover, b1, over(g, w, r, skip, cover, b1, b1, " ", 1, q - md->item, FACE_MD_BULLET, 0),
		     md->ordered ? o : icon + (md->list - 1) % 4 * 3, k, 1, FACE_MD_BULLET, 0);
	}
	/* after the marker's, over it where both start before the view
	   (measured) */
	if (md->head) {
		/* heading.lua, position 'overlay', width 'full': the indent and
		   the n '#' and the cell after them become blanks, the level's icon
		   (nf-md-numeric_1_circle_outline to 6: U+F0CA1 to U+F0CAB by twos)
		   and a blank, on the level's background */
		unsigned char f = (unsigned char)(FACE_MARKUP_HEADING_1 + md->head - 1);
		const char icon[] = { '\xf3', '\xb0', '\xb2', (char)(0xa1 + 2 * (md->head - 1)) };
		v = over(g, w, r, skip, cover, a0, a0, " ", 1, a1 - a0 + md->head - 1, f, hb);
		over(g, w, r, skip, cover, a0, over(g, w, r, skip, cover, a0, v, icon, 4, 1, f, hb), " ", 1, 1, f, hb);
	}
	if (md->code == 1 && md->nlang && md->lang + md->nlang <= n) {
		/* code.lua, language(): from the fence on, a '█' per blank
		   character it starts with (str.spaces), the
		   info string (the language as Normal, the rest as @label) on
		   RenderMarkdownCode's background, then '█' to the row's end */
		const char *blk = "\xe2\x96\x88";
		v = over(g, w, r, skip, cover, a0, a0, blk, 3, blanks(b, n, md->mark) - md->mark, FACE_MD_CODE_BORDER, 0);
		v = over(g, w, r, skip, cover, a0, v, b + md->info, md->lang - md->info, 1, FACE_LABEL, FACE_MD_CODE_BG);
		v = over(g, w, r, skip, cover, a0, v, b + md->lang, md->nlang, 1, FACE_NONE, FACE_MD_CODE_BG);
		/* (the row ends before b's 256 bytes do, but in a wider window) */
		size_t e = md->info + md->ninfo < n ? md->info + md->ninfo : n;
		v = over(g, w, r, skip, cover, a0, v, b + md->lang + md->nlang, e - md->lang - md->nlang, 1, FACE_LABEL, FACE_MD_CODE_BG);
		over(g, w, r, skip, cover, a0, v, blk, 3, (size_t)w->w, FACE_MD_CODE_BORDER, 0);
	}
}

/* win_line()'s cell after a line's end, d columns into the view from
   row r: a blank there, or the last cell of the row the line ends on when
   the end is past the window's edge */
static Cell *eol_cell(Grid *g, const Win *w, int r, size_t d, int tw, int nw)
{
	int full = w->wrap ? d && d % (size_t)tw == 0 : d >= (size_t)tw;
	d -= (size_t)full;
	int row = w->wrap ? r + (int)(d / (size_t)tw) : r, c = nw + (int)(d % (size_t)tw);
	if (!full) wput(g, w, row, c, (const unsigned char *)" ", 1, 1);
	return row < w->h ? wcell(g, w, row, c) : NULL;
}

/* keys_hl's match of line l that holds byte i or comes after it (an empty
   one at i), from the match [*ms, *mz) found before; 0 when none */
static int hl_at(Editor *e, const Win *w, size_t l, size_t i, int mh, size_t *ms, size_t *mz)
{
	while (mh && (*mz > *ms ? i >= *mz : i > *ms)) mh = keys_hl(e, w, l, *mz > *ms ? *mz : i, ms, mz);
	return mh;
}

/* a line's 'hlsearch' matches, as hl_at() meets them: line_in()'s list
   (it grows to the most matches a line had, then stays) */
typedef struct { size_t a, z, h; } HlMatch;   /* no padding: the memo keys it */
static HlMatch *hlm;
static size_t hlmc;

/* The window the user types in (curwin), in whichever frame is drawn: its
   Visual area, yank flash, cursor line and mode belong to it alone */
static const Win *typing;

/* win_line()'s Visual area of line l in w ('selection' inclusive), or
   vim.hl.on_yank()'s flash (Davy's my-nvim): vim.hl.range() from '[ to ']
   inclusive (a block: its screen columns) in IncSearch, over the text only
   (no hl_eol) and only in the current window (the one it was yanked in:
   the flash is gone before another can be entered).  :s's c flag shows
   its match (ks.inc) the same way.  Cells [*from, *to),
   none if *from >= *to, less the cursor's [*xf, *xt], which Visual's block
   cursor shows (noinvcur: its cell, both of a double-width character's).
   Windows on the current buffer show the Visual area too.  Returns the
   area's face. */
static unsigned char visual(Editor *e, Win *w, size_t l, size_t *from, size_t *to, size_t *xf, size_t *xt)
{
	const Win *cw = typing;
	const KeyArea *ka = e->ks.yank.type ? &e->ks.yank : e->ks.inc.type ? &e->ks.inc : NULL;
	int y = ka != NULL, type = y ? ka->type : e->ks.visual;
	size_t cl = y ? ka->l2 : cw->line, cc = y ? ka->c2 : cw->col, vl = y ? ka->l1 : e->ks.vline,
	       vc = y ? ka->c1 : e->ks.vcol, a, b, c, d, n;
	*from = *xf = 1;
	*to = *xt = 0;
	if (!type || (y ? w != cw : w->buf != typing->buf)) return 0;
	/* ltoreq(): the cursor is the top end unless VIsual is before it */
	int vtop = vl < cl || (vl == cl && vc < cc);
	size_t tl = vtop ? vl : cl, tc = vtop ? vc : cc, bl = vtop ? cl : vl, bc = vtop ? cc : vc;
	if (l < tl || l > bl) return 0;
	if (type == 22 && y) {
		/* a yanked block: its screen columns (the register's width) */
		*from = vc;
		*to = cc + 1;
	} else if (type == 22) {
		/* block: w_old_cursor_fcol and _lcol (getvcols()), to the line's
		   end after $ */
		win_vcols(w, cl, cc, &a, &b);
		win_vcols(w, vl, vc, &c, &d);
		*from = a < c ? a : c;
		*to = cw->want == WANT_EOL ? (size_t)-1 : (b > d ? b : d) + 1;
	} else {
		*from = 0;
		*to = (size_t)-1;
		if (l == tl && type == 'v') {
			win_vcols(w, tl, tc, from, &b);
			core_line(e, tl, &n);
			if (tc >= n) *to = *from + 1;
		}
		if (l == bl && type == 'v') {
			win_vcols(w, bl, bc, &a, &b);
			*to = b + 1;
		}
	}
	if (y) {
		/* a block's extmarks cover whole characters (getregionpos()
		   bytes): every character its columns touch */
		LineIt it;
		const unsigned char *s;
		size_t f = *from, t = *to, v = 0, k, n2;
		lit_init(&it, w->buf, l);
		for (; type == 22 && (k = lit_next(&it, &s)); v += n2) {
			n2 = (size_t)core_cellw(w, s, k, 0, v);
			if (v < t && v + n2 > f) {
				if (v < *from) *from = v;
				if (v + n2 > *to) *to = v + n2;
			}
		}
		return FACE_INC_SEARCH;
	}
	if (w == cw && l == cw->line) {
		*xf = win_vcol(e, w, NULL, xt);
		const unsigned char *t = core_line(e, cw->line, &n);
		if (cw->col >= n || t[cw->col] < 0x80 || uni_width(t, n, cw->col) < 2) *xt = *xf;
	}
	return FACE_VISUAL;
}

/* The extra cursors (Buf.mc) on the line of bytes [ls, le], le its line
   break, where one draws in the cell past the line's end (mcursor.lua's
   display_win()); a buffer that only grows, to the most a line had */
static size_t mc_line(const Buf *b, size_t ls, size_t le, const size_t **v)
{
	static size_t *on, cap;
	const MCursor *a = (const MCursor *)b->mc.s;
	size_t n = 0;
	for (size_t i = 0; i < b->mc.n / sizeof *a; i++) {
		if (a[i].at < ls || a[i].at > le) continue;
		if (n == cap) {
			size_t *p = realloc(on, (cap * 2 + 16) * sizeof *on);
			if (!p) break;
			on = p, cap = cap * 2 + 16;
		}
		on[n++] = a[i].at;
	}
	*v = on;
	return n;
}

static int mc_on(const size_t *v, size_t n, size_t at)
{
	while (n--) if (v[n] == at) return 1;
	return 0;
}

/* What line l shows besides its text and colours, worked out before it
   is drawn: the line memo (draw_win) compares it to tell whether a line
   would draw as it did. */
typedef struct {
	size_t ls, le;                     /* where the line and the next start */
	/* from here to cs the memo keys as bytes (line_key) */
	/* render-markdown's marks on the line (draw_md), if on; rm (see
	   line_in) */
	SyntaxMd md;
	int on, rm;
	/* the Visual area or flash, visual()'s; eol: its line-end cell may be
	   inverted (block mode: only on the lines of the area's two ends) */
	size_t from, to, xf, xt;
	unsigned char area, flash, cl, eol;
	/* the line that shows the diagnostics' virtual text */
	int vt;
	size_t nm;                         /* matches in hlm */
	/* conceal (win_line(): conceallevel=2): spans drawn as one character
	   or none, but not on the current window's cursor line unless
	   'concealcursor' has the mode (Org's "n", Davy's choice: entities stay
	   drawn under the cursor as in Emacs; conceal_cursor_line()), nor in
	   the Visual area */
	int cur;
	size_t nc;
	int nu;
	Conceal cs[64];
	/* the diagnostics' underline: [a, z) of those over the line
	   (diag_span()).  Of those over a byte the one that starts last wins,
	   of two that start together the earlier: equal extmark priorities,
	   so the order decor_redraw_line() meets them in (the marktree puts
	   a newer mark before an older one at its position; measured: with
	   more at one place its B-tree's order, not copied, see
	   tests/test_core_diag.py).  Kept: the last 64 */
	struct { size_t a, z; unsigned char f; } us[64];
	/* the extra cursors on the line (mc_line()) */
	size_t nmc;
	const size_t *mv;
	/* the texts after its end (Buf.eol) */
	int ne;
	const VirtText *ev;
} LineIn;

/* rm: render-markdown draws the line (2), or only what its anti_conceal
   leaves on the cursor line, a code block's background (1;
   anti_conceal.ignore), or nothing (0; see draw_win) */
static int line_in(Editor *e, Win *w, size_t l, int rm, LineIn *in)
{
	struct Syntax *syn = w->buf->syn;
	const Text *t = w->buf->text;
	/* padding too: the memo compares these bytes */
	memset(&in->md, 0, (size_t)((char *)in->cs - (char *)&in->md));
	in->rm = rm;
	in->on = rm && syntax_md(syn, t, l, &in->md);
	in->area = visual(e, w, l, &in->from, &in->to, &in->xf, &in->xt);
	in->flash = in->area && e->ks.yank.type;
	in->eol = e->ks.visual != 22 || l == typing->line || l == e->ks.vline;
	in->vt = l == (w->buf == typing->buf ? typing->line : w->line);
	const char *cm = w->buf->concealcursor;
	in->cur = w == typing && l == w->line;
	int hide = !in->cur || (cm && strchr(cm, e->ks.visual ? 'v' : e->mode == MODE_INSERT ? 'i' : e->mode == MODE_CMDLINE ? 'c' : 'n'));
	in->nc = syn && w->conceal && hide && in->area != FACE_VISUAL ? syntax_conceal(syn, l, in->cs, 64) : 0;
	int nd;
	const LspDiag *dv = lsp_diags(w->buf->lsp, &nd);
	/* (one past the last line is on it: diag_span()) */
	size_t ls = in->ls = text_line_start(t, l), le = in->le = text_line_start(t, l + 1), lim = l + 1 < text_lines(t) ? le : (size_t)-1;
	in->ne = w->buf->eol ? w->buf->eol(w->buf, l, &in->ev) : 0;
	in->nmc = w->buf->mc.n ? mc_line(w->buf, ls, le - 1, &in->mv) : 0;
	/* the Lean abbreviation being typed (snip.c), VS Code's underline */
	if (e->under.b == w->buf && e->under.a < le && e->under.z > ls)
		in->us[in->nu].a = e->under.a, in->us[in->nu].z = e->under.z, in->us[in->nu++].f = FACE_MARKUP_UNDERLINE;
	for (size_t k = 0; k < (size_t)nd && dv[k].a < lim; k++) {
		size_t a, z;
		if (dv[k].z < ls) continue;	/* ends before this line: skip without diag_span's walk */
		diag_span(t, &dv[k], &a, &z);
		if (a + 1 >= le || z <= ls || z <= a) continue;
		if (in->nu == 64) memmove(in->us, in->us + 1, --in->nu * sizeof *in->us);
		in->us[in->nu].a = a, in->us[in->nu].z = z, in->us[in->nu++].f = (unsigned char)(FACE_DIAG_UNDER_ERROR + sev(&dv[k]));
	}
	/* 'cursorline' (Davy's pick of the UI proposals): CursorLine under the
	   text area of the cursor line's rows, below syntax and render-markdown
	   (low priority: it has no fg), in the current window only, not in
	   Visual mode (win_line()); not under skipcol's "<<<" */
	in->cl = in->cur && w != e->pop && !e->ks.visual ? FACE_CURSOR_LINE : 0;
	/* the matches, at each character's first byte and the line's end,
	   as draw_line meets them */
	size_t ms = 0, mz = 0, i = 0, k;
	int mh = keys_hl(e, w, l, 0, &ms, &mz);
	if (!mh) return 0;
	LineIt it;
	const unsigned char *s;
	lit_init(&it, w->buf, l);
	do {
		if (!(mh = hl_at(e, w, l, i, mh, &ms, &mz))) break;
		if (in->nm && hlm[in->nm - 1].a == ms && hlm[in->nm - 1].z == mz) continue;
		if (in->nm == hlmc) {
			HlMatch *n = realloc(hlm, (hlmc ? 2 * hlmc : 64) * sizeof *n);
			if (!n) return -1;
			hlm = n, hlmc = hlmc ? 2 * hlmc : 64;
		}
		hlm[in->nm++] = (HlMatch){ ms, mz, (size_t)mh };
	} while ((k = lit_next(&it, &s)) && ((i += k), 1));
	return 0;
}

/* hl_at() over in's matches, from the *k-th on: the one that holds byte i
   or comes after it, [*ms, *mz), and its keys_hl() answer; 0 when none */
static int match_at(const LineIn *in, size_t i, size_t *k, size_t *ms, size_t *mz)
{
	while (*k < in->nm && (hlm[*k].z > hlm[*k].a ? i >= hlm[*k].z : i > hlm[*k].a)) ++*k;
	if (*k == in->nm) return 0;
	*ms = hlm[*k].a, *mz = hlm[*k].z;
	return (int)hlm[*k].h;
}

/* Line l from window row r: in rows of the text width with wrap (the top
   line from skipcol), else one row from leftcol, showing in (line_in()'s).
   It reads nothing of the editor but in and w, so the memo's key (in, the
   text, its colours and w's fields) holds all it draws from.  Returns 1 if
   the line was drawn to its end. */
static int draw_line(Grid *g, Win *w, size_t l, int r, const LineIn *in)
{
	int nw = win_numw(w), tw = w->w - nw;
	size_t skip = w->wrap ? (l == w->top ? w->skipcol : 0) : w->left;
	int cover = put_number(g, w, r, l, w->wrap && skip && l == w->top);
	/* no room for text: with wrap, win_line() wraps the number column itself
	   and the line takes the rest of the window */
	if (tw <= 0) return !w->wrap;
	LineIt it;
	const unsigned char *s;
	size_t k, v = 0, i = 0, ls = in->ls, f0 = (size_t)-1;
	unsigned char fc[256], bc[256] = { 0 };   /* faces and backgrounds of bytes [f0, f0 + 256) of the line */
	struct Syntax *syn = w->buf->syn;
	int faced = syn || w->buf->faces;     /* Buf.faces draws in syntax_faces' place */
	/* drawn: 1 to the line's end, 0 cut at the window's bottom, 2 cut at its
	   right edge.  Of render-markdown's marks (draw_md): screen columns a0,
	   a1, b1, t0; one past the window marks nothing it shows */
	SyntaxMd md = in->md;
	int drawn = 1, on = in->on;
	size_t a0 = (size_t)-1, a1 = a0, b1 = a0, t0 = a0;
	size_t from = in->from, to = in->to, xf = in->xf, xt = in->xt;
	unsigned char area = in->area, cl = in->cl;
	/* 'hlsearch' (win_line()'s search_attr, under the Visual area and
	   :s's c-flag match but over the yank flash, an extmark: measured):
	   the keys' matches [ms, mz) from col 0 on, an empty one over the
	   character at ms; CurSearch for one that holds w's cursor (keys_hl's 2) */
	int flash = in->flash, mh;
	size_t mk = 0, ms = 0, mz = 0;
	/* off counts the cells conceal freed on row orow, which a Tab gives
	   back (fix_for_boguscols()) */
	const Conceal *cs = in->cs;
	size_t nc = in->nc, ci = 0, off = 0;
	/* the extra cursors in MCursor (CurSearch), over every other face
	   (priority 4097) */
	const size_t *mv = in->mv;
	size_t mn = in->nmc;
	/* win_line()'s did_wcol: on a concealed cursor line the cursor goes
	   to the first cell at or past its column vcur (w_virtcol: a Tab's
	   last cell in Normal mode) */
	int wcol = in->cur && nc;
	size_t vcur = 0, v0, v1;
	if (wcol) vcur = win_vcols(w, l, w->col, &v0, &v1) ? v1 : v0;
	int orow = r;
	int nu = in->nu;
	for (int k = 0; cl && k < line_rows(w, l) && r + k < w->h; k++)
		for (int c = k || cover < nw ? nw : cover; c < w->w; c++) {
			Cell *z = wcell(g, w, r + k, c);
			if (z) z->bg = cl;
		}
	Lbr lb = { 0, 1, 0 };
	lit_init(&it, w->buf, l);
	if (!syn && !w->lbr) i = v = lit_plain(&it, skip);
	while ((k = lit_next(&it, &s))) {
		int hd, cw = lbr_cellw(w, &lb, &it, s, k, v, &hd);
		if (faced && (f0 == (size_t)-1 || i + k > f0 + sizeof fc)) {
			size_t z = in->le - 1;
			f0 = i;
			size_t fz = ls + f0 + sizeof fc < z ? ls + f0 + sizeof fc : z;
			if (w->buf->faces) w->buf->faces(w->buf, ls + f0, fz, fc);
			else syntax_faces(syn, ls + f0, fz, fc);
			if (w->buf->bgs) w->buf->bgs(w->buf, ls + f0, fz, bc);
		}
		if (i == md.mark) a0 = v;
		if (i >= md.mark && a1 == (size_t)-1 && *s != ' ' && *s != '\t') a1 = v;
		if (i == md.item) b1 = v;
		if (i == md.task_col) t0 = v;
		if (drawn != 1) break;
		/* a double-width character: after the '>' of a wrapping row's
		   last cell (core_cellw's 3) and breakindent's hd blanks, the two
		   cells of the character; a blank 'linebreak' widened, then blanks */
		int gt = *s >= 0x80 && cw - hd == 3, lead = gt + hd, wide = *s >= 0x80 && cw - lead == 2,
		    cn = *s != '\t' && *s >= 0x20 && *s < 0x7f ? 1 : cw - lead;
		mh = match_at(in, i, &mk, &ms, &mz);
		int im = mh && i >= ms;
		unsigned char sb = im ? mh == 2 ? FACE_CUR_SEARCH : FACE_SEARCH : faced && bc[i - f0] ? bc[i - f0] : cl;
		while (ci < nc && i >= cs[ci].z) ci++;
		const Conceal *cc = ci < nc && i >= cs[ci].a ? &cs[ci] : NULL;
		int u = -1;
		for (int j = 0; j < nu; j++)
			if (in->us[j].a <= ls + i && ls + i < in->us[j].z && (u < 0 || in->us[j].a > in->us[u].a)) u = j;
		unsigned char ul = u < 0 ? 0 : in->us[u].f;
		for (int j = 0; j < cw; j++, v++) {
			if (v < skip) continue;
			size_t d = v - skip;
			int row = w->wrap ? r + (int)(d / (size_t)tw) : r;
			if (row != orow) orow = row, off = 0;
			if (!w->wrap && d - off >= (size_t)tw) { drawn = 2; break; }
			if (row >= w->h) { drawn = 0; break; }
			int c = nw + (int)(w->wrap ? d % (size_t)tw : d) - (int)off;
			/* a Tab's last cell after the cells it gives back below */
			if (wcol && v >= vcur) wcol = 0, w->frame->s.wcol = c + (*s == '\t' ? (int)off : 0);
			unsigned char face = faced ? fc[i - f0] : 0;
			/* a double-width character whose second cell starts the area
			   is in it (win_line()) */
			unsigned char vis = (v >= from || (wide && v + 1 == from)) && v < to && (v < xf || v > xt) && !(flash && im) ? area : 0;
			if (mn && mc_on(mv, mn, ls + i)) vis = FACE_CUR_SEARCH;
			/* the span's character in its first byte's first cell.  The
			   Org syntax conceals no double-width character (measured:
			   test_core_conceal.py), so Neovim's fillers around a
			   concealed one are not copied */
			if (cc) {
				/* no underline: the cell takes Conceal (measured: a
				   diagnostic over an extmark's conceal leaves its cchar's
				   attribute as it is) */
				if (i == cc->a && !j && *cc->s) {
					/* under "<<<" the marker stays (measured) */
					if (row != r || c >= cover) put_cell(g, w, row, c, (const unsigned char *)cc->s, strlen(cc->s), 0, 1, face, vis ? vis : sb, 0);
				} else {
					/* a hidden cell reaches the column after it
					   (skip_cells): a Tab or a wrapped row's start
					   under the cursor puts it here */
					if (wcol && v + 1 >= vcur) wcol = 0, w->frame->s.wrow = row, w->frame->s.wcol = c;
					off++;
				}
				continue;
			}
			for (; *s == '\t' && off; off--) put_cell(g, w, row, c++, s, k, 0, cw, face, vis ? vis : sb, ul);
			if (row == r && c < cover) {
				/* "<<<" over a double-width character's first cell leaves a
				   blank in its second (measured) */
				if (wide && j == lead && c + 1 == cover) put_cell(g, w, row, c + 1, (const unsigned char *)" ", 1, 0, 1, face, vis ? vis : sb, ul);
				continue;
			}
			/* win_line(): '>' where a double-width character does not fit
			   (the line's end without wrap), '<' where the view starts in
			   its second half (MB_FILLER_CHAR), both in NonText (HLF_AT,
			   which the core draws dim, as '~') */
			/* '>' is NonText alone, off CursorLine; '<' on it (multi_attr;
			   measured) */
			if (j < gt || (wide && j == 0 && !w->wrap && d - off == (size_t)tw - 1))
				wputs(g, w, row, c, ">", FACE_NON_TEXT);   /* not in the area (measured) */
			else if (j < lead) {}   /* breakindent */
			else if (wide && j - lead == 1 && v == skip) {
				/* in the area if its character is (measured) */
				wputs(g, w, row, c, "<", FACE_NON_TEXT);
				Cell *z = wcell(g, w, row, c);
				if (z) z->bg = from < v && vis ? vis : sb;
			} else put_cell(g, w, row, c, s, k, j - lead, cn, face, vis ? vis : sb, ul);
		}
		i += k;
	}
	if (w->buf->bgs && drawn == 1 && in->le > ls) {
		w->buf->bgs(w->buf, in->le - 1, in->le, bc);
		if (*bc) bar(g, w, l, r, skip, cover, v, *bc);
	}
	/* and past the line's end (Insert mode's A): after its last cell */
	if (nc && in->cur && i == w->col && v >= skip) {
		size_t d = v - skip;
		int row = w->wrap ? r + (int)(d / (size_t)tw) : r;
		w->frame->s.wcol = nw + (int)(w->wrap ? d % (size_t)tw : d) - (row == orow ? (int)off : 0);
	}
	/* win_line(): "Invert at least one char" where the area starts at the
	   line's end (a blank cell; in block mode only on the lines of its two
	   ends), or the last cell when the end is past the window's edge.  A
	   line that ends before the view starts has its end at the view's
	   start, where an area that starts earlier starts too. */
	size_t vs = v > skip ? v : skip;
	if (area == FACE_VISUAL && drawn == 1 && (v > skip ? from == v : from <= skip) && vs < to && (vs < xf || vs > xt)
	    && in->eol) {
		Cell *z = eol_cell(g, w, r, vs - skip, tw, nw);
		if (z) z->bg = FACE_VISUAL;
	}
	/* a match that takes the line break: the cell after the last
	   character */
	mh = match_at(in, i, &mk, &ms, &mz);
	/* (one that takes the line break at the view's start when the line
	   ends before it, as the Visual area; an empty one with wrap only
	   where the end is in view, without wrap where 'leftcol' does not
	   pass the line's length in bytes, also when its end, in columns, is
	   before the view (a wide character) or in it (a Tab): measured) */
	if (mh && ms <= i && drawn == 1 && (mz > ms || (w->wrap ? v >= skip : w->left <= i))) {
		Cell *z = eol_cell(g, w, r, vs - skip, tw, nw);
		/* CurSearch only for a match with a character on this line, so
		   never on an empty one (get_search_match_hl(): measured) */
		if (z && z->bg != FACE_VISUAL) z->bg = mh == 2 && ms < i ? FACE_CUR_SEARCH : FACE_SEARCH;
	}
	if (mn && drawn == 1 && mc_on(mv, mn, ls + i)) {
		Cell *z = eol_cell(g, w, r, vs - skip, tw, nw);
		if (z) z->bg = FACE_CUR_SEARCH;
	}
	/* a code block's empty or short row: its background from the block's
	   column (padding() pads it) */
	if (a0 == (size_t)-1) a0 = v + md.mark - i;
	if (in->rm == 1) md.head = md.list = md.task = 0, md.code = md.code == 2 ? 2 : 0;
	if (on) draw_md(g, w, l, r, skip, cover, &md, a0, a1, b1, t0);
	/* the texts after its end; the diagnostics' on the cursor line
	   (CursorMoved renders it there; in another buffer's window, its
	   cursor line) */
	int lo, hi;
	const LspDiag *dv = diags_on(w, l, &lo, &hi);
	if (!in->vt) hi = lo;
	if (drawn == 1 && (in->ne || hi > lo)) {
		size_t d = vs - skip;
		int row = w->wrap ? r + (int)(d / (size_t)tw) : r;
		if (row < r + line_rows(w, l) && row < w->h) draw_vt(g, w, row, nw, (int)(w->wrap ? d % (size_t)tw : d) + 1, in->ev, in->ne, dv, lo, hi, cl);
	}
	return drawn != 0;
}

/* a blank line (linewhite()) */
static int white(const Text *t, size_t l)
{
	char c;
	for (size_t p = text_line_start(t, l), z = text_line_start(t, l + 1) - 1; p < z; p++)
		if (text_read(t, p, &c, 1) && c != ' ' && c != '\t') return 0;
	return 1;
}

/* the text of line l from its first non-blank, at most what a window row
   can show, in a buffer that only grows (no allocation once it fits) */
static size_t fold_src(const Text *t, size_t l, int width, char **s)
{
	static char *b;
	static size_t cap;
	size_t want = 4 * (size_t)width + 64, a = text_line_start(t, l), z = text_line_start(t, l + 1) - 1;
	if (want > cap) {
		char *nb = realloc(b, want);
		if (!nb) return 0;
		b = nb, cap = want;
	}
	size_t n = text_read(t, a, b, z - a < cap ? z - a : cap), i = 0;
	while (i < n && (b[i] == ' ' || b[i] == '\t')) i++;
	*s = b + i;
	return n - i;
}

/* A closed fold [a, z] at level lv in row r: fold_line() with Neovim's
   'foldtext' foldtext(): "+-", a dash per level, the line count, then the
   first line that is not blank (linewhite(); the last one if all are) from
   its first non-blank, past a C comment's start "/x" or "//" (on a line of
   nothing else, the next line's text past a '*'), with 'foldmarker's
   "{{{" and "}}}" (and a level digit, and the blanks after) taken out
   (foldtext_cleanup()); then get_foldtext(): a Tab is a space and what
   cannot be printed shows as transstr() does; the row's text area in
   Folded, filled with 'fillchars' fold '·' (Neovim 0.12's default).  No
   file type here has a 'commentstring' to take out (a known difference). */
static void draw_fold(Grid *g, Win *w, size_t a, size_t z, int lv, int r)
{
	put_number(g, w, r, a, 0);
	const Text *t = w->buf->text;
	int c = win_numw(w);
	char head[64], *s;
	size_t k = z - a + 1, n, l = a;
	snprintf(head, sizeof head, "+-%.*s%3zu %s: ", lv < 20 ? lv : 20, "--------------------", k, k == 1 ? "line" : "lines");
	for (; l < z && white(t, l); l++) {}
	n = fold_src(t, l, w->w, &s);
	if (n >= 2 && s[0] == '/' && (s[1] == '*' || s[1] == '/')) {
		s += 2, n -= 2;
		while (n && (*s == ' ' || *s == '\t')) s++, n--;
		if (!n && l + 1 < z) {
			n = fold_src(t, l + 1, w->w, &s);
			if (n && *s == '*') {
				s++, n--;
				while (n && (*s == ' ' || *s == '\t')) s++, n--;
			}
		}
	}
	for (const char *h = head; *h; h++, c++) wput(g, w, r, c, (const unsigned char *)h, 1, 1);
	/* get_foldtext(): a Tab is a space up to the first one-byte character
	   that takes more than one cell; transstr() shows the later ones ^I */
	int gt = 0;
	for (size_t i = 0, raw = 0, b; i < n && c < w->w; ) {
		/* foldtext_cleanup(): a fold marker, a digit after it and the blanks
		   on both sides go (measured: "x {{{ y" gives "xy") */
		for (b = i; b < n && (s[b] == ' ' || s[b] == '\t'); b++) {}
		if (n - b >= 3 && (!memcmp(s + b, "{{{", 3) || !memcmp(s + b, "}}}", 3))) {
			i = b + 3 + (b + 3 < n && s[b + 3] >= '0' && s[b + 3] <= '9');
			while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
			continue;
		}
		const unsigned char *u = (const unsigned char *)s + i;
		size_t len = *u == '\t' ? 1 : uni_glen(u, n - i, 0);
		int width = *u == '\t' ? 1 + (int)raw : *u < 0x20 || *u == 0x7f ? 2 : uni_width(u, len, 0);
		/* win_line(): '>' (NonText) where a double-width character does not
		   fit; what else does not fit is cut (measured: "^?" gives "^") */
		if (c + width > w->w && *u >= 0x80 && width == 2) {
			wput(g, w, r, gt = c, (const unsigned char *)">", 1, 1);
			c = w->w;
			break;
		}
		for (int j = 0; j < width && c + j < w->w; j++)
			if (*u == '\t') wput(g, w, r, c + j, (const unsigned char *)(raw ? &"^I"[j] : " "), 1, 1);
			else put_cell(g, w, r, c + j, u, len, j, width, FACE_FOLDED, 0, 0);
		raw |= len == 1 && width > 1 && *u != '\t';
		c += width, i += len;
	}
	for (; c < w->w; c++) wput(g, w, r, c, (const unsigned char *)"\xc2\xb7", 2, 1);
	for (int x = win_numw(w); x < w->w; x++) {
		Cell *y = wcell(g, w, r, x);
		if (y) y->face = x == gt ? FACE_NON_TEXT : FACE_FOLDED;
	}
}

/* The line memo (win_update()'s line validity, told by content rather
   than by Neovim's redraw_later() calls): a line drawn in a window last
   frame is copied, not drawn again, when everything it is drawn from is
   byte for byte as it was then (line_key(): its text and colours, what
   line_in() works out from the editor, and the window's width, number
   column and options: draw_line() takes no Editor, so it reads nothing
   else).  Keys are compared whole, never hashed, so no
   collision can show a stale line, and no other module has to say what
   it changed.  The number column is drawn afresh (relative numbers,
   signs).  Always drawn: the line that shows the diagnostics' virtual
   text (in the current window its cursor line), a top line cut by
   skipcol, a line cut at the window's bottom, one with colours longer
   than 256 bytes, and one holding a cluster the grid keeps by number
   (grid_frame() may empty that store).  Buffers grow to the largest
   window, then stay for the editor's life. */
enum { MEMO_WINS = 16 };
typedef struct { size_t at, n; int r, rows; } MemoLine;
static struct Memo {
	const Win *w;
	unsigned long used;           /* the frame it was last drawn in */
	Cell *c;                      /* last frame's text area: h rows of ww cells */
	size_t cc;
	int h, ww;
	unsigned char *k[2];          /* the lines' keys: last frame's [0], this one's [1] */
	size_t kc[2], kn[2];
	MemoLine *l[2];
	int lc[2], ln[2];
} memo[MEMO_WINS];
static unsigned long memo_frame;
static int nomemo;                    /* the full draw the check compares with */

/* w's memo: its own, else the one drawn longest ago, emptied */
static struct Memo *memo_of(const Win *w)
{
	struct Memo *m = memo;
	for (int i = 0; i < MEMO_WINS; i++) {
		if (memo[i].w == w) { m = &memo[i]; break; }
		if (memo[i].used < m->used) m = &memo[i];
	}
	if (m->w != w) m->w = w, m->ln[0] = m->ln[1] = 0, m->kn[0] = m->kn[1] = 0;
	m->used = memo_frame;
	return m;
}

/* n bytes onto this frame's keys; -1 out of memory */
static int memo_put(struct Memo *m, const void *p, size_t n)
{
	if (m->kn[1] + n > m->kc[1]) {
		size_t c = (m->kn[1] + n) * 2;
		unsigned char *k = realloc(m->k[1], c);
		if (!k) return -1;
		m->k[1] = k, m->kc[1] = c;
	}
	if (p) memcpy(m->k[1] + m->kn[1], p, n);
	m->kn[1] += n;
	return 0;
}

static int memo_putz(struct Memo *m, size_t v) { return memo_put(m, &v, sizeof v); }

/* a line's key, appended to this frame's keys: 0, or -1 out of memory.
   It holds what draw_line() reads: w's fields, in, the text, its
   backgrounds and its colours */
static int line_key(struct Memo *m, const Win *w, int rows, const LineIn *in)
{
	struct { size_t left; int ww, nw, wrap, lbr, rows; } h;
	memset(&h, 0, sizeof h);   /* padding too: the keys are compared as bytes */
	h.left = w->left;
	h.ww = w->w, h.nw = win_numw(w), h.wrap = w->wrap, h.lbr = w->lbr, h.rows = rows;
	size_t ls = in->ls, n = in->le - ls;
	if (memo_put(m, &h, sizeof h) || memo_put(m, &in->md, (size_t)((const char *)in->cs - (const char *)&in->md))
	    || memo_put(m, hlm, in->nm * sizeof *hlm)) return -1;
	for (size_t i = 0; i < in->nc; i++) {
		size_t k = strlen(in->cs[i].s);
		if (memo_putz(m, in->cs[i].a) || memo_putz(m, in->cs[i].z) || memo_putz(m, k) || memo_put(m, in->cs[i].s, k)) return -1;
	}
	if (memo_putz(m, in->nmc)) return -1;
	for (size_t i = 0; i < in->nmc; i++)
		if (memo_putz(m, in->mv[i] - ls)) return -1;
	if (memo_putz(m, (size_t)in->ne)) return -1;
	for (int i = 0; i < in->ne; i++)
		if (memo_putz(m, (size_t)in->ev[i].face) || memo_put(m, in->ev[i].s, strlen(in->ev[i].s) + 1)) return -1;
	for (int i = 0; i < in->nu; i++)
		if (memo_putz(m, in->us[i].a - ls) || memo_putz(m, in->us[i].z - ls) || memo_putz(m, in->us[i].f)) return -1;
	if (memo_put(m, NULL, n)) return -1;
	text_read(w->buf->text, ls, (char *)m->k[1] + m->kn[1] - n, n);
	if (w->buf->bgs) {
		if (memo_put(m, NULL, n)) return -1;
		w->buf->bgs(w->buf, ls, in->le, m->k[1] + m->kn[1] - n);
	}
	/* and its colours, asked as draw_line asks for them (a line of up to
	   its 256 bytes at once, the same call): a reparse, an injection
	   found or a server's tokens change them without a key.  A longer
	   line with colours is always drawn: draw_line asks for them in
	   pieces that start where its characters do, and only up to the
	   window's edge */
	if ((!w->buf->syn && !w->buf->faces) || n == 1) return 0;
	if (n - 1 > 256 || memo_put(m, NULL, n - 1)) return -1;
	unsigned char *fc = m->k[1] + m->kn[1] - (n - 1);
	if (w->buf->faces) w->buf->faces(w->buf, ls, ls + n - 1, fc);
	else syntax_faces(w->buf->syn, ls, ls + n - 1, fc);
	return 0;
}

/* rows [r, r + n) of w's text area in g hold a cluster kept by number */
static int memo_numbered(const Grid *g, const Win *w, int r, int n)
{
	for (int y = w->y + r; y < w->y + r + n; y++)
		for (int x = w->x; x < w->x + w->w; x++)
			if (g->c[y * g->cols + x].len > 4) return 1;
	return 0;
}

/* room for one more of this frame's lines: 0, or -1 out of memory */
static int memo_grow(struct Memo *m)
{
	int c = m->lc[1] ? 2 * m->lc[1] : 64;
	MemoLine *l = realloc(m->l[1], (size_t)c * sizeof *l);
	if (!l) return -1;
	m->l[1] = l, m->lc[1] = c;
	return 0;
}

/* this frame's text area and lines become the ones the next frame looks at */
static void memo_keep(struct Memo *m, const Grid *g, const Win *w)
{
	size_t n = (size_t)w->h * (size_t)w->w;
	if (n > m->cc) {
		Cell *c = realloc(m->c, n * sizeof *c);
		if (c) m->c = c, m->cc = n;
		else m->ln[1] = 0;
	}
	if (n && n <= m->cc)
		for (int y = 0; y < w->h; y++)
			memcpy(&m->c[(size_t)y * (size_t)w->w], &g->c[(w->y + y) * g->cols + w->x], (size_t)w->w * sizeof *m->c);
	m->ww = w->w, m->h = w->h;
	unsigned char *k = m->k[0]; m->k[0] = m->k[1], m->k[1] = k;
	size_t z = m->kc[0]; m->kc[0] = m->kc[1], m->kc[1] = z;
	z = m->kn[0]; m->kn[0] = m->kn[1], m->kn[1] = z;
	MemoLine *l = m->l[0]; m->l[0] = m->l[1], m->l[1] = l;
	int i = m->lc[0]; m->lc[0] = m->lc[1], m->lc[1] = i;
	i = m->ln[0]; m->ln[0] = m->ln[1], m->ln[1] = i;
}

/* win_update(): the lines from the top, "@@@" where the last one does not
   fit (display=lastline), blanks below the end of the buffer
   as grid_clear left them (fillchars eob:' ', F1.16) */
static void draw_win(Editor *e, Grid *g, Win *w)
{
	size_t n = buf_lines(w->buf), l = w->top;
	int r = 0, nw = win_numw(w);
	/* render-markdown 8.14 draws a buffer in normal and command-line mode
	   (render_modes; visual mode is normal mode with a selection here) while
	   the current window is not scrolled sideways (Updater:run), and leaves
	   the current window's cursor line as typed in every window on its
	   buffer (anti_conceal).  Another buffer keeps what it drew while it was
	   current: rendered unless its window is scrolled sideways. */
	int cur = w->buf == typing->buf, rm = cur ? e->mode != MODE_INSERT && !e->ks.visual && !typing->left : !w->left;
	size_t raw = cur ? typing->line : (size_t)-1;
	/* a window past a terminal that shrank is drawn clipped, without the memo */
	struct Memo *m = nomemo || w->y + w->h > g->rows || w->x + w->w > g->cols ? NULL : memo_of(w);
	int j = 0;   /* the next of last frame's lines to look at */
	if (m) m->kn[1] = 0, m->ln[1] = 0;
	for (; r < w->h && l < n; l++) {
		size_t fa, fz;
		int lv = w->fold ? fold_closed(w->fold, l, &fa, &fz) : 0;
		if (lv) {
			draw_fold(g, w, fa, fz, lv, r++);
			l = fz;
			continue;
		}
		int rows = line_rows(w, l), lrm = rm ? 1 + (l != raw) : 0;
		LineIn in;
		int got = !line_in(e, w, l, lrm, &in);
		size_t at = m ? m->kn[1] : 0;
		/* never the line of the diagnostics' virtual text, which the key
		   leaves out; in the current window it is the cursor line, whose
		   cursor cell on a concealed line comes from w->col, left out too */
		int keep = m && got && !in.vt && !(w->wrap && l == w->top && w->skipcol) && r + rows <= w->h
		           && (m->ln[1] < m->lc[1] || !memo_grow(m)) && !line_key(m, w, rows, &in);
		if (keep) {
			size_t kn = m->kn[1] - at;
			int k = j;
			for (; k < m->ln[0]; k++) {
				const MemoLine *o = &m->l[0][k];
				if (o->n == kn && o->rows == rows && !memcmp(m->k[0] + o->at, m->k[1] + at, kn)) break;
			}
			if (k < m->ln[0]) {
				const MemoLine *o = &m->l[0][k];
				for (int y = 0; y < rows; y++)
					memcpy(&g->c[(w->y + r + y) * g->cols + w->x], &m->c[(size_t)(o->r + y) * (size_t)m->ww], (size_t)w->w * sizeof *g->c);
				for (int c = 0; c < nw && c < w->w; c++) *wcell(g, w, r, c) = (Cell){ " ", 1, ATTR_NONE, FACE_NONE, 0, 0 };
				put_number(g, w, r, l, 0);
				m->l[1][m->ln[1]++] = (MemoLine){ at, kn, r, rows };
				j = k + 1;
				r += rows;
				continue;
			}
		} else if (m) m->kn[1] = at;
		if (!draw_line(g, w, l, r, &in)) {
			/* a double-width character the "@@@" starts in becomes '@' too
			   (measured: four '@' after one) */
			int c0 = w->w - 3 < 0 ? 0 : w->w - 3, y = w->y + w->h - 1, x = w->x + c0;
			if (c0 > 0 && y < g->rows && x < g->cols && !g->c[y * g->cols + x].len) c0--;
			if (l != w->top)
				for (int c = c0; c < w->w; c++) wputs(g, w, w->h - 1, c, "@", FACE_NON_TEXT);
			if (m) m->kn[1] = at;
			r = w->h;
			break;
		}
		if (keep && !memo_numbered(g, w, r, rows)) m->l[1][m->ln[1]++] = (MemoLine){ at, m->kn[1] - at, r, rows };
		else if (m) m->kn[1] = at;
		r += rows;
	}
	if (m) memo_keep(m, g, w);
}

/* stl_connected(): the status line runs on into the one to its right */
static int stl_connected(const Win *w)
{
	for (const struct Frame *f = w->frame; f->parent; f = f->parent) {
		if (f->parent->layout == FR_COL) { if (f->next) break; }
		else if (f->next) return 1;
	}
	return 0;
}

/* the status line's text, each byte with its face and the face its
   background comes from (Cell.bg) */
typedef struct { char o[4400]; unsigned char f[4400], l[4400]; size_t n; } Stl;

/* expand('%:t') */
static const char *name_of(const Buf *b)
{
	const char *name = b->status ? b->status : "[No Name]";
	if (b->path)
		for (const char *p = name = b->path; *p; p++)
#ifdef _WIN32
			if (*p == '/' || *p == '\\') name = p + 1;
#else
			if (*p == '/') name = p + 1;
#endif
	return name;
}

/* home_replace(): the bytes of $HOME that p starts with, 0 when p is not in it */
static size_t home_len(const char *p)
{
	const char *home = getenv("HOME");
	size_t n = home ? strlen(home) : 0;
	return n && !strncmp(p, home, n) && (p[n] == '/' || !p[n]) ? n : 0;
}

/* s[0, k) after b[0, n) while there is room: a control character, which
   would end a terminal's sequence, and what UTF-8 has no form for as ?; a
   byte that is no UTF-8 as uni_cp() reads it */
static size_t title_add(char *b, size_t n, size_t max, const char *s, size_t k)
{
	const unsigned char *u = (const unsigned char *)s;
	for (size_t i = 0; i < k && n + 4 < max; i += uni_len(u, k, i)) {
		unsigned c = uni_cp(u, k, i);
		int bad = c < ' ' || (c >= 127 && c < 160) || (c >= 0xD800 && c < 0xE000) || c > 0x10FFFF;
		n += (size_t)uni_put((unsigned char *)b + n, bad ? '?' : c);
	}
	return n;
}

void core_title(const Editor *e, const Tab *t, char *b, size_t max)
{
	const Buf *f = (t == e->tab ? e->win : t->win)->buf;
	const char *name = name_of(f), *p = f->full;
	size_t room = max - 24, k = strlen(name), n = title_add(b, 0, room, name, k);
	if (core_modified(f)) n = title_add(b, n, room, " +", 2);
	if (f->path && p && strlen(p) > k) {   /* expand('%:~:h'); a file in / keeps it */
		size_t d = strlen(p) - k - 1, h = home_len(p);
		if (h > d) h = 0;   /* $HOME itself is a file */
		n = title_add(b, n, room, " (~", h ? 3 : 2);
		n = title_add(b, n, room, p + h, d ? d - h : 1);
		n = title_add(b, n, room + 4, ")", 1);
	}
	n += (size_t)snprintf(b + n, max - n, " - homeros");
	if (t->key) snprintf(b + n, max - n, " [%c]", t->key);
}

static void stl_add(Stl *t, const char *s, unsigned char face, unsigned char layer)
{
	size_t k = strlen(s);
	if (k > sizeof t->o - t->n) k = sizeof t->o - t->n;
	memcpy(t->o + t->n, s, k);
	memset(t->f + t->n, face, k);
	memset(t->l + t->n, layer, k);
	t->n += k;
}

/* lualine with catppuccin's lualine theme, set up as UI proposal 5's
   mockup (tests/test_core_status.lua), laid out by build_stl_str_hl() in
   the window's width.  The current window:
   (mode)%<( ⎇ branch )( name ●)%=( type )·( utf-8 )(location)( progress)
   with the mode and the progress as pills between rounded ends (U+E0B6,
   U+E0B4, transitional groups: the end's fg is the section's bg) and the
   location on surface0; the others lualine's inactive sections,
   "%< name ●%=location".  Each component is padded with a space either
   side.  The current window's also shows the branch before the name and
   the file type before the encoding.  Diagnostics and the LSP status are
   not drawn yet. */
static void draw_status(Editor *e, Grid *g, Win *w)
{
	static const char *const mode[] = { " NORMAL ", " VISUAL ", " V-LINE ", " V-BLOCK ", " INSERT ", " REPLACE ", " COMMAND " };
	static const unsigned char ma[] = { FACE_MODE_NORMAL, FACE_MODE_VISUAL, FACE_MODE_VISUAL, FACE_MODE_VISUAL,
	                                    FACE_MODE_INSERT, FACE_MODE_REPLACE, FACE_MODE_COMMAND },
	                           mb[] = { FACE_MODE_NORMAL_FG, FACE_MODE_VISUAL_FG, FACE_MODE_VISUAL_FG, FACE_MODE_VISUAL_FG,
	                                    FACE_MODE_INSERT_FG, FACE_MODE_REPLACE_FG, FACE_MODE_COMMAND_FG };
	static const char L[] = "\xee\x82\xb6", R[] = "\xee\x82\xb4";
	static Stl t;
	char s[64];
	int r = w->y + w->h, maxw = w->w, cur = w == typing;
	Buf *b = w->buf;
	size_t ls = text_line_start(b->text, w->line), len = text_line_start(b->text, w->line + 1) - ls - 1, cut = 0, sep;
	/* another window's cursor may be past a line that changed: it is
	   moved to the line's end, as build_stl_str_hl() does */
	if (w->col > len) w->col = len;
	int m = !cur ? 0 : e->mode == MODE_CMDLINE ? 6 : e->mode == MODE_INSERT ? 4 + !!e->ks.replace
	      : e->ks.visual == 'v' ? 1 : e->ks.visual == 'V' ? 2 : e->ks.visual ? 3 : 0;
	const struct Frame *line = line_frame(e, w, 0);
	int held = (line && line == e->drag) || w == e->carry;
	unsigned char c = held ? FACE_STATUS_LINE_HELD : cur ? FACE_STATUS_LINE : FACE_STATUS_LINE_NC;
	unsigned char u0 = held ? c : 0;   /* under the pills' round ends */
	t.n = 0;
	if (cur) {
		stl_add(&t, L, mb[m], u0);
		stl_add(&t, mode[m], ma[m], 0);
		stl_add(&t, R, mb[m], u0);
		cut = t.n;
	}
	/* branch: git's, with the mockup's icon (U+2387) */
	const char *br = cur ? git_branch(b) : NULL;
	if (br) {
		stl_add(&t, " \xe2\x8e\x87 ", c, 0);
		stl_add(&t, br, c, 0);
		stl_add(&t, " ", c, 0);
	}
	size_t n0 = t.n, n1;
	stl_add(&t, " ", c, 0);
	stl_add(&t, name_of(b), c, 0);
	stl_add(&t, core_modified(b) ? " \xe2\x97\x8f " : " ", c, 0);
	n1 = t.n;
	if (e->layout->zoom) stl_add(&t, "(zoomed) ", c, 0);
	/* a SQL buffer's connection, marked while logged in (package 22's,
	   agreed by thread 0): SSMS's status bar names it */
	const char *conn = sql_status(e, b);
	int dot, pill = conn ? sql_face(e, b, &dot) : FACE_NONE;   /* on its color='s pill */
	if (conn) {
		stl_add(&t, " ", c, 0);
		if (pill) stl_add(&t, L, (unsigned char)dot, u0);
		stl_add(&t, conn, pill ? (unsigned char)pill : c, 0);
		stl_add(&t, pill ? R : " ", pill ? (unsigned char)dot : c, u0);
	}
	sep = t.n;
	/* 'fileencoding' is set by reading a file that exists, empty or not
	   (measured); encoding hides an empty one */
	/* without the text: a .v's content rule reads up to 500 lines, too
	   slow for every frame (2 ms measured), so a .v shows none */
	const char *ft = cur ? syntax_filetype(b->path, NULL) : NULL;
	if (ft) {
		stl_add(&t, " ", c, 0);
		stl_add(&t, ft, c, 0);
		stl_add(&t, " ", c, 0);
	}
	/* the component separator goes between two that are drawn */
	if (cur && b->id.exists) stl_add(&t, ft ? "\xc2\xb7 utf-8 " : " utf-8 ", c, 0);
	if (cur) stl_add(&t, L, FACE_STATUS_INFO, c);
	/* location: line('.') and charcol('.'), '%3d:%-2d' */
	size_t l = w->line + 1, lines = buf_lines(b);
	LineIt it;
	const unsigned char *u;
	lit_init(&it, b, w->line);
	size_t at = lit_plain(&it, w->col), ch = at + 1;
	for (size_t k; at < w->col && (k = lit_next(&it, &u)); at += k) ch++;
	snprintf(s, sizeof s, " %3zu:%-2zu ", l, ch);
	stl_add(&t, s, cur ? mb[m] : c, cur ? FACE_STATUS_INFO : 0);
	if (cur) {
		stl_add(&t, L, mb[m], FACE_STATUS_INFO);
		/* progress: math.floor(cur / total * 100), in doubles as Lua's
		   (58 of 200 lines is 28%) */
		if (l == 1) stl_add(&t, " Top ", ma[m], 0);
		else if (l == lines) stl_add(&t, " Bot ", ma[m], 0);
		else {
			snprintf(s, sizeof s, " %2d%% ", (int)((double)l / (double)lines * 100));
			stl_add(&t, s, ma[m], 0);
		}
		stl_add(&t, R, mb[m], u0);
	}
	size_t n = t.n;
	char *out = t.o;
	unsigned char *f = t.f, *bl = t.l;
	u = (const unsigned char *)out;
	int width = grid_width(out, n), fill = 0;
	if (width > maxw) {
		if (width - grid_width(out + cut, n - cut) >= maxw) {
			/* what comes before %< does not fit: cut the end, '>' on the
			   character that reaches the width */
			size_t p = 0;
			for (int x = uni_width(u, n, p); x < maxw; x += uni_width(u, n, p)) p += uni_glen(u, n, p);
			out[p] = '>';
			n = p + 1;
		} else {
			/* drop characters from %< on and put '<' there, in the face of
			   the last one dropped */
			size_t k = 0;
			while (width >= maxw) {
				width -= uni_width(u, n, cut + k);
				k += uni_glen(u, n, cut + k);
			}
			unsigned char fc = f[cut + k - 1], lc = bl[cut + k - 1];
			memmove(out + cut + 1, out + cut + k, n - cut - k);
			memmove(f + cut + 1, f + cut + k, n - cut - k);
			memmove(bl + cut + 1, bl + cut + k, n - cut - k);
			out[cut] = '<';
			f[cut] = fc;
			bl[cut] = lc;
			n -= k - 1;
			n0 = n0 - cut < k ? cut : n0 - k + 1;
			n1 = n1 - cut < k ? cut : n1 - k + 1;
		}
	} else fill = maxw - width;
	/* the rest (half a double-width character) in the last face */
	for (int x = 0; x < maxw; x++) grid_put(g, r, w->x + x, (const unsigned char *)" ", 1, 1, ATTR_NONE);
	paint(g, r, w->x, maxw, f[n - 1]);
	/* the cell under a separator: the status line's fill when the status
	   line runs on to the right, else the separator (win_redr_status()) */
	if (w->frame->vsep) {
		int on = stl_connected(w);
		grid_put(g, r, w->x + w->w, (const unsigned char *)(on ? " " : "│"), on ? 1 : 3, 1, ATTR_NONE);
		paint(g, r, w->x + w->w, 1, !on ? FACE_WIN_SEPARATOR : c);
	}
	int x = 0;
	w->namew = 0;
	for (size_t i = 0; i < n && x < maxw; i += uni_glen(u, n, i)) {
		/* %=: the fill, in the face before it */
		if (i == sep && fill) {
			paint(g, r, w->x + x, fill, f[i - 1]);
			x += fill;
		}
		int cw = uni_width(u, n, i);
		if (x + cw <= maxw) {
			put(g, r, w->x + x, u + i, uni_glen(u, n, i), cw);
			paint(g, r, w->x + x, cw, f[i]);
			for (int k = 0; k < cw; k++) {
				Cell *z = wcell(g, w, w->h, x + k);
				if (z) z->bg = bl[i];
			}
			if (i >= n0 && i < n1 && w->frame->parent && !e->layout->zoom) {
				if (!w->namew) w->name = x;
				w->namew += cw;
			}
		}
		x += cw;
	}
	/* the row, with the cell under the separator when it runs on */
	if (line && r < g->rows)
		for (int i = w->x; i < w->x + maxw + stl_connected(w) && i < g->cols; i++) g->c[r * g->cols + i].attr = ATTR_ROW_LINE;
	for (int k = 0; k < w->namew; k++) {
		Cell *z = wcell(g, w, w->h, w->name + k);
		if (z) z->attr = ATTR_NAME;
	}
}

/* core_float's window while the cursor is where it was when it opened,
   in the same buffer (close_preview_autocmd()'s events, BufLeave among
   them), over the others: NormalFloat where nothing gives a background
   ('winhighlight', style minimal) */
static void draw_pop(Editor *e, Grid *g)
{
	Win *p = e->pop;
	if (!p) return;
	if (e->win != core_popat.w || e->win->buf != core_popat.b || e->win->line != core_popat.line || e->win->col != core_popat.col) {
		core_float(e, NULL, 0, 0, NULL);
		return;
	}
	for (int r = 0; r < p->h; r++)
		for (int c = 0; c < p->w; c++) wputs(g, p, r, c, " ", FACE_NONE);
	draw_win(e, g, p);
	for (int r = 0; r < p->h; r++)
		for (int c = 0; c < p->w; c++) {
			Cell *z = wcell(g, p, r, c);
			if (z && !z->bg && !(faces[z->face < FACES ? z->face : FACE_NONE].style & FACE_BG)) z->bg = FACE_NORMAL_FLOAT;
		}
}

/* ---- the completion popup (popupmenu.c), one on the screen as there ---- */

enum { PUM_DEF_HEIGHT = 10, PUM_WIDTH = 15 };   /* 'pumheight' 0, 'pumwidth' 15 */
static struct {
	int row, col, height, width, base, kind, extra, scrollbar, first;
	const PumItem *items;
} pum;

static const char *pum_text(const PumItem *it, int j)
{
	const char *s = j == 0 ? it->word : j == 1 ? it->kind : it->menu;
	return s && *s ? s : NULL;
}

/* pum_display(): placement below the cursor if there is room, else above;
   then pum_set_selected() scrolls so the selected item has context */
void core_pum(Editor *e, const PumItem *items, int n, int sel, size_t col)
{
	if (items != pum.items || n <= 0) pum.first = 0;
	pum.items = items;
	e->pum = n > 0 ? items : NULL;
	e->npum = n > 0 ? n : 0;
	e->pumsel = sel;
	e->pumcol = col;
	if (!e->pum) return;
	Win *w = e->win;
	core_update(e);
	win_drawn(e);                      /* pum_call_update_screen() */
	/* validate_cursor_col() with the cursor at the word's start; the row
	   stays the cursor's */
	int off = win_numw(w), width = w->w - off;
	long c = (long)core_vcol(e, w->line, col) + off;
	if (w->wrap && c >= w->w && width > 0) c -= ((c - w->w) / width + 1) * width;
	c = c > (long)w->left ? c - (long)w->left : 0;
	int prow = w->y + w->frame->s.wrow, cursor_col = w->x + (int)c;
	int above_row = 0, below_row = e->layout->top + e->layout->size[ROWS];   /* cmdline_row */
	if (below_row < w->y + w->h) below_row = w->y + w->h;
	/* pum_compute_vertical_placement() */
	pum.height = n < PUM_DEF_HEIGHT ? n : PUM_DEF_HEIGHT;
	if (prow + 2 >= below_row - pum.height && prow - above_row > (below_row - above_row) / 2) {
		int ctx = w->frame->s.wrow - w->frame->s.crow;
		if (ctx > 2) ctx = 2;
		if (prow >= n + ctx) { pum.row = prow - n - ctx; pum.height = n; }
		else { pum.row = 0; pum.height = prow - ctx; }
	} else {
		int ctx = w->frame->s.crow + w->frame->s.cheight - w->frame->s.wrow;
		if (ctx > 3) ctx = 3;
		pum.row = prow + ctx;
		pum.height = below_row - pum.row < n ? below_row - pum.row : n;
	}
	if (pum.height < 1 || (pum.height == 1 && n > 1)) { pum.height = 0; return; }
	/* pum_compute_size() */
	pum.base = pum.kind = pum.extra = 0;
	for (int i = 0; i < n; i++) {
		int *m[3] = { &pum.base, &pum.kind, &pum.extra };
		for (int j = 0; j < 3; j++) {
			const char *s = pum_text(&items[i], j);
			int cw = s ? grid_width(s, strlen(s)) + (j > 0) : 0;
			if (*m[j] < cw) *m[j] = cw;
		}
	}
	pum.scrollbar = pum.height < n;
	/* pum_compute_horizontal_placement() with set_pum_width_aligned_with_cursor() */
	int max_col = e->cols, desired = pum.base + pum.kind + pum.extra;
	int avail = max_col - cursor_col - pum.scrollbar;
	pum.col = cursor_col;
	pum.width = desired < PUM_WIDTH ? PUM_WIDTH : desired + 1;
	if (avail < pum.width) {
		if (avail > PUM_WIDTH) pum.width = avail;
		else if ((avail += cursor_col) > PUM_WIDTH) {
			pum.width = PUM_WIDTH + 1;
			pum.col = max_col - pum.width - pum.scrollbar;
		} else {
			pum.col = 0;
			pum.width = max_col - pum.scrollbar;
		}
	}
	/* pum_set_selected() */
	int h = pum.height, so = sel - h, context = h / 2;
	if (sel >= 0 && sel < n) {
		if (pum.first > sel - 4) {
			if (pum.first > sel - 2) {
				pum.first -= h - 2;
				if (pum.first < 0) pum.first = 0;
				else if (pum.first > sel) pum.first = sel;
			} else pum.first = sel;
		} else if (pum.first < so + 5) {
			if (pum.first < so + 3) pum.first = pum.first + h - 2 > so + 1 ? pum.first + h - 2 : so + 1;
			else pum.first = so + 1;
		}
		if (context > 3) context = 3;
		if (h > 2) {
			if (pum.first > sel - context) pum.first = sel - context > 0 ? sel - context : 0;
			else if (pum.first < sel + context - h + 1) pum.first = sel + context - h + 1;
		}
		if (pum.first > n - h) pum.first = n - h;
	}
}

int pum_side(const Editor *e)
{
	return !e->pum ? 0 : pum.row > e->win->y + e->win->frame->s.wrow ? pum.height : -pum.height;
}

/* pum_redraw(): word, kind and menu in columns, a space before the menu
   when it does not start at the screen's edge, '>' where text is cut, the
   scrollbar on the right */
static void draw_pum(Editor *e, Grid *g)
{
	if (!e->pum || !pum.height) return;
	int width = pum.width, col_off = pum.col > 0;
	int scroll_range = e->npum - pum.height, thumb_pos = 0, thumb_h = 1;
	if (pum.first > scroll_range) pum.first = scroll_range;
	if (pum.scrollbar) {
		thumb_h = pum.height * pum.height / e->npum;
		if (!thumb_h) thumb_h = 1;
		thumb_pos = (pum.first * (pum.height - thumb_h) + scroll_range / 2) / scroll_range;
	}
	int left = pum.col - col_off, iw[3] = { pum.base, pum.kind, pum.extra };
	for (int i = 0; i < pum.height; i++) {
		int idx = i + pum.first, r = pum.row + i, gc = col_off, tot = 0, trunc = 0;
		const PumItem *it = &e->pum[idx];
		/* the popup is a float: Neovim's compositor leaves the halves of a
		   double-width character it covers at its edges as they were,
		   where a write in the same grid would make them '>' and ' '
		   (measured: "ab漢 漢" under the popup's first cell, "全角" under
		   its last) */
		int end = left + col_off + width + pum.scrollbar;
		Cell *under = left > 0 && r < g->rows && left < g->cols && !g->c[r * g->cols + left].len
		              ? &g->c[r * g->cols + left - 1] : NULL, keep = under ? *under : (Cell){ 0 };
		Cell *after = r < g->rows && end < g->cols && !g->c[r * g->cols + end].len
		              ? &g->c[r * g->cols + end] : NULL, keep2 = after ? *after : (Cell){ 0 };
		for (int c = 0; c < col_off + width + pum.scrollbar; c++)
			grid_put(g, r, left + c, (const unsigned char *)" ", 1, 1, ATTR_NONE);
		for (int j = 0; j < 3; j++) {
			const char *p = pum_text(it, j);
			int next_empty = j == 2 || !pum_text(it, j + 1);
			if (p) {
				/* the text up to a tab, then two spaces for the tab */
				for (;;) {
					size_t n = strcspn(p, "\t");
					const unsigned char *s = (const unsigned char *)p;
					int cw = 0;
					for (size_t q = 0; q < n; q += uni_glen(s, n, q)) cw += uni_width(s, n, q);
					if (width - tot < cw + (next_empty ? 0 : 2)) trunc = 1;
					int avail = width - tot, shown = 0;
					for (size_t q = 0; q < n; q += uni_glen(s, n, q)) {
						int w1 = uni_width(s, n, q);
						if (trunc && shown + w1 > avail) break;
						put(g, r, left + gc + shown, s + q, uni_glen(s, n, q), w1);
						shown += w1;
					}
					gc += trunc ? shown : cw;
					if (p[n] != '\t') break;
					gc += 2;
					tot += 2;
					p += n + 1;
				}
			}
			int pad = j > 0 ? iw[1] + 1 : 1;
			if (j == 2 || (next_empty && (j == 1 || (j == 0 && !pum_text(it, 2)))) || pum.base + pad >= width)
				break;
			gc = col_off + pum.base + pad;
			tot = pum.base + pad;
		}
		if (trunc) grid_put(g, r, left + col_off + width - 1, (const unsigned char *)">", 1, 1, ATTR_NONE);
		paint(g, r, left, col_off + width, idx == e->pumsel ? FACE_PMENU_SEL : FACE_PMENU);
		if (pum.scrollbar)
			paint(g, r, left + col_off + width, 1, i >= thumb_pos && i < thumb_pos + thumb_h ? FACE_PMENU_THUMB : FACE_PMENU_SBAR);
		if (under) *under = keep;
		if (after) *after = keep2;
	}
}

/* draw_tabline() without 'tabline' (use_sep_chars off), the terminal's:
   per tab page its window count when over 1, + when a buffer shown there
   is changed, its current window's buffer name with shortened
   directories, and an X closing the current one */
static void draw_tabline(Editor *e, Grid *g)
{
	int n = 0, col = 0, cols = g->cols;
	for (Tab *t = e->tabs; t; t = t->next) n++;
	int tabwidth = (cols - 1 + n / 2) / n;
	if (tabwidth < 6) tabwidth = 6;
	for (Tab *t = e->tabs; t && col < cols - 4; t = t->next) {
		int scol = col, face = t == e->tab ? FACE_TABLINE_SEL : FACE_TABLINE, wins = 0, mod = 0;
		for (Win *w = tab_firstwin(e, t); w; w = w->next, wins++) mod |= core_modified(w->buf);
		char s[4200];
		col = grid_puts(g, 0, col, cols, " ", 1, ATTR_NONE, face);
		if (mod || wins > 1) {
			int k = wins > 1 ? snprintf(s, sizeof s, "%d", wins) : 0;
			if (col + k >= cols - 3) break;
			col = grid_puts(g, 0, col, cols, s, (size_t)k, ATTR_NONE, face);
			if (mod) col = grid_puts(g, 0, col, cols, "+", 1, ATTR_NONE, face);
			col = grid_puts(g, 0, col, cols, " ", 1, ATTR_NONE, face);
		}
		int room = scol - col + tabwidth - 1;
		if (room > 0) {
			/* get_trans_bufname() with home_replace(), then shorten_dir():
			   each directory to its first character, a leading ~ or . kept */
			const Buf *b = (t == e->tab ? e->win : t->win)->buf;
			const char *p = b->path ? b->path : "[No Name]";
			size_t hn = b->path ? home_len(p) : 0, d = 0;
			if (hn) s[d++] = '~', p += hn;
			const char *tail = strrchr(p, '/');
			for (int keep = 1, last = 0; *p && d < sizeof s - 1; p++) {
				int cont = (*p & 0xC0) == 0x80;   /* the rest of a character */
				if (tail && p < tail && *p != '/' && !(cont ? last : keep)) { last = 0; continue; }
				s[d++] = *p;
				last = 1;
				if (!cont) keep = *p == '/' || ((*p == '~' || *p == '.') && keep);
			}
			s[d] = 0;
			const unsigned char *u = (const unsigned char *)s;
			size_t at = 0;
			int len = grid_width(s, d);
			while (len > room) { len -= uni_width(u, d, at); at += uni_glen(u, d, at); }
			grid_puts(g, 0, col, cols, s + at, d - at, ATTR_NONE, face);
			col += len < cols - col - 1 ? len : cols - col - 1;
		}
		col = grid_puts(g, 0, col, cols, " ", 1, ATTR_NONE, face);
	}
	paint(g, 0, col, cols - col, FACE_TABLINE_FILL);
	grid_puts(g, 0, cols - 1, cols, "X", 1, ATTR_NONE, FACE_TABLINE);
}

static void draw(Editor *e, Grid *g, int cur);
/* A tab page that is not current is drawn as its own OS window shows it:
   its windows, and no command line, message or popup: those belong to the
   frame the user types in */
void core_draw(Editor *e, Tab *t, Grid *g)
{
	Tab *cur = e->tab;
	typing = e->win;
	if (!t || t == cur) { draw(e, g, 1); return; }
	struct Frame *drag = e->drag;   /* the current tab page's: still held */
	Win *carry = e->carry, *onto = e->onto;
	tab_use(e, t);
	draw(e, g, 0);
	tab_use(e, cur);
	e->drag = drag;
	e->carry = carry;
	e->onto = onto;
}

/* Under the sanitizers (every test run) each frame is drawn a second
   time without the line memo, and any cell that differs stops the
   editor: the memo's evidence (draw_win).  Not where a draw's matches
   ran out of 'redrawtime' (keys_hl_late()): each draw's then stop where
   its own time ran out */
#if defined(__SANITIZE_ADDRESS__)
#define MEMO_CHECK 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define MEMO_CHECK 1
#endif
#endif
static void draw_all(Editor *e, Grid *g, int cur);
static void draw(Editor *e, Grid *g, int cur)
{
	memo_frame++;
#ifdef MEMO_CHECK
	keys_hl_late();   /* what a frame the check left early (no grid) set */
#endif
	draw_all(e, g, cur);
#ifdef MEMO_CHECK
	static Grid full;
	if ((full.rows != g->rows || full.cols != g->cols) && grid_resize(&full, g->rows, g->cols)) return;
	nomemo = 1;
	draw_all(e, &full, cur);
	nomemo = 0;
	if (keys_hl_late()) return;
	int i = 0, n = g->rows * g->cols;
	while (i < n && grid_cell_eq(&g->c[i], &full.c[i])) i++;
	if (i < n || g->crow != full.crow || g->ccol != full.ccol) {
		fprintf(stderr, "core: the line memo drew cell %d of %d (%d: the cursor) unlike a full draw\n", i, n, n);
		abort();
	}
#endif
}

/* where core_drop() puts the window held, in Visual's background */
static void draw_drop(Editor *e, Grid *g)
{
	Win *w = e->onto;
	int d = e->dock, h = d == 'J' || d == 'K' ? w->h / 2 : w->h, n = d == 'H' || d == 'L' ? w->w / 2 : w->w;
	for (int r = 0; r < h; r++)
		for (int c = 0; c < n; c++) {
			Cell *z = wcell(g, w, d == 'J' ? w->h - 1 - r : r, d == 'L' ? w->w - 1 - c : c);
			if (z) z->bg = FACE_VISUAL;
		}
}

static void draw_all(Editor *e, Grid *g, int cur)
{
	layout_resize(e, g->rows, g->cols);
	core_update(e);
	win_drawn(e);
	grid_clear(g);
	for (Win *w = e->wins; w; w = w->next) {
		if (e->layout->zoom && w != e->win) continue;
		draw_win(e, g, w);
		if (w->frame->vsep) {
			unsigned char f = line_frame(e, w, 1) == e->drag ? FACE_WIN_SEPARATOR_HELD : FACE_WIN_SEPARATOR;
			for (int r = 0; r < w->h; r++)
				if (grid_put(g, w->y + r, w->x + w->w, (const unsigned char *)"│", 3, 1, ATTR_COL_LINE))
					paint(g, w->y + r, w->x + w->w, 1, f);
		}
		draw_status(e, g, w);
	}
	if (cur && e->onto) draw_drop(e, g);
	if (cur && tabline_height(e)) draw_tabline(e, g);
	if (cur && !e->pum) draw_pop(e, g);
	/* the command line, or the mode and the last message (showmode) */
	int r = e->layout->top + e->layout->size[ROWS];
	Win *w = e->win;
	g->crow = w->y + w->frame->s.wrow;
	g->ccol = w->x + w->frame->s.wcol;
	if (!cur) return;
	if (e->mode == MODE_CMDLINE) {
		char t[2] = { (char)e->cmdtype, 0 };
		int cc = grid_puts(g, r, 1, g->cols, e->cmd, e->cmdpos, ATTR_NONE, FACE_NONE);
		grid_puts(g, r, 0, 1, t, 1, ATTR_NONE, FACE_NONE);
		grid_puts(g, r, cc, g->cols, e->cmd + e->cmdpos, e->cmdlen - e->cmdpos, ATTR_NONE, FACE_NONE);
		g->crow = r;
		g->ccol = cc < g->cols ? cc : g->cols - 1;
		return;
	}
	/* the mode goes on the screen's last row (msg_pos_mode()), below a
	   taller command line; a message at the command line's first */
	static const char *const mode[] = { "-- VISUAL --", "-- VISUAL LINE --", "-- VISUAL BLOCK --", "-- INSERT --", "-- REPLACE --" };
	int m = e->mode == MODE_INSERT ? 3 + !!e->ks.replace : e->ks.visual == 'v' ? 0 : e->ks.visual == 'V' ? 1 : e->ks.visual ? 2 : -1;
	if (m >= 0) grid_puts(g, e->rows - 1, 0, g->cols, mode[m], strlen(mode[m]), ATTR_NONE, FACE_NONE);
	else grid_puts(g, r, 0, g->cols, e->msg, strlen(e->msg), ATTR_NONE, FACE_NONE);
	draw_pum(e, g);
	if (e->pum) draw_pop(e, g);   /* the suggestion's, over the list where it must be */
}
