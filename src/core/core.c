/* Buffers: their text, undo, saving, and moving between them. */
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core_int.h"
#include "fold.h"
#include "git.h"
#include "keys.h"
#include "kitten.h"
#include "loop.h"
#include "lsp.h"
#include "snip.h"
#include "str.h"
#include "syntax.h"
#include "tools.h"
#include "uni.h"

enum { DEL = -1 };                 /* mark_adjust()'s MAXLNUM: the lines are deleted */
static int reloading;              /* :e replaces the text but keeps the cursors; 2: with no undo step */
static int top_file_num;           /* the last buffer number (Neovim's), never reused */
/* the line of the entry buflist_new() gives a buffer: lnum 0, no window */
static const size_t UNSET = (size_t)-1;

/* clear_wininfo() and the entry buflist_new() pushes for the window w:
   lnum 0, no options (wrap -1) */
static void wininfo_clear(Buf *b)
{
	for (WinInfo *i = b->wi, *nx; i; i = nx) { nx = i->next; fold_free(i->fold); free(i); }
	b->wi = NULL;
}

static void wininfo_reset(Buf *b, Win *w)
{
	wininfo_clear(b);
	if ((b->wi = calloc(1, sizeof *b->wi))) {   /* else only a position is lost */
		b->wi->win = w;
		b->wi->line = UNSET;
		b->wi->wrap = -1;
	}
}

size_t buf_lines(const Buf *b) { return text_lines(b->text); }
size_t core_lines(const Editor *e) { return buf_lines(e->buf); }
size_t core_line_start(const Editor *e, size_t l) { return text_line_start(e->buf->text, l); }

size_t core_line_len(const Editor *e, size_t l)
{
	return text_line_start(e->buf->text, l + 1) - text_line_start(e->buf->text, l) - 1;
}

const unsigned char *core_line(Editor *e, size_t l, size_t *len)
{
	size_t at = core_line_start(e, l), n = core_line_start(e, l + 1) - at - 1;
	if (n + 1 > e->lbcap) {
		/* doubling: a line growing a byte at a time reallocates log n times */
		size_t cap = 2 * e->lbcap > n + 1 ? 2 * e->lbcap : n + 1;
		unsigned char *b = realloc(e->lb, cap);
		if (!b) { *len = 0; return (const unsigned char *)""; }
		e->lb = b; e->lbcap = cap;
	}
	*len = text_read(e->buf->text, at, (char *)e->lb, n);
	return e->lb;
}

void lit_init(LineIt *it, const Buf *b, size_t l)
{
	it->t = b->text;
	it->pos = text_line_start(b->text, l);
	it->end = text_line_start(b->text, l + 1) - 1;
	it->i = it->n = 0;
}

size_t lit_next(LineIt *it, const unsigned char **s)
{
	/* half a buffer ahead, so a cluster is read whole (a longer one is cut
	   where the buffer ends) */
	if (it->n - it->i < sizeof it->b / 2 && it->pos < it->end) {
		size_t k = it->n - it->i, want = sizeof it->b - k;
		memmove(it->b, it->b + it->i, k);
		if (want > it->end - it->pos) want = it->end - it->pos;
		it->n = k + text_read(it->t, it->pos, (char *)it->b + k, want);
		it->pos += want;
		it->i = 0;
	}
	if (it->i >= it->n) return 0;
	size_t k = uni_glen(it->b, it->n, it->i);
	*s = it->b + it->i;
	it->i += k;
	return k;
}

/* the printable ASCII that s[0, n) starts with, in blocks of 32, which gcc and
   clang -O2 turn into vector compares; not the last before another
   character, which may join it */
static size_t plain(const unsigned char *s, size_t n)
{
	size_t i = 0;
	for (unsigned char bad = 0; n - i >= 32; i += 32) {
		for (int j = 0; j < 32; j++) bad |= (unsigned char)(s[i + j] - 0x20) > 0x5e;
		if (bad) break;
	}
	while (i < n && s[i] >= 0x20 && s[i] < 0x7f) i++;
	return i ? i - 1 : 0;
}

size_t lit_plain(LineIt *it, size_t max)
{
	size_t n = it->n - it->i, k = plain(it->b + it->i, n < max ? n : max), p = it->pos - n, p0 = p, z;
	it->i += k;
	/* a line past the last starts after its end (lit_init()) */
	if (k + 1 < n || it->end < p + sizeof it->b || max < sizeof it->b) return k;
	z = max < it->end - p ? p + max : it->end;
	do {
		const char *s = text_chunk(it->t, p, &n);
		if (n > z - p) n = z - p;
		p += k = plain((const unsigned char *)s, n);
		/* the chunk's last byte is read again with what follows it */
		if (k + 1 == n && p + 1 < z) {
			unsigned char c[2];
			text_read(it->t, p, (char *)c, 2);
			if (c[0] >= 0x20 && c[0] < 0x7f && c[1] < 0x80) p++, k++;
		}
	} while (k == n);
	it->pos = p;
	it->i = it->n = 0;
	return p - p0;
}

int core_cellw(const Win *w, const unsigned char *s, size_t n, size_t i, size_t v)
{
	if (s[i] == '\t') return TABSTOP - (int)(v % TABSTOP);
	if (s[i] < 0x20 || s[i] == 0x7f) return 2;                      /* ^X */
	int c = uni_width(s, n, i);
	if (c != 2 || s[i] < 0x80 || !w->wrap) return c;
	/* charsize_regular(): a double-width character that would start in a
	   wrapping window's last column (in_win_border()) takes that cell too,
	   drawn as '>' */
	int tw = w->w - win_numw(w);
	return tw > 0 && v % (size_t)tw == (size_t)tw - 1 ? 3 : 2;
}

static int isbreak(unsigned char c) { return c && strchr(" \t!@*-+;:,./?", c); }   /* 'breakat' */

int lbr_cellw(const Win *w, Lbr *b, const LineIt *it, const unsigned char *s, size_t k, size_t v, int *head)
{
	int size = core_cellw(w, s, k, 0, v), W;
	*head = 0;
	if (!w->lbr || !w->wrap || (W = w->w - win_numw(w)) <= 0) return size;
	unsigned char nx = it->i < it->n ? it->b[it->i] : 0;
	/* get_breakindent_win(): the indent ('breakindentopt' min:20); the
	   line's whole indent where the line breaks after it, else as much of
	   it as is under v, which is as far as it is clamped (W - 20) */
	b->white = b->white && (*s == ' ' || *s == '\t');
	b->ind += b->white ? size : 0;
	int bri = b->ind < W - 20 ? b->ind : W - 20 > 0 ? W - 20 : 0, seen = b->seen;
	b->seen = seen || !isbreak(*s);
	if (bri > 0) {
		long wc = (long)v, added = 0;
		if (wc >= W) {
			wc %= W;
			if (wc < bri) added = bri - wc, wc = bri;
		}
		if (wc + size > W) added += (size - (W - wc) + (W - bri) - 1) / (W - bri) * bri;
		size += (int)added;
		*head = (int)added;
	}
	/* a blank before a word, past the line's leading break characters:
	   the row's rest when the word does not fit */
	if (isbreak(*s) && !isbreak(nx) && seen) {
		long adj = size - 1, cm = W - adj, v2 = (long)v;
		if ((long)v >= cm) cm = W + (((long)v + adj - W) / W + 1) * W - adj;
		LineIt c = *it;
		const unsigned char *q;
		unsigned char pb = *s;
		for (size_t n; (n = lit_next(&c, &q)) && (isbreak(*q) || v2 == (long)v || !isbreak(pb)); pb = *q) {
			int x = core_cellw(w, q, n, 0, (size_t)v2);
			if ((v2 += x == 3 && *q >= 0x80 ? 2 : x) >= cm) { size = (int)(cm - (long)v + adj); break; }
		}
	}
	return size;
}

size_t win_vcol_end(const Win *w, size_t l)
{
	LineIt it;
	const unsigned char *s;
	size_t v = 0, k;
	Lbr b = { 0, 1, 0 };
	lit_init(&it, w->buf, l);
	do {
		if (!w->lbr) v += lit_plain(&it, (size_t)-1);
		if ((k = lit_next(&it, &s))) v += (size_t)lbr_cellw(w, &b, &it, s, k, v, &(int){ 0 });
	} while (k);
	return v;
}

/* ---- opening and closing buffers ---- */

enum { J_NOEOL = 1 << 8, J_DOS = 1 << 9 };   /* the journal keeps noeol and dos with the flags */
#ifdef _WIN32
enum { DOS_FIRST = 1 };   /* file.h: file_eol's format for data with no LF */
#else
enum { DOS_FIRST = 0 };
#endif

static unsigned jstate(const Buf *b) { return b->flags | (b->noeol ? J_NOEOL : 0) | (b->dos ? J_DOS : 0); }
/* msg_add_fileformat(): the format is named only where it is not the
   system's first; it follows [noeol] without a space */
static const char *ff(const Buf *b, int noeol)
{
	return b->dos == DOS_FIRST ? "" : b->dos ? (noeol ? "[dos]" : " [dos]") : (noeol ? "[unix]" : " [unix]");
}

/* The journal's base, written before an edit's new bytes stand in the text;
   undo_seen without it says E297.  A text without a name gets its journal
   here, at its first edit (VS Code's hot exit); refused, it is not asked for
   again */
static void based(Buf *b)
{
	Text *t;
	unsigned st;
	FileId id;
	if (!b->journal && !b->path && !b->nofile && b->jerr >= 0 && journal_nameless(JOURNAL_TEXT, 0, &b->journal, &t, &st, &id)) b->jerr = 2;
	if (b->journal && journal_base(b->journal, b->text, jstate(b), &b->id)) b->jerr = 1;
}

/* every change reaches the syntax tree, the language server and the
   journal while the old text is still there (UndoHook).  An edit's record carries the state after
   it (jnext), so a kill between two writes cannot keep the change with a
   stale state (review of PR 16, 7); an undo step's state is known only once
   it is done, so jdone records it then */
static unsigned jnext = (unsigned)-1;   /* -1: the state now */
void core_mc_follow(Buf *b, size_t pos, size_t ndel, size_t nins)
{
	Str *m[2] = { &b->mc, &b->mclast };
	for (int k = 0; k < 2; k++)
		for (size_t i = 0; i < m[k]->n / sizeof(MCursor); i++) {   /* s is NULL with none */
			MCursor *c = (MCursor *)m[k]->s + i;
			c->at = text_follow(c->at, c->id <= SIZE_MAX / 2, pos, ndel, nins);
		}
}

/* the cursors now, for an undo group (one buffer that only grows) */
static const Str *mc_snap(const Buf *b)
{
	static Str s;
	s.n = 0;
	if (b->mc.n) str_add(&s, b->mc.s, b->mc.n);
	return &s;
}

/* a reload or wipe leaves no place they could stand (mc_buf_clear()) */
static void mc_drop(Buf *b) { b->mc.n = b->mclast.n = 0; }

static size_t undo_at;   /* where the last change that undo or redo made is */
static void undo_seen(void *ctx, const Text *t, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	undo_at = pos;
	Buf *b = ctx;
	b->tick++;
	core_mc_follow(b, pos, ndel, nins);
	if (b->syn) syntax_edit(b->syn, t, pos, ndel, ins, nins);
	lsp_edit(b->lsp, t, pos, ndel, ins, nins);
	/* a snippet's stops move as Neovim's extmark_splice() moves extmarks,
	   each with its gravity (package 4's, agreed by thread 0) */
	snip_edit(b, t, pos, ndel, ins, nins);
	if (b->journal && journal_edit(b->journal, pos, ndel, ins, nins, jnext != (unsigned)-1 ? jnext : jstate(b))) b->jerr = 1;
}

static void settle(void *e);

static const char NOJOURNAL[] = "E303: Unable to open journal, recovery impossible";

/* a text without a name that is empty again is nothing for a crash to bring back */
static void emptied(Buf *b) { if (b->journal && !b->path && text_len(b->text) == 1) journal_saved(b->journal); }

/* After a command's change: its new state for the journal, and the
   warnings (W11 for an outside change, once; E297 if the journal failed). */
static void jdone(Editor *e, Buf *b, unsigned before)
{
	if (b->journal && jstate(b) != before && journal_edit(b->journal, 0, 0, "", 0, jstate(b))) b->jerr = 1;
	emptied(b);
	if (b->jerr > 0) { core_msg(e, b->jerr > 1 ? NOJOURNAL : "E297: Write error in journal"); b->jerr = b->jerr > 1 ? -1 : 0; }
	else if (b->changed == 1 && !reloading) {
		b->changed = 2;
		core_msg(e, "W11: Warning: File \"%s\" has changed since editing started", b->path);
	}
	/* an undo back to no changes: the file it missed is read, once quiet as
	   any other (its writer may be between truncating it and writing) */
	if (b->changed && !reloading && !core_modified(b)) loop_timer(settle, e, 100);
}

/* 'undofile' (F1.6): whether b's undo is kept.  Not for the connections file,
   under whatever name, nor for a file that is gone, which may have been it:
   its passwords stay in it alone. */
static int undo_keeps(const Buf *b)
{
	char f[PATH_MAX];
	FileId id;
	file_stdpath(f, sizeof f, 2, "/sql");
	return b->full && b->id.exists && !(!file_id(f, &id) && id.exists && id.dev == b->id.dev && id.ino == b->id.ino);
}

/* u_read_undo(): NULL if none is kept that leads to b's text */
static Undo *undo_kept(const Buf *b)
{
	char *p = NULL;
	size_t n = 0;
	if (undo_keeps(b)) file_kept("undo", b->path, &p, &n);
	Undo *u = undo_read(b->text, p, n);
	free(p);
	return u;
}

/* u_write_undo(), once b's text is the file's (UndoKeep.tla): 0 ok or not kept */
static int undo_keep(const Buf *b)
{
	Str s = { 0 };
	int r = undo_keeps(b) && (undo_write(b->undo, b->text, &s) || file_keep("undo", b->path, s.s, s.n));
	str_free(&s);
	return r;
}

/* A crashed session's journal: its text replaces the file's, unless it
   would save to exactly the file's bytes (a crash right after a save, also
   a power loss that brings back the journal from before it: review of PR
   16, 3).  One change, so u shows the file's.  Its FileId is kept, so a file
   changed since is refused at a plain :w.  0 ok, -1 out of memory. */
static int recover(Buf *b, Text *t, unsigned st, const FileId *id, size_t n)
{
	size_t tn = st & CORE_EMPTY ? 0 : text_len(t) - (st & J_NOEOL ? 1 : 0);
	/* b's text is the file's after file_eol, which is undone exactly when the
	   format is the same */
	int same = tn == n && !(st & J_DOS) == !b->dos;
	for (size_t p = 0, k; same && p < n; p += k) {
		const char *s = text_chunk(t, p, &k);
		if (k > n - p) k = n - p;
		same = text_has(b->text, p, s, k);
	}
	if (same) { text_free(t); journal_saved(b->journal); return 0; }
	size_t len = text_len(b->text), rn = text_len(t);
	char *p = malloc(len + rn + 1);
	int r = !p || undo_record(b->undo, 0, p, text_read(b->text, 0, p, len), p + len, text_read(t, 0, p + len, rn),
	                          (UndoCursor){ 0, 0, b->flags }, st & CORE_EMPTY);
	free(p);
	if (r) { text_free(t); return -1; }
	undo_close(b->undo);
	text_free(b->text);
	b->text = t;
	b->flags = st & CORE_EMPTY;
	b->noeol = !!(st & J_NOEOL);
	b->dos = !!(st & J_DOS);
	b->changed = !file_same(id, &b->id);
	b->id = *id;
	return 0;
}

/* :bd leaves a buffer unlisted (b_p_bl off) and unloaded, its number and
   name kept; :b N loads it again without listing it, CTRL-^ and :e list
   it again (measured in nvim --headless, 11 runs).  e->bufs holds the
   listed buffers, this list the others, both by number. */
static Buf *unlisted;

Buf *buf_unlisted(void) { return unlisted; }

static Buf **buf_slot(Buf **p, int nr)
{
	while (*p && (*p)->nr < nr) p = &(*p)->next;
	return p;
}

static Buf *buf_last(Editor *e)
{
	Buf *b = e->bufs;
	while (b->next) b = b->next;
	return b;
}

static void buf_unlink(Buf **p, Buf *b)
{
	while (*p != b) p = &(*p)->next;
	*p = b->next;
}

static int buf_listed(const Editor *e, const Buf *b)
{
	for (const Buf *x = e->bufs; x; x = x->next) if (x == b) return 1;
	return 0;
}

static Buf *find(Buf *b, int nr)
{
	while (b && b->nr != nr) b = b->next;
	return b;
}

Buf *core_buf_find(Editor *e, int nr) { return find(e->bufs, nr); }

/* buflist_findnr(): listed or not */
static Buf *buf_find(Editor *e, int nr)
{
	Buf *b = find(e->bufs, nr);
	return b ? b : find(unlisted, nr);
}

static void umarks_drop(const Buf *b);

/* the undo history goes, as undolevels -1 drops it, and the marks it kept */
static void undo_drop(Buf *b)
{
	Undo *u = undo_new();
	if (u) {
		umarks_drop(b);
		undo_free(b->undo);
		b->undo = u;
		undo_hook(u, undo_seen, b);
		b->saved_seq = undo_seq(u);
	}
}

void core_buf_fill(Editor *e, Buf *b, const char *s, size_t n, size_t line)
{
	if (b->id.exists) { core_msg(e, "%s is a file: an answer meant for another buffer was dropped", b->path); return; }
	if (b->syn) syntax_edit(b->syn, b->text, 0, text_len(b->text), s, n);   /* the tree hears of a fill as of any change, or it colours the new text with the old one's tokens */
	text_delete(b->text, 0, text_len(b->text));
	text_insert(b->text, 0, s, n);
	/* the buffer is as written (the file manager's, which edits it) */
	undo_drop(b);
	mc_drop(b);
	if (b->journal) journal_saved(b->journal);
	b->flags &= ~(unsigned)CORE_EMPTY;
	size_t last = buf_lines(b) ? buf_lines(b) - 1 : 0;
	FOR_ALL_TAB_WINDOWS(e, w)   /* a frame that shows b too: drawn by its own OS window */
		if (w->buf == b) {
			size_t l = line == SIZE_MAX ? w->line : line;
			w->line = l < last ? l : last;
			w->col = w->want = 0;
			if (w->top > w->line) w->top = w->line;
			win_invalidate(w);   /* changed_lines(): botline and topline looked at again */
		}
	core_changed = 1;
}

static int edit(Editor *e, size_t pos, size_t ndel, const char *ins, size_t nins, unsigned after);

/* aucmd_prepbuf() and aucmd_restbuf() around edit(): b current in a window
   of its own for the call (so mark_adjust() moves every real window), then
   the current window and buffer back; a nomodifiable b written as text
   only */
/* aucmd_prepbuf(): edit() in b, current in a window of its own with the
   cursor at pos; the current window and buffer back after */
static int edit_in(Editor *e, Buf *b, size_t pos, size_t ndel, const char *s, size_t n, unsigned after)
{
	Buf *ob = e->buf;
	Win *ow = e->win, w = *ow;
	w.buf = b, w.line = text_line_of(b->text, pos), w.col = pos - text_line_start(b->text, w.line);
	e->buf = b, e->win = &w;
	int r = edit(e, pos, ndel, s, n, after);
	e->buf = ob, e->win = ow;
	return r;
}

static int buf_edit(Editor *e, Buf *b, size_t pos, size_t ndel, const char *s, size_t n)
{
	size_t last = buf_lines(b) ? buf_lines(b) - 1 : 0;
	int r = 0;
	/* an edit above the last line moves the windows below it with their
	   text (mark_adjust), so the last line's stay on it */
	if (text_line_of(b->text, pos) < last) last = SIZE_MAX;
	if (b->nomodifiable) {
		text_insert(b->text, pos, s, n);
		b->flags &= ~(unsigned)CORE_EMPTY;
	} else {
		r = edit_in(e, b, pos, ndel, s, n, n ? b->flags & ~(unsigned)CORE_EMPTY : b->flags);
		undo_close(b->undo);
	}
	for (Win *w = e->wins; !r && w; w = w->next)
		if (w->buf == b && w->line >= last) w->line = buf_lines(b) - 1, w->col = w->want = 0;
	core_changed = 1;
	return r;
}

int core_buf_edit(Editor *e, Buf *b, size_t pos, size_t ndel, const char *s, size_t n)
{
	if (b->nomodifiable) { core_msg(e, "E21: Cannot make changes, 'modifiable' is off"); return -1; }
	return buf_edit(e, b, pos, ndel, s, n);
}

void core_buf_append(Editor *e, Buf *b, const char *s, size_t n) { buf_edit(e, b, text_len(b->text), 0, s, n); }

int core_buf_nwindows(const Editor *e, const Buf *b)
{
	int n = 0;
	FOR_ALL_TAB_WINDOWS(e, w) n += w->buf == b;
	return n;
}

long core_buf_shown(const Editor *e, int nr)
{
	long k = 1;
	for (const Win *w = e->wins; w; w = w->next, k++) if (w->buf->nr == nr) return k;
	return 0;
}

int core_buf_elsewhere(const Editor *e, int nr)
{
	for (const Tab *t = e->tabline ? NULL : e->tabs; t; t = t->next)
		for (const Win *w = t == e->tab ? NULL : t->wins; w; w = w->next) if (w->buf->nr == nr) return 1;
	return 0;
}

void core_visual(Editor *e, size_t *a, size_t *z)
{
	size_t l1 = e->ks.vline, c1 = e->ks.vcol, l2 = e->win->line, c2 = e->win->col, len;
	if (l1 > l2 || (l1 == l2 && c1 > c2)) l1 = l2, c1 = c2, l2 = e->ks.vline, c2 = e->ks.vcol;
	const unsigned char *l = core_line(e, l2, &len);
	int chars = e->ks.visual == 'v';
	*a = core_line_start(e, l1) + (chars ? c1 : 0);
	*z = core_line_start(e, l2) + (chars && c2 < len ? c2 + uni_glen(l, len, c2) : len + 1);
	if (*z > text_len(e->buf->text)) *z = text_len(e->buf->text);
}

/* ---- the LSP float (lsp/util.lua open_floating_preview()) ---- */

struct PopAt core_popat;

static int blank_line(const char *s, size_t n)   /* is_blank_line(): ^%s*$ */
{
	for (size_t i = 0; i < n; i++) if (!memchr(" \t\v\f\r", s[i], 5)) return 0;
	return 1;
}

/* is_separator_line(): a thematic break, up to 3 spaces, then 3 or more of
   one of - _ * with spaces and tabs between */
static int separator(const char *s, size_t n)
{
	size_t i = 0, k = 0;
	while (i < n && i < 3 && s[i] == ' ') i++;
	if (i == n || (s[i] != '-' && s[i] != '_' && s[i] != '*')) return 0;
	for (char d = s[i]; i < n; i++)
		if (s[i] == d) k++;
		else if (s[i] != ' ' && s[i] != '\t') return 0;
	return k >= 3;
}

/* _make_floating_popup_size(): the widest line, at most the current
   window's width cw; the rows its lines take wrapped at cw */
static int pop_rows(size_t v, int cw) { return v > (size_t)cw ? (int)((v + (size_t)cw - 1) / (size_t)cw) : 1; }

static int pop_size(Win *p, int cw, int *rows)
{
	size_t wd = 0, n = buf_lines(p->buf);
	*rows = 0;
	for (size_t l = 0; l < n; l++) {
		size_t v = win_vcol_end(p, l);
		if (v > wd) wd = v;
		*rows += pop_rows(v, cw);
	}
	return wd < (size_t)cw ? (int)wd : cw;
}

/* core_float's faces, one per byte of the float's text: over the
   Markdown colours where not 0 */
static unsigned char *pop_face;
static void pop_faces(const Buf *b, size_t a, size_t z, unsigned char *face)
{
	if (b->syn) syntax_faces(b->syn, a, z, face);
	else memset(face, 0, z - a);
	for (size_t i = a; i < z; i++)
		if (pop_face[i]) face[i - a] = pop_face[i];
}

void core_float(Editor *e, const char *s, size_t n, int md, const unsigned char *face)
{
	Win *p = e->pop, *w = e->win;
	if (p) {
		syntax_free(p->buf->syn);
		text_free(p->buf->text);
		free(p->buf);
		free(p);
		e->pop = NULL;
	}
	free(pop_face);
	pop_face = NULL;
	if (!s) return;
	/* vim.split(.., '\n', { trimempty = true }), then (Markdown)
	   _normalize_markdown(): blank lines in a row become the first,
	   a thematic break the divider, the width of the widest line before,
	   without the blank lines around it */
	while (n && s[0] == '\n') s++, n--, face += face != NULL;
	while (n && s[n - 1] == '\n') n--;
	size_t nl = 1, k = 0, m = 0;
	for (size_t i = 0; i < n; i++) nl += s[i] == '\n';
	size_t *at = malloc(2 * nl * sizeof *at);   /* each line's start and end */
	char *o = malloc(n + 1 + nl * (3 * (size_t)(w->w > 0 ? w->w : 0) + 1));
	p = calloc(1, sizeof *p);
	Buf *b = calloc(1, sizeof *b);
	unsigned char *pf = face ? calloc(n + 1 + nl * (3 * (size_t)(w->w > 0 ? w->w : 0) + 1), 1) : NULL;
	if (o) memcpy(o, s, n), o[n] = '\n';
	if (pf) memcpy(pf, face, n);
	if (!at || !o || !p || !b || (face && !pf) || !(b->text = text_new(o, n + 1))) { free(at); free(o); free(p); free(b); free(pf); return; }
	pop_face = pf;
	b->faces = pf ? pop_faces : NULL;
	at[0] = 0;
	for (size_t i = 0; i <= n; i++)
		if (i == n || s[i] == '\n') {
			at[2 * k + 1] = i;
			if (++k < nl) at[2 * k] = i + 1;
		}
	p->buf = b;
	b->nonumber = 1;
	int width = pop_size(p, w->w, &(int){ 0 }), height;
#define BLANK(l) blank_line(s + at[2 * (l)], at[2 * (l) + 1] - at[2 * (l)])
	if (md) {
		/* collapse_blank_lines(), then replace_separators() on its lines */
		for (size_t l = 0, j = 0; l < nl; l++, j++) {
			at[2 * j] = at[2 * l], at[2 * j + 1] = at[2 * l + 1];
			if (BLANK(j)) while (l + 1 < nl && BLANK(l + 1)) l++;
			k = j + 1;
		}
		size_t last = 0;   /* where the last line written starts */
		for (size_t l = 0; l < k; l++) {
			const char *t = s + at[2 * l];
			size_t tn = at[2 * l + 1] - at[2 * l];
			if (separator(t, tn)) {
				if (l > 0 && BLANK(l - 1)) m = last;
				last = m;
				for (int c = 0; c < width; c++) memcpy(o + m, "\xe2\x94\x80", 3), m += 3;
				if (pf) memset(pf + last, 0, m - last);
				if (l + 1 < k && BLANK(l + 1)) l++;
			} else {
				last = m;
				memcpy(o + m, t, tn);
				if (pf) memcpy(pf + m, face + (t - s), tn);
				m += tn;
			}
			if (pf) pf[m] = 0;
			o[m++] = '\n';
		}
#undef BLANK
		text_delete(b->text, 0, text_len(b->text));
		text_insert(b->text, 0, o, m);
		b->syn = syntax_open("float.md", b->text);
		/* parsed now, then its injections (the C of a fenced block, the
		   inline grammar), which are parsed where faces were asked for */
		unsigned char f[1024];
		syntax_update(b->syn, b->text, NULL, &(size_t){ 0 }, &(size_t){ 0 });
		for (size_t a = 0; a < m; a += sizeof f) syntax_faces(b->syn, a, a + sizeof f < m ? a + sizeof f : m, f);
		while (syntax_update(b->syn, b->text, NULL, &(size_t){ 0 }, &(size_t){ 0 })) ;
		p->conceal = 2;
	}
	free(at);
	free(o);
	p->wrap = 1;
	width = pop_size(p, w->w, &height);
	int fits = (size_t)height == buf_lines(b);
	/* make_floating_popup_options(): below the cursor when more lines are
	   there than above it, left-aligned to it when the screen is wide
	   enough from the window's column (wincol() against 'columns', as
	   there); then the compositor keeps it on the screen, above the
	   command line (win_float_update_position()) */
	core_update(e);
	win_drawn(e);
	int wrow = w->frame->s.wrow, wcol = w->frame->s.wcol, below = w->h - wrow > wrow, far = 0;
	/* the other side of the cursor than the completion popup's; where the
	   text does not fit there, the popup's side when that has more room
	   left beside the popup, at its far end; over the popup's far half
	   where neither has room to say anything */
	int pum = pum_side(e), room = below ? w->h - wrow : wrow;
	if (pum) {
		room = pum > 0 ? wrow : w->h - wrow - 1;
		int its = w->h - 1 - room, left = its - abs(pum);
		if (room < 5 && left < 5) left = its / 2;
		far = height > room && left > room;
		below = far == (pum > 0);
		if (far) room = left;
	}
	p->h = height < room ? height : room;
	p->w = width;
	p->lbr = 1;
	/* then (Markdown) render-markdown's fix_lsp_window(): fewer rows if
	   the text takes fewer ('linebreak' and 'breakindent' on) without the
	   fence lines code.lua hides (border "hide": a closing fence, an
	   opening one without a language) of the blocks starting in its view
	   (env.range(): the window's lines and 20 more).  open_floating_preview()'s
	   own pass hides no more: the float's FileType attached render-markdown,
	   whose ts.init() turned the TS highlighter's conceal_lines off.
	   Neovim then draws those fences all the same, so the last rows are
	   cut (measured); beside the popup, where Neovim has no float, not */
	if (md && !pum) {
		SyntaxMd d;
		height = 0;
		for (size_t l = 0, o = 0, v = (size_t)p->h + 20; l < buf_lines(b); l++) {
			int c = syntax_md(b->syn, b->text, l, &d) ? d.code : 0;
			o = c == 1 ? l : o;
			if (!((c == 3 && o < v) || (c == 1 && !d.nlang && l < v)))
				height += pop_rows(win_vcol_end(p, l), width);
		}
		if (height < p->h) p->h = height;
	}
	p->wrap = !(md && fits);   /* and 'wrap' off when no line is wider than the window */
	p->y = far ? below ? w->y + w->h - p->h : w->y : below ? w->y + wrow + 1 : w->y + wrow - p->h;
	p->x = wcol + 1 + width <= e->cols ? w->x + wcol : w->x + wcol + 1 - width;
	if (p->y > e->rows - 1 - p->h) p->y = e->rows - 1 - p->h;
	if (p->x > e->cols - p->w) p->x = e->cols - p->w;
	if (p->y < 0) p->y = 0;
	if (p->x < 0) p->x = 0;
	e->pop = p;
	core_popat = (struct PopAt){ w, w->buf, w->line, w->col };
	core_changed = 1;
}

/* Loads path into b, a buffer without text (path NULL: empty, no name).
   -1 on error, msg set, b as it was. */
/* Neovim's full name (fix_fname()), or the name as typed when it has none */
static void full_name(const char *path, char *full)
{
	if (file_full(path, full)) snprintf(full, PATH_MAX, "%s", path);
}

static void on_watch(void *e, int fd) { core_watch(e, fd); }

/* the buffer's directory watch, given back (file_unwatch) */
static void buf_unwatch(Buf *b)
{
	if (b->watch >= 0 && file_unwatch(b->watch)) loop_unwatch(b->watch);
	b->watch = -1;
}

int core_buf_watch(Editor *e, Buf *b, const char *path)
{
	if (!path) { buf_unwatch(b); return 0; }
	if ((b->watch = file_watch(path)) < 0) return -1;
	/* the fd is every file's, so the others are looked at too */
	core_watch(e, b->watch);
	/* the loop calls core_watch when it is readable: once per fd
	   (loop_watch would add it twice), which every file or, on
	   Windows, every file of a directory shares */
	loop_unwatch(b->watch);
	loop_watch(b->watch, on_watch, e);
	return 0;
}

/* the name as typed and Neovim's full name (b_sfname, b_ffname, at *fullp)
   in one block, freed with b->path; NULL out of memory */
static char *buf_name(const char *path, char **fullp)
{
	char full[PATH_MAX];
	size_t pl = strlen(path) + 1;
	full_name(path, full);
	char *name = malloc(pl + strlen(full) + 1);
	if (!name) return NULL;
	*fullp = strcpy(name + pl, full);
	return memcpy(name, path, pl);
}

static int buf_load(Editor *e, Buf *b, const char *path)
{
	char *name = NULL, *full = NULL, last;
	size_t n, bytes = 0;
	FileId id = { 0 };
	Text *t;
	Undo *u;
	const Buf was = *b;
	int dos = DOS_FIRST;
	if (path) {
		if (!(name = buf_name(path, &full))) goto oom;
		if (!(t = file_text(path, &dos, &bytes, &id))) {
			core_msg(e, "\"%s\": cannot read", path);
			free(name);
			return -1;
		}
	} else t = text_new("", 0);
	n = t ? text_len(t) : 0;
	int noeol = !n || !text_read(t, n - 1, &last, 1) || last != '\n';
	u = undo_new();
	if (!t || !u || (noeol && text_insert(t, n, "\n", 1))) {
		text_free(t);
		undo_free(u);
		free(name);
		goto oom;
	}
	b->text = t;
	b->undo = u;
	b->path = name;
	b->full = full;
	b->id = id;
	b->noeol = noeol;
	b->dos = dos;
	b->flags = n ? 0 : CORE_EMPTY;
	if ((u = undo_kept(b))) undo_free(b->undo), b->undo = u;
	b->saved_seq = undo_seq(b->undo);
	b->changed = b->jerr = 0;
	b->journal = NULL;
	b->watch = -1;
	int j = 0, busy = 0;
	if (path) {
		Text *rt;
		unsigned rs;
		FileId rid;
		j = journal_open(path, &b->journal, &rt, &rs, &rid);
		busy = j < 0 && errno == EWOULDBLOCK;
		if (j == 1 && recover(b, rt, rs, &rid, n)) {
			journal_leave(b->journal);
			text_free(b->text);
			undo_free(b->undo);
			*b = was;
			free(name);
			goto oom;
		}
		/* a change between the load and the watch has no event: look once */
		if (!core_buf_watch(e, b, path) && file_watch_read(b->watch, path, &b->id) == 1 && !b->changed) {
			b->changed = 1;
			loop_timer(settle, e, 100);
		}
	}
	b->syn = path ? syntax_open(path, b->text) : NULL;
	/* 'concealcursor' "n": Davy's choice for Org, whose entities stay drawn
	   under the cursor as Emacs's org-pretty-entities shows them.  Set for
	   every buffer: only Org's grammar gives spans (oil sets its own) */
	b->concealcursor = "n";
	b->lsp = path ? lsp_open(path, b->text) : NULL;
	b->faces = b->lsp ? lsp_faces : NULL;   /* the server's semantic tokens over the grammar's */
	undo_hook(b->undo, undo_seen, b);
	if (!path) return 0;
	/* gitsigns attaches on BufRead */
	git_attach(b);
	if (j < 0) core_msg(e, "E303: Unable to open journal for \"%s\", recovery impossible%s", path,
	                    busy ? " (another editor has it open)" : "");
	else if (core_modified(b))
		core_msg(e, "\"%s\" recovered from the crash journal%s", path,
		         b->changed ? "; the file changed since (:w! overwrites it)" : "");
	/* vim.lsp.start()'s error, after the file's (FileType comes after
	   BufRead), on the one line we have; the journal's say more */
	else if (lsp_failed) core_msg(e, "%s", lsp_failed);
	/* readfile()'s message */
	else if (!id.exists) core_msg(e, "\"%s\" [New]", path);
	else core_msg(e, "\"%s\"%s%s %zuL, %zuB", path, noeol && n ? " [noeol]" : "", ff(b, noeol && n), n ? buf_lines(b) : 0, bytes);
	return 0;
oom:
	core_msg(e, "out of memory");
	return -1;
}

/* A new buffer on path (NULL: empty, no name), numbered after the last, its
   file read now or not.  NULL on error, msg set. */
static Buf *buf_make(Editor *e, const char *path, int load)
{
	Buf *b = calloc(1, sizeof *b), **p = &e->bufs;
	if (!b) { core_msg(e, "out of memory"); return NULL; }
	/* numbered before the load, which hands b to git by its number */
	b->nr = top_file_num + 1;
	b->watch = -1;
	if (load ? buf_load(e, b, path) : !(b->path = buf_name(path, &b->full))) { free(b); return NULL; }
	while (*p) p = &(*p)->next;
	top_file_num++;
	*p = b;
	wininfo_reset(b, e->win);
	return b;
}

static Buf *buf_new(Editor *e, const char *path) { return buf_make(e, path, 1); }

/* u_savecommon() keeps a-z, < and > as they were when a group opened, and
   u_undoredo() swaps them back in.  A group's marks by its number (m[26]
   and m[27] are < and >), kept only while one of them is set; mc: the
   extra cursors then (Buf.mc), as the extmark undo restores them.  join: the
   group joined lines (see core_mark_join), which u_save() saved as the
   lines around the joint.  A buffer's entries are newest first: a new
   group (the highest number) goes before the buffer's first entry, and an
   undo or redo near the current state stops early (review of PR 20, 8). */
typedef struct UndoMarks { Buf *b; unsigned long seq; Mark m[28]; int join; Str mc; struct UndoMarks *next; } UndoMarks;
static UndoMarks *umarks;
/* 'undolevels' keeps 1,000 groups (1,001 can be undone, measured in the
   second review of PR 20), so twice that many entries per buffer are kept:
   past that a new group drops the oldest (groups the tree has freed, as
   long as it frees the oldest numbers first: hypothesis).  The count is
   taken every 64th group, so a new group costs no walk of the list. */
enum { UMARKS_MAX = 2000, UMARKS_TRIM = 64 };

static void marks_snap(const Buf *b, Mark *m)
{
	memcpy(m, b->mark, 26 * sizeof *m);
	m[26] = b->mark[MARK_LT];
	m[27] = b->mark[MARK_GT];
}

/* where group seq's entry is or goes */
static UndoMarks **umarks_find(const Buf *b, unsigned long seq)
{
	UndoMarks **p = &umarks;
	while (*p && ((*p)->b != b || (*p)->seq > seq)) p = &(*p)->next;
	return p;
}

static UndoMarks *umarks_get(const Buf *b, unsigned long seq)
{
	UndoMarks *u = *umarks_find(b, seq);
	return u && u->b == b && u->seq == seq ? u : NULL;
}

static void umarks_free(UndoMarks *u) { str_free(&u->mc); free(u); }

/* the group's marks become m and its cursors mc (NULL: kept), and join is
   or-ed in: the entry is dropped when none holds anything; out of memory
   loses it, as an undo that cannot save them would */
static void umarks_put(Buf *b, unsigned long seq, const Mark *m, int join, const Str *mc)
{
	UndoMarks **p = umarks_find(b, seq), *u = *p;
	if (u && (u->b != b || u->seq != seq)) u = NULL;
	int any = join || (u && u->join) || (mc ? mc->n : u && u->mc.n);
	for (int i = 0; i < 28; i++) any |= m ? m[i].set : u && u->m[i].set;
	if (!any) {
		if (u) { *p = u->next; umarks_free(u); }
		return;
	}
	if (!u) {
		if (!(u = calloc(1, sizeof *u))) return;
		u->b = b; u->seq = seq; u->next = *p; *p = u;
	}
	if (m) memcpy(u->m, m, sizeof u->m);
	if (mc) u->mc.n = 0, str_add(&u->mc, mc->s, mc->n);
	u->join |= join;
}

/* past UMARKS_MAX entries of b, the oldest go (entries of b are newest
   first) */
static void umarks_trim(const Buf *b)
{
	int k = 0;
	for (UndoMarks **q = &umarks; *q;)
		if ((*q)->b == b && ++k > UMARKS_MAX) { UndoMarks *x = *q; *q = x->next; umarks_free(x); }
		else q = &(*q)->next;
}

/* core_mark_join() was called: the next edit of this buffer joins */
static Buf *join_next;

/* a group that undo_record() just opened (seq is undo_seq() before it)
   saves the marks m and cursors mc from before its change (u_savecommon()) */
static void umarks_new(Buf *b, unsigned long seq, const Mark *m, const Str *mc)
{
	if (undo_seq(b->undo) == seq) return;
	b->change_new = 1;
	umarks_put(b, undo_seq(b->undo), m, 0, mc);
	if (undo_seq(b->undo) % UMARKS_TRIM == 0) umarks_trim(b);
}

static void umarks_drop(const Buf *b)
{
	if (join_next == b) join_next = NULL;
	for (UndoMarks **p = &umarks; *p;)
		if ((*p)->b == b) { UndoMarks *u = *p; *p = u->next; umarks_free(u); }
		else p = &(*p)->next;
}

/* clrallmarks(): a buffer reused for another file has no marks; '< and '>
   stay, as there */
static void clrallmarks(Buf *b)
{
	for (int k = 0; k < MARK_N; k++)
		if (k != MARK_LT && k != MARK_GT) b->mark[k] = (Mark){ 0 };
	b->nchange = 0;
}

static void buf_unload(Buf *b)
{
	buf_unwatch(b);
	umarks_drop(b);
	journal_close(b->journal);   /* nothing to recover: :bd! and :q! drop the changes */
	syntax_free(b->syn);
	lsp_close(b->lsp);
	text_free(b->text);
	undo_free(b->undo);
	str_free(&b->mc);
	str_free(&b->mclast);
	free(b->path);
}

/* the file read again into an unloaded buffer (enter_buffer()'s
   open_buffer()); -1 msg set */
static int buf_open(Editor *e, Buf *b)
{
	char *path = b->path;
	if (buf_load(e, b, path)) return -1;
	free(path);
	return 0;
}

/* buflist_new() with BLN_LISTED: b goes back in the list */
static void buf_list(Editor *e, Buf *b)
{
	if (buf_listed(e, b)) return;
	buf_unlink(&unlisted, b);
	Buf **p = buf_slot(&e->bufs, b->nr);
	b->next = *p;
	*p = b;
}

Buf *core_buf_add(Editor *e, const char *path)
{
	Buf *b = core_buf_path(e, path);
	return b ? buf_list(e, b), b : buf_make(e, path, 0);
}

static void buf_free(Buf *b)
{
	wininfo_clear(b);
	buf_unload(b);
	free(b);
}

/* Folds (fold.h): foldmethod=expr in the filetypes my-nvim sets it for
   (its commit 695e3d7: vim.treesitter.foldexpr() for cpp, glsl, nix and
   verilog, the Markdown ftplugin's, nvim-orgmode's), each window's own
   (w_folds); every other window has none, as foldmethod=manual with no
   fold made, and takes no fold paths (hasAnyFolding()). */
static int fexpr(void *ctx, size_t l, int *start) { const Win *w = ctx; return syntax_foldexpr(w->buf->syn, l, start); }
/* the window's folds for its buffer, from the first line, closed as
   'foldlevel' says: 1 in Org (org_startup_folded 'content'), else 99 */
static void win_folds(Win *w, const Fold *f)
{
	static const char *const expr[] = { "cpp", "glsl", "nix", "verilog", "systemverilog", "markdown", "org" };
	const char *ft = w->buf->syn && w->buf->path ? syntax_filetype(w->buf->path, w->buf->text) : NULL;
	fold_free(w->fold);
	w->fold = NULL;
	w->frame->s.ftop = w->frame->s.fend = 0;
	if (f) {   /* w_foldinvalid: the levels again, the open and closed kept */
		size_t n = buf_lines(w->buf);
		if ((w->fold = fold_dup(f, w))) fold_update(w->fold, 0, n, n);
		return;
	}
	for (size_t i = 0; ft && i < sizeof expr / sizeof *expr; i++)
		if (!strcmp(ft, expr[i])) {
			size_t n = buf_lines(w->buf);
			if ((w->fold = fold_new(strcmp(ft, "org") ? 99 : 1, fexpr, win_tall, w))) fold_update(w->fold, 0, n, n);
			return;
		}
}

void core_folds(Editor *e, Buf *b, size_t r1, size_t r2)
{
	size_t n = buf_lines(b);
	FOR_ALL_TAB_WINDOWS(e, w) {   /* changed_common(): every tab page */
		WinState *s = &w->frame->s;
		if (w->buf != b || !w->fold) continue;
		size_t a = r1, z = r2;
		if (s->fend > s->ftop) {
			if (s->ftop < a) a = s->ftop;
			if (s->fend > z) z = s->fend;
		}
		if (z > n) z = n;
		if (a >= z) continue;
		s->ftop = a, s->fend = z;
		if (e->mode == MODE_INSERT) continue;
		s->ftop = s->fend = 0;
		fold_update(w->fold, a, z, n);
		win_invalidate(w);   /* changed_window_setting(): the view is looked at again */
	}
}

int core_parse(Editor *e, Buf *b, int (*stop)(void))
{
	size_t r1, r2;
	int r = syntax_update(b->syn, b->text, stop, &r1, &r2);
	if (r1 < r2) core_folds(e, b, r1, r2);
	return r;
}

int core_fold(Editor *e, int op, size_t line, long count)
{
	if (!e->win->fold) return -1;
	int r = fold_cmd(e->win->fold, op, line, count);
	if (r > 0) win_invalidate(e->win);   /* changed_window_setting() after DONE_ACTION */
	return r < 0 ? -1 : 0;
}

int core_open(Editor *e, const char *path)
{
	memset(e, 0, sizeof *e);
	top_file_num = 0;
	e->rows = 24; e->cols = 80;
	if (tab_first(e)) return -1;
	Win *w = calloc(1, sizeof *w);
	e->win = w;
	if (!w || !(e->buf = buf_new(e, path))) { free(w); e->win = NULL; return -1; }
	e->wins = w;
	w->buf = e->buf;
	w->conceal = 2;   /* Davy's 'conceallevel' */
	layout_init(e, w, 1);
	if (!e->layout) { core_msg(e, "out of memory"); return -1; }
	win_folds(w, NULL);
	/* readfile(): line 1's first non-blank (measured in tmux, 7 texts) */
	w->col = core_first_nonblank(e, 0);
	core_set_want(e);
	return 0;
}

void core_free(Editor *e)
{
	loop_timer(settle, e, -1);   /* e may be gone when it fires (a test's) */
	core_float(e, NULL, 0, 0, NULL);
	/* each unlinked before it is freed: its close may look buffers up
	   (the goals window's, lsp.c) */
	for (int k = 0; k < 2; k++)
		for (Buf **h = k ? &unlisted : &e->bufs, *b; (b = *h); ) { *h = b->next; buf_free(b); }
	tab_free_all(e);
	for (Win *w = e->wins, *nx; w; w = nx) { nx = w->next; fold_free(w->fold); free(w); }
	layout_free(e->layout);
	free(e->lb);
	memset(e, 0, sizeof *e);
}

/* ---- the last cursor per window (buflist_setfpos(), find_wininfo()) ---- */

/* buflist_setfpos(), options copied.  close_buffer() passes lnum 0 for
   a cursor on line 1, which leaves an entry's position as it was. */
void core_wininfo_set(Buf *b, Win *w, int close)
{
	WinInfo **p = &b->wi, *i;
	while (*p && (*p)->win != w) p = &(*p)->next;
	if ((i = *p)) *p = i->next;
	else if (!(i = calloc(1, sizeof *i))) return;   /* only a remembered position is lost */
	else close = 0;
	i->win = w;
	if (!close || w->line) { i->line = w->line; i->col = w->col; }
	i->wrap = w->wrap;
	i->changeidx = w->changeidx;
	fold_free(i->fold);
	i->fold = w->fold ? fold_dup(w->fold, w) : NULL;   /* cloneFoldGrowArray(); out of memory: the folds start over */
	i->next = b->wi;
	b->wi = i;
}

/* find_wininfo(): this window's entry, else the most recent; with opts
   only entries with options, or of a window that shows b (get_winopts()) */
static WinInfo *wininfo_find(Buf *b, Win *w, int opts)
{
	for (WinInfo *i = b->wi; i; i = i->next) if (i->win == w && (!opts || i->wrap >= 0)) return i;
	if (!opts) return b->wi;
	for (WinInfo *i = b->wi; i; i = i->next) if (i->wrap >= 0 || (i->win && i->win->buf == b)) return i;
	return NULL;
}

/* buf_reload(): b's text becomes its file's, the cursors kept on their
   lines (check_lnums()), b current for the edit as aucmd_prepbuf() makes
   it.  'undoreload' 10000: one undo step up to that many lines, past it
   none and the history gone (measured in nvim: undotree() empty).  The
   file's size, -1 if it cannot be read, -2 out of memory, -3 no file
   (follow only), b as it was. */
static long long buf_reload(Editor *e, Buf *b, int follow)
{
	char *data;
	size_t n, len = text_len(b->text), lines = buf_lines(b), at = 0;
	FileId id;
	if (file_load(b->path, &data, &n, &id)) return -1;
	if (follow && !id.exists) return -3;
	size_t bytes = n;
	int dos = file_eol(data, &n), noeol = n == 0 || data[n - 1] != '\n';
	char *d = noeol ? realloc(data, n + 1) : data;
	int r = -2;
	if (d) {
		data = d;
		if (noeol) data[n] = '\n';
		size_t nn = n + (size_t)noeol;
		unsigned fl = n ? 0 : CORE_EMPTY;
		/* autoread of a file that only grew, a log: its new end is appended
		   with no undo step, the history kept (Davy, 2026-12-18); :e! is
		   Neovim's, one step */
		at = follow && nn >= len && text_has(b->text, 0, data, len) ? len : 0;
		reloading = at ? 2 : 1;
		/* the current buffer's undo step keeps its cursor (u_savecommon()) */
		r = (b == e->buf ? edit(e, at, len - at, data + at, nn - at, fl) : edit_in(e, b, at, len - at, data + at, nn - at, fl)) ? -2 : 0;
		reloading = 0;
	}
	free(data);
	if (r) return r;
	mc_drop(b);
	undo_close(b->undo);
	if (lines > 10000 && !at) undo_drop(b);
	b->id = id;
	b->noeol = noeol;
	b->dos = dos;
	b->saved_seq = undo_seq(b->undo);
	/* as after a :w, which says so when it fails; not for a log only looked
	   at, which would be summed at each growth */
	if (b->saved_seq) undo_keep(b);
	b->changed = 0;                    /* the file as it is now */
	if (b->journal) journal_saved(b->journal);
	FOR_ALL_TAB_WINDOWS(e, v) if (v->buf == b) win_check_cursor(v);
	core_changed = 1;   /* drawn though no key came (the watch) */
	return (long long)bytes;
}

/* readfile() leaves the cursor on line 1's first non-blank (BL_FIX);
   do_ecmd() keeps that only when it moved from the emptied buffer's (1,0)
   and is off skipwhite()'s column: a line of two or more blanks
   (measured: "   " goes to 1,2; " ", "\t", "" and "  x" keep the line) */
static int line1_blank(Editor *e)
{
	size_t n, c = core_first_nonblank(e, 0);
	const unsigned char *s = core_line(e, 0, &n);
	return c > 0 && c < n && (s[c] == ' ' || s[c] == '\t');
}

/* How a buffer is entered: :b (set_curbuf()), :e (do_ecmd()), :new
   (do_ecmd() without oldwin), CTRL-^ (buflist_getfile()). */
enum { ENTER_B, ENTER_E, ENTER_NEW, ENTER_ALT };

/* enter_buffer(): show b in the current window, the cursor where this
   window (or else the last one) had it, the line in the middle.  -1 if
   an unloaded buffer cannot be read (msg set).  The cursor, measured in
   nvim --headless (51 probe runs): an entry never set (lnum 0) means
   line 1, column 0 for :b (buflist_getfpos()), the first non-blank for
   :e and CTRL-^ (do_ecmd() with newlnum 0); no entry at all (after :bd)
   means line 1, column 0, except the first non-blank for :e and, for
   CTRL-^ and :tabnew {file}, readfile()'s column on a line of blanks. */
static int enter_buffer(Editor *e, Buf *b, int how)
{
	Win *w = e->win;
	if (!b->text && buf_open(e, b)) return -1;
	if (how == ENTER_E || how == ENTER_ALT) buf_list(e, b);   /* BLN_LISTED */
	if (w->buf != b) {
		if (how != ENTER_NEW) core_wininfo_set(w->buf, w, 0);   /* buflist_altfpos() */
		w->alt = w->buf;
	}
	w->buf = e->buf = b;
	w->vc.ok = w->frame->s.sideok = 0;   /* w_valid = 0 */
	/* get_winopts(): wrap and the folds from the window that shows b now,
	   else as b was left; with neither, w_allbuf_opt: the window's own
	   :set value (a :bp in between does not change it: review of PR 20, 4)
	   and new folds */
	WinInfo *i = wininfo_find(b, w, 1);
	const Fold *f = NULL;
	if (i && i->win && i->win != w && i->win->buf == b) w->wrap = i->win->wrap, f = i->win->fold;
	else if (i && i->wrap >= 0) w->wrap = i->wrap, f = i->fold;
	else w->wrap = w->frame->s.allwrap;
	win_folds(w, f);
	if (i) w->changeidx = i->changeidx;
	i = wininfo_find(b, w, 0);
	w->line = w->col = 0;
	/* didset_window_options(): one of leftcol and skipcol goes, as for :set wrap */
	if (w->wrap) w->left = 0;
	else w->skipcol = 0;
	int pos = i && i->line != UNSET;
	if (pos) {
		w->line = i->line;
		w->col = i->col;       /* nostartofline */
	} else if (i ? how != ENTER_B : how == ENTER_E || (how != ENTER_B && line1_blank(e)))
		w->col = core_first_nonblank(e, 0);
	win_check_cursor(w);
	/* CTRL-^ (buflist_getfile()): a position from b's entry (this
	   window's, else the newest) reaches do_ecmd() as a line number, and
	   beginline(BL_SOL) with 'nostartofline' keeps curwin_init()'s
	   curswant 0; buflist_getfile() sets w_set_curswant only for a column
	   other than 0.  Without a position do_ecmd()'s beginline(BL_WHITE)
	   sets it, so the wanted column is the cursor's (measured, 1 run each: :e f1 then CTRL-^ onto
	   a tab, then j, lands on column 0; after :vnew, or after :bd, on the
	   tab's end) */
	if (how == ENTER_ALT && !w->col && pos) w->want = 0;
	else core_set_want(e);
	if (how != ENTER_B) { win_ecmd_topline(e, w); return 0; }
	w->top = 0;
	w->frame->s.topvalid = 0;          /* w_valid = 0, w_valid_cursor kept */
	w->frame->s.bv = 0;
	scroll_halfway(e, w, 0, 0);
	return 0;
}

int core_changed, core_changing, core_mc_replay;
int core_error;

/* setpcmark(): the cursor becomes the '' mark and joins the window's jump
   list (jumpoptions "clean", not "stack": nothing after the current entry
   is cut) */
void core_setpcmark(Editor *e)
{
	Win *w = e->win;
	w->pcmark = (Mark){ w->line, w->col, 1 };
	if (w->njump == JUMPLIST_SIZE) memmove(w->jump, w->jump + 1, (JUMPLIST_SIZE - 1) * sizeof w->jump[0]);
	else w->njump++;
	w->jump[w->njump - 1].buf = e->buf;
	w->jump[w->njump - 1].m = w->pcmark;
	w->jumpidx = w->njump;
}

/* mark_jumplist_forget_file() */
static void jump_forget(Win *w, const Buf *b)
{
	for (int i = w->njump - 1; i >= 0; i--)
		if (w->jump[i].buf == b) {
			if (w->jumpidx > i) w->jumpidx--;
			memmove(w->jump + i, w->jump + i + 1, (size_t)(--w->njump - i) * sizeof w->jump[0]);
		}
}

/* set_curbuf() (:b, :bn, :bp) and buflist_getfile() (CTRL-^) mark the
   jump; hidden is on: a buffer stays loaded when no window shows it */
static int buf_switch(Editor *e, Buf *b, int how)
{
	if (b == e->buf) return 0;
	core_setpcmark(e);
	return enter_buffer(e, b, how);
}

Buf *core_buf_path(Editor *e, const char *path)
{
	/* buflist_findname(): by full name, so "a" and its full path are one */
	char full[PATH_MAX];
	full_name(path, full);
	for (int k = 0; k < 2; k++)
		for (Buf *b = k ? unlisted : e->bufs; b; b = b->next)
			if (b->path && !strcmp(b->full, full)) return b;
	return NULL;
}

int core_buf_rename(Editor *e, Buf *b, const char *path)
{
	char *full, *name = core_buf_path(e, path) ? NULL : buf_name(path, &full);
	if (!name) return -1;
	const char *was = syntax_filetype(b->path, b->text), *ft = syntax_filetype(path, b->text);
	free(b->path);
	b->path = name;
	b->full = full;
	/* a copy, as a move to another file system makes, is another file; one that
	   changed keeps the old identity, so that the watch sees it.  One of the
	   same length cannot be told from a copy here: the caller looks first */
	FileId id;
	if (!b->changed && !file_id(path, &id) && id.size == b->id.size && (id.dev != b->id.dev || id.ino != b->id.ino)) b->id = id;
	/* the unsaved text is in the new journal before the old one goes; what
	   an earlier file of this name left in its journal is not this text */
	Journal *old = b->journal;
	Text *t = NULL;
	unsigned st;
	b->journal = NULL;
	if (journal_open(path, &b->journal, &t, &st, &id) == 1) journal_saved(b->journal);
	text_free(t);
	if (!b->journal || (core_modified(b) && journal_base(b->journal, b->text, jstate(b), &b->id))) b->jerr = 1;
	journal_close(old);
	buf_unwatch(b);
	core_buf_watch(e, b, path);
	lsp_close(b->lsp);
	b->lsp = lsp_open(path, b->text);
	b->faces = b->lsp ? lsp_faces : NULL;
	if (!was != !ft || (ft && strcmp(was, ft))) {
		syntax_free(b->syn);
		b->syn = syntax_open(path, b->text);
		FOR_ALL_TAB_WINDOWS(e, w) if (w->buf == b) win_folds(w, NULL);
	}
	git_attach(b);
	return 0;
}

/* changed_common(): a change at or before a window's cursor makes its
   view be looked at again; the windows on b (core_buf_fill changes a
   buffer no window may be current on) */
static void changed_lines(Buf *b, Editor *e, size_t L, size_t col, long xtra)
{
	FOR_ALL_TAB_WINDOWS(e, w) {
		if (w->buf != b) continue;
		WinState *ws = &w->frame->s;
		int bv = ws->bv;
		if (w->line > L || (w->line == L && w->col >= col)) win_invalidate(w);
		/* w_botline at or below the change: lines removed invalidate it,
		   else it is kept as an approximation (inserted lines push others
		   below it); measured, c_open_below */
		ws->bv = ws->bot < L ? bv : xtra < 0 ? 0 : bv & ~BOT_EXACT;
	}
}

/* beginline(BL_WHITE | BL_FIX): do_ecmd() puts the cursor on the first
   non-blank only in a buffer it loads now; a loaded buffer gets its last
   position, a reload keeps the cursor (nostartofline) */
static void beginline_white(Editor *e)
{
	e->win->col = core_first_nonblank(e, e->win->line);
	core_set_want(e);
}

/* buf_is_empty() */
static int buf_empty(const Buf *b)
{
	return text_len(b->text) == 1;
}

static int edit_file(Editor *e, const char *path, int force, int split);

/* curbuf_reusable(): an empty, unchanged buffer without a name that no other
   window shows, and not a tool's: Git's answer would land in the file */
static int reusable(Editor *e, const Buf *b)
{
	return !b->path && !b->nofile && core_buf_nwindows(e, b) <= 1 && buf_empty(b) && !core_modified(b);
}

typedef struct { Editor *e; int opened; } Crashed;

static void left(void *ctx, const char *path, int n)
{
	Crashed *c = ctx;
	Editor *e = c->e;
	Text *t;
	unsigned st;
	FileId id;
	if (path) {
		char name[PATH_MAX];
		if (core_edit_file(e, session_name(path, name), 0)) return;
	} else {
		/* a buffer of its own: the empty one here may have a journal and undo
		   history, and the start screen over it.  That one then goes */
		int nr = reusable(e, e->buf) ? e->buf->nr : 0;
		Buf *b = buf_new(e, NULL);
		if (!b) return;
		if (journal_nameless(JOURNAL_TEXT, n, &b->journal, &t, &st, &id) != 1) {
			core_buf_delete(e, b->nr, 1);
			core_msg(e, NOJOURNAL);
			return;
		}
		recover(b, t, st, &id, 0);
		if (enter_buffer(e, b, ENTER_E)) return;
		if (nr) core_buf_delete(e, nr, 0);
	}
	c->opened++;
}

int core_left(Editor *e, int open)
{
	Crashed c = { e, 0 };
	if (!open) {
		char was[sizeof e->msg];
		int k = journal_left(JOURNAL_TEXT, NULL, NULL);
		strcpy(was, e->msg);
		if (k) core_msg(e, "a crash left unsaved text: %d (SPC D s opens it)%s%s", k, *was ? "; " : "", was);   /* first, as a long file name fills the line */
		return k;
	}
	int n = journal_left(JOURNAL_TEXT, left, &c);
	if (c.opened == n) core_msg(e, n ? "%d recovered from the crash journal (SPC , lists them)" : "No unsaved text left by a crash", n);
	return n;
}

int core_edit_file(Editor *e, const char *path, int force) { return edit_file(e, path, force, 0); }

/* :new and :vnew: do_ecmd() after the split has no oldwin, so the new
   window keeps no position in the buffer it was split from */
int core_new(Editor *e, int vertical)
{
	return core_split(e, vertical, 0) ? -1 : edit_split(e, "");
}

int core_tool(Editor *e, int *nr)
{
	if (*nr && core_buf_find(e, *nr)) return core_buf_goto(e, *nr);
	if (core_edit_file(e, "", 0)) return -1;
	e->buf->nofile = e->buf->nomodifiable = e->buf->nonumber = 1;
	*nr = e->buf->nr;
	return 0;
}

int edit_split(Editor *e, const char *path) { return edit_file(e, path, 0, 1); }

/* split: the window was split for this command (no buflist_altfpos()) */
static int edit_file(Editor *e, const char *path, int force, int split)
{
	Buf *b = e->buf;
	Win *w = e->win;
	core_setpcmark(e);                      /* do_exedit(), empty_curbuf(), even when it fails */
	int same = path && *path && b->path && !strcmp(b->path, path);
	/* after a split (:tabnew {file}) do_ecmd() has ECMD_OLDBUF: its own
	   name is "nothing changes", the cursor on line 1's first non-blank
	   (measured against nvim 0.12, 3 runs) */
	if (split && same) {
		w->line = 0;
		w->col = core_first_nonblank(e, 0);
		core_set_want(e);
		win_ecmd_topline(e, w);
		return 0;
	}
	if (!path || same) {   /* :e, :e!, :e on its own name */
		if (!b->path) { core_msg(e, "E32: No file name"); return -1; }
		if (!force && core_modified(b)) {
			core_msg(e, "E37: No write since last change (add ! to override)");
			return -1;
		}
		/* the file manager's BufReadCmd: its directory listed again */
		if (!strncmp(b->path, "oil://", 6)) return b->saved_seq = undo_seq(b->undo), tools_oil(e, b->path + 6);
		long long bytes = buf_reload(e, b, 0);
		if (bytes == -2) core_msg(e, "out of memory");
		if (bytes == -1) core_msg(e, "\"%s\": cannot read", b->path);
		if (bytes < 0) return -1;
		if (line1_blank(e)) { w->line = 0; w->col = core_first_nonblank(e, 0); }
		core_set_want(e);
		win_ecmd_topline(e, w);
		core_msg(e, "\"%s\"%s %zuL, %lldB", b->path, ff(b, 0), b->flags & CORE_EMPTY ? 0 : buf_lines(b), bytes);
		return 0;
	}
	Buf *to = *path ? core_buf_path(e, path) : NULL, *prev_alt = w->alt;
	if (to == b) return 0;
	/* buflist_new() reuses such a buffer; the alternate becomes the buffer
	   itself unless there was one */
	if (!to && reusable(e, b)) {
		clrallmarks(b);
		if (*path) {
			umarks_drop(b);            /* by address: the copy below would keep them */
			Buf old = *b;
			if (buf_load(e, b, path)) return -1;
			b->wi = old.wi;
			wininfo_reset(b, w);
			buf_unload(&old);
			win_folds(w, NULL);
			w->line = w->col = w->top = w->skipcol = w->left = 0;
			w->vc.ok = w->frame->s.sideok = 0;   /* w_valid = 0: the cached column was the empty buffer's */
		} else journal_close(b->journal), b->journal = NULL;   /* or the file manager's list goes in it */
		w->alt = prev_alt ? prev_alt : b;
		beginline_white(e);
		win_ecmd_topline(e, w);
		return 0;
	}
	if (!to && !(to = buf_new(e, *path ? path : NULL))) return -1;
	return enter_buffer(e, to, split ? ENTER_NEW : ENTER_E);
}

/* CTRL-^: buflist_getfile() goes through do_ecmd(), so a position never
   set means the first non-blank */
int core_buf_alt(Editor *e)
{
	Buf *b = e->win->alt;
	if (!b) { core_msg(e, "E23: No alternate file"); return -1; }
	return buf_switch(e, b, ENTER_ALT);
}

int core_buf_goto(Editor *e, int nr)
{
	Buf *b = buf_find(e, nr);
	if (!b) { core_msg(e, "E86: Buffer %d does not exist", nr); return -1; }
	return buf_switch(e, b, ENTER_B);
}

int core_buf_enter(Editor *e, Buf *b) { return b == e->buf ? 0 : enter_buffer(e, b, ENTER_B); }

int core_buf_next(Editor *e, long n)
{
	Buf *b = e->buf;
	if (!buf_listed(e, b)) {
		/* do_buffer_ext(): from an unlisted buffer, :bn starts at the
		   first listed one after it, :bp at the last before it */
		Buf *p = *buf_slot(&e->bufs, b->nr), *q = NULL;
		for (Buf *x = e->bufs; x != p; x = x->next) q = x;
		b = n > 0 ? (p ? p : e->bufs) : (q ? q : buf_last(e));
		n += n > 0 ? -1 : 1;
	}
	for (long k = n < 0 ? -n : n; k > 0; k--) {
		if (n > 0) b = b->next ? b->next : e->bufs;
		else {                     /* the one before, wrapping to the last */
			Buf *p = e->bufs, *last = e->bufs;
			while (last->next) last = last->next;
			if (b == e->bufs) b = last;
			else { while (p->next != b) p = p->next; b = p; }
		}
	}
	return buf_switch(e, b, ENTER_B);
}

/* close_buffer() with DOBUF_DEL: unloaded and unlisted, the number and
   name kept, the positions gone (free_buffer_stuff()), the alternates
   that name it kept */
static void buf_unlist(Editor *e, Buf *b)
{
	buf_unwatch(b);
	syntax_free(b->syn);
	lsp_close(b->lsp);
	text_free(b->text);
	undo_free(b->undo);
	umarks_drop(b);
	str_free(&b->mc);
	str_free(&b->mclast);
	journal_close(b->journal);
	b->journal = NULL;
	b->syn = NULL;
	b->lsp = NULL;
	b->text = NULL;
	b->undo = NULL;
	wininfo_clear(b);
	if (!buf_listed(e, b)) return;
	buf_unlink(&e->bufs, b);
	Buf **p = buf_slot(&unlisted, b->nr);
	b->next = *p;
	*p = b;
}

/* do_buffer_ext() with DOBUF_DEL */
int core_buf_delete(Editor *e, int nr, int force)
{
	Buf *b = nr ? buf_find(e, nr) : e->buf;
	if (!b || !b->text) { core_msg(e, "E516: No buffers were deleted"); return -1; }
	if (!force && core_modified(b)) {
		core_msg(e, "E89: No write since last change for buffer %d (add ! to override)", b->nr);
		return -1;
	}
	/* no other listed buffer (b itself may be unlisted: :b goes to one
	   without listing it, measured) */
	if (b == e->buf && !(e->bufs == b ? b->next : e->bufs)) {
		/* empty_curbuf(): the other windows on b close, the current one gets
		   an empty buffer (unless b is one already) */
		for (Win *w = e->wins, *nx; w; w = nx) {
			nx = w->next;
			if (w->buf == b && w != e->win) win_close(e, w);
		}
		close_othertabs(e, b);
		if (core_edit_file(e, "", 1)) return -1;
		if (e->buf != b) buf_unlist(e, b);
		return 0;
	}
	/* the windows on b close while they are not the last (last_window():
	   the last of a tab page closes the tab page) */
	while (e->win->buf == b && (e->wins->next || e->tabs->next)) core_close(e, 0);
	if (e->win->buf != b) {
		jump_forget(e->win, b);
		for (Win *w = e->wins, *nx; w; w = nx) {
			nx = w->next;
			if (w->buf == b && e->wins->next) win_close(e, w);
		}
		close_othertabs(e, b);
		buf_unlist(e, b);
		return 0;
	}
	/* the last window shows b: do_buffer_ext() goes to the newest listed,
	   loaded buffer in the jump list, b's entries gone first, from the
	   current entry back (and round); else the next loaded buffer, then
	   the one before; else the first unloaded one seen */
	Win *w = e->win;
	Buf *to = NULL, *bp = NULL;
	jump_forget(w, b);
	if (w->njump) {
		if (w->jumpidx == w->njump) w->jumpidx = w->njump - 1;
		int i = w->jumpidx;
		do {
			Buf *x = w->jump[i].buf;
			if (x != b && buf_listed(e, x)) {
				if (x->text) { to = x; w->jumpidx = i; break; }
				if (!bp) bp = x;
			}
			if (--i < 0) i = w->njump - 1;
		} while (i != w->jumpidx);
	}
	if (!to) {
		/* below: the nearest under b, as b_prev walks */
		Buf *below = NULL, *below_bp = NULL;
		for (Buf *x = e->bufs; x; x = x->next)
			if (x->nr < b->nr) { if (x->text) below = x; else below_bp = x; }
			else if (x->nr > b->nr && !to) { if (x->text) to = x; else if (!bp) bp = x; }
		if (!to) to = below;
		if (!to) to = bp ? bp : below_bp;
		core_setpcmark(e);                  /* set_curbuf(), not found in the jump list */
	}
	if (enter_buffer(e, to, ENTER_B)) return -1;
	buf_unlist(e, b);
	return 0;
}

/* ---- editing ---- */

Mark *(*core_marks)(const Buf *b, size_t *i);

/* The marks kept in lists: b's change list, then every window's jump
   list entries in b, whatever the window shows.  Call with *i = 0 until
   it returns NULL. */
static Mark *list_mark(Editor *e, Buf *b, size_t *i)
{
	for (;;) {
		size_t k = (*i)++;
		if (k < (size_t)b->nchange) return &b->change[k];
		k -= (size_t)b->nchange;
		FOR_ALL_TAB_WINDOWS(e, w) {   /* every tab page's jump lists, as mark_adjust_internal() */
			if (k < (size_t)w->njump) {
				if (w->jump[k].buf == b) return &w->jump[k].m;
				goto next;
			}
			k -= (size_t)w->njump;
		}
		if (!core_marks) return NULL;
		size_t j = k;   /* then the other packages' (core.h), which move j past the ones they skip: *i with it */
		Mark *m = core_marks(b, &j);
		*i += j - k - 1;
		return m;
	next:;
	}
}

/* ONE_ADJUST (nodel 0: a deleted line unsets the mark) and
   ONE_ADJUST_NODEL (1: it goes to the first deleted line) */
static void mark_adjust1(Mark *m, int nodel, size_t l1, size_t l2, long amount, long after)
{
	if (!m->set) return;
	if (m->line >= l1 && m->line < l2) {
		if (amount != DEL) m->line += (size_t)amount;
		else if (nodel) m->line = l1;
		else m->set = 0;
	} else if (after && m->line >= l2) m->line += (size_t)after;
}

/* mark_adjust() for the other windows on b, every remembered cursor and the marks:
   lines [l1, l2) move by amount (DEL: deleted), lines from l2 on by after
   (an end past the range, so that an empty range at line 0 has one) */
static void adjust(Editor *e, Buf *b, size_t l1, size_t l2, long amount, long after)
{
	FOR_ALL_TAB_WINDOWS(e, w) {
		if (w->buf != b || w == e->win) continue;
		if (w->top >= l1 && w->top < l2) {
			if (amount == DEL) w->top = l1 ? l1 - 1 : 0;
			else if (w->top > l1) w->top += (size_t)amount;
		} else if (after && w->top >= l2) w->top += (size_t)after;
		if (w->line >= l1 && w->line < l2) {
			if (amount == DEL) { w->line = l1 ? l1 - 1 : 0; w->col = 0; }
			else w->line += (size_t)amount;
		} else if (after && w->line >= l2) w->line += (size_t)after;
	}
	for (WinInfo *i = b->wi; i; i = i->next) {
		if (i->line == UNSET) continue;
		if (i->line >= l1 && i->line < l2) {
			if (amount == DEL) { i->line = l1 ? l1 - 1 : 0; i->col = 0; }
			else i->line += (size_t)amount;
		} else if (after && i->line >= l2) i->line += (size_t)after;
	}
	/* a-z . ^ " ONE_ADJUST (" not at its initial 1,0); < > ONE_ADJUST_NODEL;
	   [ ] not at all */
	for (int k = 0; k < MARK_N; k++)
		if (k != MARK_LBRACKET && k != MARK_RBRACKET
		    && (k != MARK_QUOTE || b->mark[k].line || b->mark[k].col))
			mark_adjust1(&b->mark[k], k == MARK_LT || k == MARK_GT, l1, l2, amount, after);
	Mark *m;
	for (size_t i = 0; (m = list_mark(e, b, &i));) mark_adjust1(m, 1, l1, l2, amount, after);
	/* the current window's '' (ONE_ADJUST) */
	if (e->win->buf == b) mark_adjust1(&e->win->pcmark, 0, l1, l2, amount, after);
	/* foldMarkAdjust() for every window on b; rows waiting for Insert mode
	   to end now reach the last line */
	FOR_ALL_TAB_WINDOWS(e, w)   /* mark_adjust_internal() */
		if (w->buf == b && w->fold) {
			fold_adjust(w->fold, l1, l2, amount, after, e->mode == MODE_INSERT);
			WinState *s = &w->frame->s;
			if (s->fend > s->ftop) {
				if (l1 < s->ftop) s->ftop = l1;
				s->fend = (size_t)-1;
			}
		}
}

/* mark_col_adjust() with COL_ADJUST: marks at or after column mincol of
   line move by line_amount lines and col_amount columns */
static void col_adjust(Mark *m, size_t line, size_t mincol, long line_amount, long col_amount, int spaces_removed)
{
	if (!m->set || m->line != line || m->col < mincol) return;
	m->line = (size_t)((long)m->line + line_amount);
	if (col_amount < 0 && (long)m->col <= -col_amount) m->col = 0;
	else if ((long)m->col < spaces_removed) m->col = (size_t)(col_amount + spaces_removed);
	else m->col = (size_t)((long)m->col + col_amount);
}

void core_mark_join(Editor *e, size_t line, size_t mincol, long line_amount, long col_amount, int spaces_removed)
{
	if (!col_amount && !line_amount) return;
	Buf *b = e->buf;
	/* do_join() adjusts the marks before it deletes: the edit that joins
	   comes next, and its undo step is a join; open_line()'s split comes
	   after its edit and is none */
	if (line_amount < 0) join_next = b;
	/* a-z, ^, ., the change list, < >; not [ ] or " */
	for (int k = 0; k < MARK_N; k++)
		if (k < 26 || k == MARK_CARET || k == MARK_DOT || k == MARK_LT || k == MARK_GT)
			col_adjust(&b->mark[k], line, mincol, line_amount, col_amount, spaces_removed);
	Mark *m;
	for (size_t i = 0; (m = list_mark(e, b, &i));) col_adjust(m, line, mincol, line_amount, col_amount, spaces_removed);
	/* the cursor of the other windows on b */
	FOR_ALL_TAB_WINDOWS(e, w)
		if (w->buf == b && w != e->win) {
			Mark c = { w->line, w->col, 1 };
			col_adjust(&c, line, mincol, line_amount, col_amount, spaces_removed);
			w->line = c.line;
			w->col = c.col;
		}
}

/* changed_common(): `. and the change list's newest entry are where text
   changed last; a new entry only once an undo step began, away from
   the last one's line or 79 columns ('textwidth' 0) off it */
static void change_mark(Editor *e, Buf *b, Mark m)
{
	if (core_mc_replay) return;
	Mark *z = b->change + b->nchange - 1;
	b->mark[MARK_DOT] = m;
	if (!b->nchange || (b->change_new && (z->line != m.line || z->col + 79 < m.col || m.col + 79 < z->col))) {
		b->change_new = 0;
		int full = b->nchange == JUMPLIST_SIZE;
		if (full) memmove(b->change, b->change + 1, (JUMPLIST_SIZE - 1) * sizeof m);
		FOR_ALL_TAB_WINDOWS(e, w)   /* one at the end stays there */
			if (w->buf == b) w->changeidx += (w->changeidx == b->nchange) - (full && w->changeidx);
		b->nchange += !full;
	}
	b->change[b->nchange - 1] = m;
	e->win->changeidx = b->nchange;
}

void core_changed_lines(Editor *e, size_t L, size_t col, long xtra)
{
	changed_lines(e->buf, e, L, col, xtra);
	core_changing = 0;
	change_mark(e, e->buf, (Mark){ L, col, 1 });
}

static size_t newlines(const char *s, size_t n)
{
	size_t k = 0;
	for (size_t i = 0; i < n; i++) k += s[i] == '\n';
	return k;
}

/* The marks of an edit at pos that deleted d lines' newlines and inserted
   i: whole lines when it starts and ends at line starts (del_lines(),
   appended_lines_mark()), else lines joined to or split from line L. */
static void nodel_join(Mark *m, size_t L, size_t d, size_t col)
{
	if (m->set && m->line > L && m->line < L + d) { m->line = L; m->col += col; }
}

static void adjust_edit(Editor *e, size_t L, size_t col, int at_start, int whole_del, int whole_ins, size_t d, size_t i)
{
	if (reloading) return;
	if (d) {
		if (whole_del) adjust(e, e->buf, L, L + d, DEL, -(long)d);
		else {
			/* op_delete(): del_lines() of the lines between moves the
			   ONE_ADJUST_NODEL marks on them to the last line, which
			   do_join() then joins to L after its first col bytes */
			Buf *b = e->buf;
			nodel_join(&b->mark[MARK_LT], L, d, col);
			nodel_join(&b->mark[MARK_GT], L, d, col);
			Mark *m;
			for (size_t i = 0; (m = list_mark(e, b, &i));) nodel_join(m, L, d, col);
			adjust(e, b, L + 1, L + d + 1, DEL, -(long)d);
		}
	}
	if (i) adjust(e, e->buf, at_start && whole_ins ? L : L + 1, (size_t)-1, (long)i, 0);
}

/* Neovim's undo_allowed(), which every change asks (u_savecommon()) and
   undo and redo too (u_doit()); :e reloads it all the same */
int core_modifiable(Editor *e)
{
	if (!e->buf->nomodifiable || reloading) return 1;
	core_msg(e, "E21: Cannot make changes, 'modifiable' is off");
	return 0;
}

static int putting;   /* core_put(): what it puts is no whole lines */

static int edit(Editor *e, size_t pos, size_t ndel, const char *ins, size_t nins, unsigned after)
{
	Buf *b = e->buf;
	/* nothing changes, so nothing is recorded: x on an empty line and dd
	   in an empty buffer leave the buffer unmodified, as in Neovim */
	if (!ndel && !nins && after == b->flags) return 0;
	if (!core_modifiable(e)) return -1;
	char *del = malloc(ndel ? ndel : 1);
	UndoCursor c = { e->win->line, e->win->col, b->flags };
	/* the state after: an empty file saves empty until it gets a line of
	   text (Vim) */
	unsigned js = after | (b->noeol && b->id.size ? J_NOEOL : 0) | (b->dos ? J_DOS : 0);
	Mark snap[28];
	marks_snap(b, snap);
	const Str *mcs = mc_snap(b);
	unsigned long seq = undo_seq(b->undo);
	int r = -1;
	size_t L = text_line_of(b->text, pos);
	int at_start = pos == text_line_start(b->text, L);
	based(b);
	/* all that needs memory first, the new bytes after the old: a failure
	   only takes them out again, and no follower has heard of the edit
	   (NoMemory.tla) */
	if (del && text_read(b->text, pos, del, ndel) == ndel && !text_insert(b->text, pos + ndel, ins, nins)) {
		/* buf_reload's growth: no undo step */
		if (reloading != 2 && undo_record(b->undo, pos, del, ndel, ins, nins, c, after)) text_delete(b->text, pos + ndel, nins);
		else {
			r = 0;
			jnext = js;
			undo_seen(b, b->text, pos, ndel, ins, nins);
			jnext = (unsigned)-1;
			text_delete(b->text, pos, ndel);
			if (reloading != 2) {
				umarks_new(b, seq, snap, mcs);
				if (join_next == b) umarks_put(b, undo_seq(b->undo), NULL, 1, NULL);
			}
		}
	}
	e->win->vc.ok = 0;
	if (!r) changed_lines(b, e, L, pos - text_line_start(b->text, L), (long)newlines(ins, nins) - (long)newlines(del, ndel));
	/* a join (do_join(), and op_delete()'s over lines) updates the line
	   it keeps before its other lines go: changed_lines() precedes
	   del_lines() there */
	/* whole lines go as del_lines(), unless keys said it joins: a charwise
	   delete from a line's start to one's end is op_delete()'s truncate,
	   del_lines() between and do_join() all the same */
	int whole = !r && at_start && ndel && del[ndel - 1] == '\n' && join_next != b;
	if (!r && newlines(del, ndel) && !whole) core_folds(e, b, L, L + 1);
	if (!r) adjust_edit(e, L, pos - text_line_start(b->text, L), at_start, whole, !putting && nins && ins[nins - 1] == '\n',
	                    newlines(del, ndel), newlines(ins, nins));
	if (!r && !reloading && !core_changing) {
		size_t c = pos - text_line_start(b->text, L);
		int join = newlines(del, ndel) && !whole;   /* do_join(): where the line it keeps ended, then del_lines() of the next */
		change_mark(e, b, (Mark){ L, c + (join && nins ? (size_t)((char *)memchr(del, '\n', ndel) - del) : 0), 1 });
		if (join) change_mark(e, b, (Mark){ L + 1, 0, 1 });
	}
	/* changed_common()'s foldUpdate(): at once, with the foldexpr the edit
	   left (new rows -1), not only after the parse */
	if (!r) core_folds(e, b, L, L + newlines(ins, nins) + 1);
	free(del);
	if (r) core_msg(e, "out of memory");
	else {
		b->flags = after;
		b->noeol = !!(js & J_NOEOL);
		jdone(e, b, js);   /* the state is in the record already */
	}
	join_next = NULL;
	return r;
}

int core_u_save(Editor *e, size_t line)
{
	if (!core_modifiable(e)) return -1;
	Buf *b = e->buf;
	Mark snap[28];
	marks_snap(b, snap);
	unsigned long seq = undo_seq(b->undo);
	UndoCursor c = { e->win->line, e->win->col, b->flags };
	if (!undo_record(b->undo, core_line_start(e, line), "", 0, "", 0, c, b->flags)) umarks_new(b, seq, snap, &b->mc);
	return 0;
}

int core_edit(Editor *e, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	return edit(e, pos, ndel, ins, nins, 0);
}

int core_put(Editor *e, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	putting = 1;
	int r = edit(e, pos, ndel, ins, nins, 0);
	putting = 0;
	return r;
}

int core_delete_lines(Editor *e, size_t a, size_t z)
{
	size_t n = core_lines(e);
	if (a == 0 && z >= n) {
		/* the text goes but the empty line stays: as for Neovim's
		   ml_delete() of every line, the marks see all n deleted */
		if (edit(e, 0, core_line_start(e, n) - 1, "", 0, CORE_EMPTY)) return -1;
		adjust(e, e->buf, 0, n, DEL, -(long)n);
		return 0;
	}
	return edit(e, core_line_start(e, a), core_line_start(e, z) - core_line_start(e, a), "", 0, 0);
}

/* Neovim's cursor after undo and redo (undo.c, u_undoredo): back where the
   change started if that is inside or next to the changed lines, else the
   first changed line at its first non-blank. */
int core_undo(Editor *e, int redo)
{
	UndoWhere w;
	Win *win = e->win;
	Buf *b = e->buf;
	size_t before = core_lines(e), c = win->line;
	Mark namedm[28];
	marks_snap(b, namedm);
	const Str *mcnow = mc_snap(b);
	unsigned js = jstate(b);
	if (!core_modifiable(e)) return -1;
	unsigned long seq = undo_seq(b->undo);             /* the group undone */
	based(b);
	int r = (redo > 1 ? undo_step : redo ? undo_redo : undo_undo)(b->undo, b->text, &w);
	if (undo_seq(b->undo) > seq) seq = undo_seq(b->undo);   /* the group redone */
	if (r <= 0) {
		if (r || redo < 2) core_msg(e, r ? "out of memory" : redo ? "Already at newest change" : "Already at oldest change");
		emptied(b);   /* based() may have written it */
		return -1;
	}
	/* u_undoredo(): a step that does something marks the jump before it
	   changes anything; the adjust below moves the entry */
	core_setpcmark(e);
	size_t n = core_lines(e);
	size_t first = text_line_of(e->buf->text, w.lo), last;
	FOR_ALL_TAB_WINDOWS(e, v) if (v->buf == e->buf) win_invalidate(v);
	/* an empty buffer's state, but a log's end appended since with no undo
	   step (buf_reload) is not empty (review of PR 275) */
	e->buf->flags = text_len(b->text) == 1 ? w.flags : w.flags & ~(unsigned)CORE_EMPTY;
	int at_start = w.lo == core_line_start(e, first);
	UndoMarks *u = umarks_get(b, seq);
	/* whole lines removed: none left.  Only if the line count dropped (an
	   insert at a line start undone leaves lo == hi there too, but u_save()
	   saved the line), and not for a join, which u_save() saved with the
	   line it became (an empty line joined to an empty line removes the
	   same "\n" as dd) */
	if (w.hi == w.lo && at_start && n < before && !(u && u->join)) last = first - 1;
	else last = text_line_of(e->buf->text, w.hi > w.lo ? w.hi - 1 : w.lo);
	/* the other windows: the step replaced lines first.. by last - first + 1 */
	size_t kept = before - (n - (last + 1 - first));   /* lines the step replaced */
	if (n != before) adjust(e, e->buf, first, first + kept, DEL, (long)n - (long)before);
	/* no fold update until the parse, unlike edit(): measured against
	   nvim's tree-sitter folds, one here re-closes folds that "dd u"
	   leaves open (2 of 4 cases, 1 run each) */
	/* the marks the group saved come back, and it saves the ones before */
	Mark saved[28] = { 0 };
	if (u) memcpy(saved, u->m, sizeof saved);
	for (int i = 0; i < 26; i++) {
		if (saved[i].set) b->mark[i] = saved[i];
		saved[i] = namedm[i];
	}
	if (saved[26].set) {
		b->mark[MARK_LT] = saved[26];
		b->mark[MARK_GT] = saved[27];
		saved[26] = namedm[26];
		saved[27] = namedm[27];
	}
	/* and the cursors it finds; the group keeps them as they were before */
	MCursor *a = (MCursor *)b->mc.s, *s = u ? (MCursor *)u->mc.s : NULL;
	for (size_t i = 0; s && i < b->mc.n / sizeof *a; i++)
		for (size_t k = 0; k < u->mc.n / sizeof *s; k++) if (s[k].id == a[i].id) a[i].at = s[k].at;
	/* back in place order, as extmark undo's marktree_move() puts them
	   (two at one place keep their order: hypothesis, marktree_move()
	   puts the moved one first) */
	for (size_t i = 1; i < b->mc.n / sizeof *a; i++)
		for (size_t j = i; j && a[j - 1].at > a[j].at; j--) { MCursor t = a[j]; a[j] = a[j - 1], a[j - 1] = t; }
	umarks_put(b, seq, saved, 0, mcnow);
	/* '[ and '] around the changed lines (u_undoredo()) */
	size_t newsize = last + 1 - first, top = first < n ? first : n - 1;
	size_t end = newsize ? first + newsize - 1 : first;
	b->mark[MARK_LBRACKET] = (Mark){ top, 0, 1 };
	b->mark[MARK_RBRACKET] = (Mark){ end < n ? end : n - 1, 0, 1 };
	size_t l = w.cur.line + 1 >= first && w.cur.line <= last + 1 ? w.cur.line : first;
	if (l >= n) l = n - 1;                          /* check_cursor_lnum() */
	if (w.cur.line + 1 == l && l > 0) l--;          /* "o": back where it started */
	win->line = l;
	/* else beginline(BL_SOL | BL_FIX), which with 'nostartofline' is
	   coladvance(curswant): the column wanted before the command, since
	   curswant is recomputed only once the whole count is done */
	win->col = w.cur.line == l ? w.cur.col : core_col_at(e, l, win->want, 0);
	core_clamp(e);
	core_msg(e, "");
	jdone(e, b, js);
	/* an undone insert that joined lines began with u_save_cursor() of its own
	   line: u_undoredo() tells changed_lines() of each entry, that one last */
	change_mark(e, b, (Mark){ undo_seq(b->undo) == seq ? first : text_line_of(b->text, undo_at), 0, 1 });
	/* u_undoredo() deletes the old lines, check_cursor_lnum(), inserts the
	   new ones, then changed_lines(): that invalidates the cached cursor
	   column only if the clamped cursor is at or below the first changed
	   line, which fails when the old lines ran to the end of the buffer */
	if (c >= before - kept) c = before - kept ? before - kept - 1 : 0;
	if (c >= first) win->vc.ok = 0;
	return c >= first;
}

int core_modified(const Buf *b) { return b->undo && !b->nofile && undo_seq(b->undo) != b->saved_seq; }

/* core_write; 1: written, and the message says where another program's version is kept */
static int save(Editor *e, Buf *b, int force)
{
	char kept[4096] = "";
	if (!b->path) { core_msg(e, "E32: No file name"); return -1; }
	/* oil's BufWriteCmd: the file manager's buffer writes its actions */
	if (!strncmp(b->path, "oil://", 6)) return tools_write(e, b);
	/* aucmd_prepbuf(): b current for the formatter, in its window if it has one */
	Buf *ob = e->buf;
	Win *ow = e->win, w = *ow, *bw = e->wins;
	if (b != ob) {
		while (bw && bw->buf != b) bw = bw->next;
		w.buf = b, w.line = w.col = 0;
		e->buf = b, e->win = bw ? bw : &w;
	}
	char said[sizeof e->msg], wrote[sizeof e->msg];
	*e->msg = 0;
	keys_write_pre(e);
	strcpy(said, e->msg);
	e->buf = ob, e->win = ow;
	/* an empty buffer (ML_EMPTY) writes no bytes, not one empty line */
	size_t n = b->flags & CORE_EMPTY ? 0 : text_len(b->text) - (b->noeol ? 1 : 0);
	int r = file_save(b->path, b->text, n, b->dos, &b->id, force, kept, sizeof kept);
	if (r == SAVE_CHANGED) {
		core_msg(e, "E13: \"%s\" changed on disk since it was read (add ! to override)", b->path);
		return -1;
	}
	/* a failed fsync is a failed write (E667), here also the directory's,
	   which Neovim never syncs: still modified, and the journal kept.  The
	   file has this text already, so undo gives no saved one either */
	if (r == SAVE_UNSYNCED) {
		b->saved_seq = (unsigned long)-1;
		b->changed = 0;
		core_msg(e, "E667: Fsync failed: the directory of \"%s\": %s%s%s", b->path, strerror(errno), *kept ? "; another program's version is in " : "", kept);
		return -1;
	}
	if (r != SAVE_OK && r != SAVE_KEPT) {
		core_msg(e, "E212: Can't open file for writing: %s", b->path);
		return -1;
	}
	b->saved_seq = undo_seq(b->undo);
	if (undo_keep(b) && !*said) strcpy(said, "E828: Cannot open undo file for writing");
	b->changed = 0;
	if (b->journal) journal_saved(b->journal);
	if (r == SAVE_OK) core_msg(e, "\"%s\"%s %zuL, %zuB written", b->path, ff(b, 0), n ? buf_lines(b) : 0, (size_t)b->id.size);
	else core_msg(e, "written, but another program replaced the file first; its version is in %s", kept);
	/* what the formatter said (it failed, or left statements as written),
	   which the message would hide (SaveText.tla) */
	if (*said) core_msg(e, "%s; %s", said, strcpy(wrote, e->msg));
	/* BufWritePost, after the message as in Neovim */
	kitten_written(e, b);
	lsp_saved(b->lsp);
	tools_written(e, b);
	return r == SAVE_KEPT;
}

int core_write(Editor *e, Buf *b, int force) { return save(e, b, force) < 0 ? -1 : 0; }

/* do_wqall(): one that fails does not stop the others.  The first that
   failed, or kept another program's version, is the message; several are
   all in a float (SaveAll.tla's Told).  The file manager's go last: they
   ask first, all at once. */
void core_write_all(Editor *e, int force)
{
	Str err = { 0 };
	int n = 0;
	Buf *oil = NULL;
	for (int k = 0; k < 2; k++)
		for (Buf *b = k ? unlisted : e->bufs; b; b = b->next) {
			if (!core_modified(b)) continue;
			if (b->path && !strncmp(b->path, "oil://", 6)) oil = b;
			else if (save(e, b, force)) {
				if (!b->path) core_msg(e, "E141: No file name for buffer %d", b->nr);
				n += !str_addf(&err, "%s\n", e->msg);
			}
		}
	if (oil) core_write(e, oil, force);
	if (n) core_msg(e, "%.*s", (int)strcspn(err.s, "\n"), err.s);
	if (n > 1) core_float(e, err.s, err.n - 1, 0, NULL);
	str_free(&err);
}

/* 'autoread' (Davy, 2026-12-04): a buffer whose file changed and that has
   no changes is read again (buf_check_timestamp()); one with changes, or
   whose file cannot be read, is warned at its next edit (W11), once */
static long long busy;   /* when the first change settle has not read came */

static void settle(void *e)
{
	busy = 0;
	for (Buf *b = ((Editor *)e)->bufs; b; b = b->next)
		if (b->changed && b->text && b->path && !core_modified(b)) {
			if (!strncmp(b->path, "oil://", 6)) { tools_watch(e, b->watch); continue; }
			/* a deleted file: its text stays, perhaps the last copy (Neovim's
			   buf_check_timestamp()), and a plain :w makes it again; one made
			   in its place later is a change again, and read */
			if (buf_reload(e, b, 1) != -3) continue;
			b->id = (FileId){ 0 };
			b->changed = 0;
			core_msg(e, "E211: File \"%s\" no longer available", b->path);
			core_changed = 1;
		}
}

void core_watch(Editor *e, int fd)
{
	for (Buf *b = e->bufs; b; b = b->next)
		if (b->text && b->path && b->watch == fd && file_watch_read(fd, b->path, &b->id) == 1) {
			if (!b->changed) b->changed = 1;
			/* read once the writer is done: O_TRUNC has an event of its own
			   before the data's, so wait until the file is quiet for 100 ms, a
			   writer's steps being closer than that (hypothesis: FileReload.tla's
			   "slow" variant is a writer that pauses longer; review of PR 239);
			   but a file that keeps changing, a log, is read at least once a
			   second (Davy, 2026-12-12) */
			long long now = loop_now(), ms = ((busy ? busy : (busy = now)) + 1000000000 - now) / 1000000;
			loop_timer(settle, e, ms < 0 ? 0 : ms < 100 ? (int)ms : 100);
		}
	tools_watch(e, fd);
}

void core_msg(Editor *e, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(e->msg, sizeof e->msg, fmt, ap);
	va_end(ap);
	core_error |= e->msg[0] == 'E' && e->msg[1] >= '0' && e->msg[1] <= '9';
}

/* ---- columns ---- */

size_t core_vcol(Editor *e, size_t l, size_t col)
{
	size_t n, v = 0;
	const unsigned char *s = core_line(e, l, &n);
	/* a byte inside a cluster counts from the cluster's start (getvcol(),
	   measured by package 5) */
	for (size_t i = v = plain(s, n < col ? n : col), k; i < n && i + (k = uni_glen(s, n, i)) <= col; i += k) v += (size_t)core_cellw(e->win, s, n, i, v);
	return v;
}

size_t core_col_at(Editor *e, size_t l, size_t want, int past_end)
{
	size_t n, v, i, last = 0;
	const unsigned char *s = core_line(e, l, &n);
	i = v = plain(s, want < n ? want : n);
	while (i < n) {
		size_t w = (size_t)core_cellw(e->win, s, n, i, v);
		if (want != WANT_EOL && v + w > want) return i;
		v += w;
		last = i;
		i += uni_glen(s, n, i);
	}
	return past_end ? n : last;
}

size_t core_first_nonblank(Editor *e, size_t l)
{
	size_t n, i = 0;
	const unsigned char *s = core_line(e, l, &n);
	while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
	if (i == n && i > 0 && e->mode != MODE_INSERT) i = uni_gprev(s, n, n);
	return i;
}

void core_clamp(Editor *e)
{
	Win *w = e->win;
	size_t n = core_lines(e), len;
	if (w->line >= n) w->line = n - 1;
	const unsigned char *s = core_line(e, w->line, &len);
	if (e->mode == MODE_INSERT) { if (w->col > len) w->col = len; return; }
	if (w->col >= len) w->col = len ? uni_gprev(s, len, len) : 0;
	else {
		/* a column restored by undo may fall inside a character: back to
		   its first byte, as check_cursor_col() does with mb_adjust_cursor() */
		size_t p = plain(s, w->col);
		for (size_t k; p + (k = uni_glen(s, len, p)) <= w->col; p += k) {}
		w->col = p;
	}
}

void core_goto(Editor *e, size_t line, size_t col)
{
	e->win->line = line;
	e->win->col = col;
	core_clamp(e);
	core_set_want(e);
	core_update(e);
}

void core_set_want(Editor *e)
{
	Win *w = e->win;
	/* in a closed fold w_virtcol is curs_columns()'s first column, which
	   the redraw before the next key leaves for update_curswant() */
	size_t a, z;
	if (w->fold && fold_closed(w->fold, w->line, &a, &z)) { w->want = w->left; return; }
	/* w_virtcol kept while VALID_VIRTCOL holds (see core.h) */
	if (w->vc.ok & 1 && w->vc.line == w->line && w->vc.col == w->col && w->vc.mode == e->mode) {
		w->want = w->vc.v;
		return;
	}
	/* update_curswant(): w_virtcol, a tab's last cell outside Insert mode;
	   the keys give Visual mode's first cell themselves (validate_virtcol()),
	   while ks still holds the previous key's Visual mode */
	size_t s;
	w->want = win_vcols(w, w->line, w->col, &s, &w->want) && e->mode != MODE_INSERT ? w->want : s;
	w->vc.line = w->line; w->vc.col = w->col; w->vc.v = w->want;
	w->vc.mode = e->mode; w->vc.ok = 3;
}

/* :set wrap / nowrap: did_set_wrap() drops one of leftcol and skipcol;
   check_redraw_for() calls changed_window_setting() even when the value
   stays (measured: nowrap on a nowrap window recentres); setting a window
   option sets w_set_curswant unless after $ (option.c; measured) */
void core_set_wrap(Editor *e, int on)
{
	Win *w = e->win;
	w->wrap = w->frame->s.allwrap = on;
	if (on) w->left = 0;
	else w->skipcol = 0;
	win_invalidate(w);
	if (w->want != WANT_EOL) core_set_want(e);
}

int win_vcols(const Win *w, size_t l, size_t col, size_t *start, size_t *end)
{
	LineIt it;
	const unsigned char *s;
	size_t v = 0, i = 0, k, cw = 1;
	lit_init(&it, w->buf, l);
	for (;;) {
		k = lit_plain(&it, col - i);
		i += k;
		v += k;
		if (!(k = lit_next(&it, &s))) break;
		cw = (size_t)core_cellw(w, s, k, 0, v);
		if (i + k > col) break;   /* the character col is in: another window's cursor can sit inside one (getvcol()) */
		v += cw;
		i += k;
	}
	if (!k) cw = 1;                /* past the end: one cell */
	/* getvcol(): a double-width character after its '>' cell starts one
	   later (head) */
	*start = v + (k && cw == 3 && *s != '\t');
	*end = v + cw - 1;
	return k && *s == '\t';
}

size_t win_vcol(Editor *e, Win *w, size_t *start, size_t *end)
{
	size_t s, x;
	int tab = win_vcols(w, w->line, w->col, &s, &x);
	if (start) *start = s;
	if (end) *end = x;
	/* in normal mode the cursor shows on the last cell of a tab, but on
	   its first in Visual mode at or before VIsual ('selection' inclusive);
	   another window keeps the w_virtcol it validated before (measured: its
	   ruler stays "1,1-8" after v and :redraw!, 3 runs) */
	int first = w == e->win && e->ks.visual && (w->line < e->ks.vline || (w->line == e->ks.vline && w->col <= e->ks.vcol));
	return tab && e->mode != MODE_INSERT && !first ? x : s;
}
