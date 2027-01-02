/* The core.h clauses the screen traces cannot see (review of PR 20, 9):
   the return values that end a macro, the quit check, the command line's
   row and cursor, the selected popup item.  The beeps are Neovim's,
   measured with a macro "<key>Ax<Esc>" run by feedkeys on a 100-line
   buffer, 24 x 80, the cursor line centred first (1 run each): CTRL-D on
   the last line, CTRL-U and CTRL-B on the first, gj on the last and gk on
   the first beep; from line 50 none does. */
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "syntax.h"
#include "grid.h"
#include "text.h"
#include "../src/core/core_int.h"

static size_t r1, r2;   /* syntax_update's changed fold rows, unused here */

static char path[] = "/tmp/core_contractXXXXXX", state[] = "/tmp/core_stateXXXXXX";

static void at(Editor *e, size_t l)
{
	core_goto(e, l, 0);
	core_scroll_cursor(e, 'z');
	core_update(e);
}

/* Buf.faces: a face by the parity of each byte's offset */
static void parity(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	(void)b;
	for (size_t i = a; i < z; i++) f[i - a] = i % 2 ? FACE_STRING : FACE_NUMBER;
}

/* Buf.bgs: all of the first line, its line break too, and the second's first byte */
static void first(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	size_t l = text_line_start(b->text, 1);
	for (size_t i = a; i < z; i++) f[i - a] = i < l ? FACE_DIFF_ADD_BG : i == l ? FACE_DIFF_ADD_WORD : 0;
}

int main(void)
{
	static Editor e;
	static Grid g;
	CHECK(mkstemp(path) >= 0 && mkdtemp(state) && !setenv("XDG_STATE_HOME", state, 1));
	FILE *f = fopen(path, "w");
	CHECK(f);
	for (int i = 1; i <= 100; i++) fprintf(f, "%d\n", i);
	CHECK(!fclose(f));
	CHECK(!core_open(&e, path) && !grid_resize(&g, 24, 80));
	core_update(&e);
	/* a buffer without a grammar draws its Buf.faces (the LSP goals and
	   the SQL results buffers): line 10 starts at offset 18 */
	CHECK(!e.buf->syn);
	e.buf->faces = parity;
	core_draw(&e, NULL, &g);
	const Cell *t = &g.c[9 * g.cols];
	while (t->face == FACE_LINE_NR) t++;   /* past 'number' */
	CHECK(t[0].ch[0] == '1' && t[0].face == FACE_NUMBER && t[1].ch[0] == '0' && t[1].face == FACE_STRING);
	e.buf->faces = NULL;
	/* core_goto past the end: the last line's last character, wanted there */
	core_goto(&e, 1000, 1000);
	CHECK(e.win->line == 99 && e.win->col == 2 && e.win->want == 2);
	/* 'nomodifiable': changes, undo and redo refuse with E21; :e! still loads */
	core_goto(&e, 0, 0);
	for (const char *s = "Aj\x1bu"; *s; s++) keys_feed(&e, *s, 0);
	CHECK(!core_edit(&e, 0, 1, "x", 1) && core_undo(&e, 0) > 0);
	e.buf->nomodifiable = 1;
	keys_feed(&e, '.', 0);   /* E21 at its A: the j after it is no motion (emsg() flushes the stuffed keys too) */
	CHECK(e.win->line == 0 && strstr(e.msg, "E21"));
	CHECK(core_edit(&e, 0, 1, "y", 1) == -1 && strstr(e.msg, "E21") && core_undo(&e, 1) == -1);
	/* :s too, before it counts the lines its \r would add; its n flag changes nothing */
	for (const char *s = ":$s/$/\\r/\r"; *s; s++) keys_feed(&e, *s, 0);
	CHECK(e.win->line == 0 && strstr(e.msg, "E21"));
	for (const char *s = ":s/1/x/gn\r"; *s; s++) keys_feed(&e, *s, 0);
	CHECK(strstr(e.msg, "match"));
	char c0;
	CHECK(text_read(e.buf->text, 0, &c0, 1) == 1 && c0 == '1' && !core_edit_file(&e, NULL, 1));
	e.buf->nomodifiable = 0;

	/* scrolling and gj/gk: 0 moved, -1 a beep */
	struct { size_t from; int r[6]; } want[] = {   /* CTRL-D, CTRL-U, CTRL-F, CTRL-B, gj, gk */
		{ 0, { 0, -1, 0, -1, 0, -1 } }, { 49, { 0, 0, 0, 0, 0, 0 } }, { 99, { -1, 0, 0, 0, -1, 0 } },
	};
	for (int i = 0; i < 3; i++) {
		at(&e, want[i].from); CHECK(core_scroll_half(&e, 1, 0) == want[i].r[0]);
		at(&e, want[i].from); CHECK(core_scroll_half(&e, -1, 0) == want[i].r[1]);
		at(&e, want[i].from); CHECK(core_scroll_page(&e, 1, 1) == want[i].r[2]);
		at(&e, want[i].from); CHECK(core_scroll_page(&e, -1, 1) == want[i].r[3]);
		at(&e, want[i].from); CHECK(core_screen_move(&e, 1) == want[i].r[4]);
		at(&e, want[i].from); CHECK(core_screen_move(&e, -1) == want[i].r[5]);
		core_set_wrap(&e, 1);                      /* gj and gk by screen line */
		at(&e, want[i].from); CHECK(core_screen_move(&e, 1) == want[i].r[4]);
		at(&e, want[i].from); CHECK(core_screen_move(&e, -1) == want[i].r[5]);
		core_set_wrap(&e, 0);
	}

	/* H and L: scrolloff only when asked (nv_scroll() skips cursor_correct()
	   under an operator) */
	at(&e, 49);
	CHECK(core_screen_line(&e, 'H', 1, 0) == e.win->top && core_screen_line(&e, 'H', 1, 1) == e.win->top + 6);

	/* the command line: its type at column 0 of the row under the
	   windows, the text after it, the cursor on byte cmdpos */
	e.mode = MODE_CMDLINE;
	e.cmdtype = ':';
	strcpy(e.cmd, "s\xce\xbbx");
	e.cmdlen = 4;
	e.cmdpos = 3;
	core_update(&e);
	core_draw(&e, NULL, &g);
	int r = e.rows - 1;                        /* cmdheight 1 */
	const Cell *c = &g.c[r * g.cols];
	CHECK(c[0].len == 1 && c[0].ch[0] == ':' && c[1].ch[0] == 's' && c[2].len == 2 && c[3].ch[0] == 'x');
	CHECK(g.crow == r && g.ccol == 3);
	/* showmode() in Replace mode (measured in tmux, 1 run: R shows it) */
	e.mode = MODE_INSERT;
	e.ks.replace = 1;
	core_draw(&e, NULL, &g);
	c = &g.c[(g.rows - 1) * g.cols];
	CHECK(c[0].ch[0] == '-' && c[3].ch[0] == 'R' && c[9].ch[0] == 'E' && c[11].ch[0] == '-');
	e.ks.replace = 0;
	e.mode = MODE_NORMAL;

	/* the popup: the selected item in PmenuSel, the others in Pmenu */
	static const PumItem items[] = { { "foo", NULL, NULL }, { "foobar", NULL, NULL }, { "fop", NULL, NULL } };
	at(&e, 10);
	core_pum(&e, items, 3, 1, 0);
	core_draw(&e, NULL, &g);
	int seen = 0;
	for (int y = 0; y < g.rows; y++)
		for (int x = 0; x + 2 < g.cols; x++) {
			const Cell *p = &g.c[y * g.cols + x];
			if (p[0].ch[0] != 'f' || p[1].ch[0] != 'o') continue;
			if (p[2].ch[0] == 'o' && p[3].ch[0] == 'b') { CHECK(p->face == FACE_PMENU_SEL); seen |= 1; }
			else if (p[2].ch[0] == 'o' || p[2].ch[0] == 'p') { CHECK(p->face == FACE_PMENU); seen |= 2; }
		}
	CHECK(seen == 3);
	core_pum(&e, NULL, 0, -1, 0);

	/* a byte inside a cluster has the cluster's start column (getvcol();
	   package 5 measured nvim on "x" U+0301: the composing byte is at 0) */
	CHECK(!core_edit(&e, 0, 0, "x\xcc\x81\t", 4));
	CHECK(core_vcol(&e, 0, 1) == 0 && core_vcol(&e, 0, 2) == 0 && core_vcol(&e, 0, 3) == 1 && core_vcol(&e, 0, 4) == 8);

	/* Visual mode's Tab rule is the current window's: another window on the
	   buffer keeps its cursor on a Tab's last cell (its w_virtcol stays;
	   measured: its old ruler "1,1-8" after v and :redraw!, 3 runs) */
	CHECK(!core_split(&e, 0, 0));
	e.ks.visual = 'v';
	e.ks.vline = e.win->line = 0;
	e.ks.vcol = e.win->col = 3;             /* the Tab after "x\xcc\x81" */
	Win *o = e.wins == e.win ? e.win->next : e.wins;
	o->line = 0;
	o->col = 3;
	CHECK(win_vcol(&e, e.win, NULL, NULL) == 1 && win_vcol(&e, o, NULL, NULL) == 7);
	e.ks.visual = 0;
	CHECK(!core_close(&e, 0));

	/* the last window closes only without unsaved changes (E37), or with ! */
	CHECK(!core_edit(&e, 0, 0, "z", 1));
	CHECK(core_close(&e, 0) == -1 && !e.quit && strstr(e.msg, "E37"));
	/* a nofile buffer (Racket's interactions) is never unsaved, so no E37
	   or E162 for it: bufIsChanged()'s bt_dontwrite() */
	e.buf->nofile = 1;
	CHECK(!core_close(&e, 0) && e.quit);
	e.buf->nofile = e.quit = 0;
	CHECK(!core_close(&e, 1) && e.quit);

	/* a tool's empty buffer is not taken for a file, which the tool would then
	   fill; one you type into (Racket's) neither */
	for (int i = 0; i < 2; i++) {
		Buf *was = e.buf, *tool;
		int nr = 0;
		CHECK(!core_tool(&e, &nr) && (tool = e.buf) != was && tool->nr == nr && text_len(tool->text) == 1);
		if (i) tool->nomodifiable = 0;
		CHECK(!core_edit_file(&e, "not-a-tools", 0) && e.buf != tool && !tool->path);
		CHECK(!core_buf_goto(&e, was->nr) && !core_buf_delete(&e, core_buf_path(&e, "not-a-tools")->nr, 1) && !core_buf_delete(&e, nr, 1));
	}

	/* another buffer's changes keep it open: that one is shown (Neovim's
	   check_changed_any()), and :q! drops only the current one's */
	e.quit = 0;
	Buf *zb = e.buf;
	CHECK(!core_edit_file(&e, "", 1) && e.buf != zb && core_modified(zb));
	CHECK(core_close(&e, 0) == -1 && !e.quit && strstr(e.msg, "E162") && e.buf == zb);
	CHECK(!core_edit_file(&e, "", 1) && !core_edit(&e, 0, 0, "y", 1));
	CHECK(core_close(&e, 0) == -1 && strstr(e.msg, "E37") && e.buf != zb);
	CHECK(core_close(&e, 1) == -1 && !e.quit && strstr(e.msg, "E162") && e.buf == zb && core_modified(zb));
	for (Buf *b = e.bufs; b; b = b->next) CHECK(b == zb || !core_modified(b));
	CHECK(!core_close(&e, 1) && e.quit);

	/* and in a split it drops them once no window shows the buffer
	   (measured in nvim: unloaded; with a second window on it, kept) */
	e.quit = 0;
	CHECK(!core_edit_file(&e, "", 1) && !core_edit(&e, 0, 0, "y", 1));
	Buf *yb = e.buf;
	CHECK(!core_split(&e, 0, 0) && !core_split(&e, 0, 0) && !core_edit_file(&e, "", 1) && !core_win_goto(&e, 'p', 1) && e.buf == yb);
	CHECK(!core_close(&e, 1) && core_modified(yb));
	while (e.buf != yb) CHECK(!core_win_goto(&e, 'w', 0));
	CHECK(!core_close(&e, 1) && !e.quit && !yb->text && core_modified(zb));

	core_free(&e);

	/* buffers: a split keeps the alternate (win_init()); :bd of the last
	   one edited goes to the newest other buffer in the jump list
	   (measured in nvim, 1 run: f0, :e f1, :e f2, :e f3, :sp has f2 as
	   alternate; :close, :bd shows f2) */
	char fn[4][96];
	for (int i = 0; i < 4; i++) {
		snprintf(fn[i], sizeof fn[i], "%s.%d", path, i);
		FILE *h = fopen(fn[i], "w");
		CHECK(h && fputs("x\n", h) >= 0 && !fclose(h));
	}
	CHECK(!core_open(&e, fn[0]));
	for (int i = 1; i < 4; i++) CHECK(!core_edit_file(&e, fn[i], 0));
	/* buflist_findname(): a file's name as typed and its full name are one
	   buffer */
	Buf *same = e.buf;
	CHECK(!chdir("/tmp") && !core_edit_file(&e, strrchr(fn[3], '/') + 1, 0) && e.buf == same);
	Buf *alt = e.win->alt;
	/* and 'conceallevel' as the window had it (win_copy_options()) */
	e.win->conceal = 3;
	CHECK(alt && !strcmp(alt->path, fn[2]) && !core_split(&e, 0, 0) && e.win->alt == alt && e.win->conceal == 3);
	CHECK(!core_close(&e, 0));
	/* :q! in a split keeps a buffer without changes */
	CHECK(!core_split(&e, 0, 0) && !core_edit_file(&e, fn[0], 0));
	Buf *kept = e.buf;
	CHECK(!core_close(&e, 1) && kept->text);
	CHECK(!core_buf_delete(&e, 0, 0) && !strcmp(e.buf->path, fn[2]));
	core_free(&e);
	/* :bd closes the buffer's language server document once: core_free
	   after it does not close it again (ASan; review of PR 111) */
	{
		static const char *const cat[] = { "sh", "-c", "cat >/dev/null", NULL }, *const none[] = { NULL };
		const LspServer srv[] = { { "text", "lspt", cat, none, 0 }, { 0 } }, *was = lsp_servers;
		char f[128];
		snprintf(f, sizeof f, "%s.txt", path);
		FILE *h = fopen(f, "w");
		CHECK(h && fputs("x\n", h) >= 0 && !fclose(h));
		lsp_servers = srv;
		CHECK(!core_open(&e, fn[0]) && !core_edit_file(&e, f, 0) && e.buf->lsp);
		CHECK(!core_buf_delete(&e, 0, 0) && !strcmp(e.buf->path, fn[0]));
		core_free(&e);
		lsp_servers = was;
		unlink(f);
	}
	/* an outside change not yet warned (the buffer has changes, so it
	   is not read again) is forgotten by a save over it: the next edit
	   gives no W11 */
	CHECK(!core_open(&e, fn[0]) && !core_edit(&e, 0, 0, "q", 1));
	{
		char other[128];
		snprintf(other, sizeof other, "%s.new", path);
		FILE *h = fopen(other, "w");
		CHECK(h && fputs("y\n", h) >= 0 && !fclose(h) && !rename(other, fn[0]));
		struct pollfd pf = { e.buf->watch, POLLIN, 0 };
		CHECK(e.buf->watch >= 0 && poll(&pf, 1, 1000) == 1);
	}
	core_watch(&e, e.buf->watch);
	CHECK(e.buf->changed && !core_write(&e, e.buf, 1));
	CHECK(!core_edit(&e, 0, 0, "z", 1) && !strstr(e.msg, "W11"));
	CHECK(!core_close(&e, 1));
	core_free(&e);
	/* CTRL-W > in a terminal shrunk below what the windows need: the
	   window grows as far as its row of windows lets it, as Neovim's
	   frame_setwidth() stops at a frame as tall as ROWS_AVAIL (measured
	   in tmux: 12x40, :3vs :3sp :10vs :new, terminal 4x15, 17 CTRL-W >;
	   review of PR 62, 1) */
	CHECK(!core_open(&e, fn[0]) && !grid_resize(&g, 12, 40));
	core_draw(&e, NULL, &g);
	CHECK(!core_split(&e, 1, 3) && !core_split(&e, 0, 3) && !core_split(&e, 1, 10) && !core_new(&e, 0));
	CHECK(!grid_resize(&g, 4, 15));
	core_draw(&e, NULL, &g);
	core_resize(&e, 1, 17, 0);
	{
		int k = 0, wd[] = { 1, 13, 1, 11, 11 };
		for (Win *w = e.wins; w; w = w->next, k++) CHECK(k < 5 && w->w == wd[k]);
		CHECK(k == 5);
	}
	core_free(&e);
	/* a buffer with nonumber (the Lean goals window; neogit's buffers in
	   Neovim): no number column, its text from the window's first column */
	CHECK(!core_open(&e, fn[1]));
	e.buf->nonumber = 1;
	CHECK(!core_edit(&e, 2, 0, "\n", 1));
	core_draw(&e, NULL, &g);
	CHECK(win_numw(e.win) == 0 && g.c[0].len == 1 && *grid_text(&g.c[0]) == 'x' && *grid_text(&g.c[g.cols]) == ' ');
	/* with 'wrap', on a line longer than the window: the cursor line's
	   background starts after skipcol's "<<<" */
	{
		static char x[5000];
		memset(x, 'x', sizeof x);
		core_set_wrap(&e, 1);
		CHECK(!core_edit(&e, 0, 0, x, sizeof x));
		keys_feed(&e, '$', 0);
		core_draw(&e, NULL, &g);
		CHECK(e.win->line == 0 && *grid_text(&g.c[2]) == '<' && g.c[2].bg != FACE_CURSOR_LINE && *grid_text(&g.c[3]) == 'x' && g.c[3].bg == FACE_CURSOR_LINE);
	}
	core_free(&e);
	/* the view is drawn after each command, before the next one runs
	   (normal_check()'s normal_redraw(), typeahead or not): wrap, CTRL-W s,
	   6G$, CTRL-W w puts the lower window's top at line 3 (measured in tmux,
	   20x50, line 6 of 60 or 140 characters: tops 3 and 4; render-markdown's
	   case 738) */
	{
		FILE *h = fopen(fn[1], "w");
		CHECK(h && fprintf(h, "a\na\na\na\na\n%060d\nb\nb\nb\nb\nb\nb\nb\nb\n", 0) > 0 && !fclose(h));
	}
	CHECK(!core_open(&e, fn[1]) && !grid_resize(&g, 20, 50));
	core_set_wrap(&e, 1);
	core_draw(&e, NULL, &g);
	CHECK(!core_split(&e, 0, 0));
	core_update(&e);
	e.win->line = 5;
	e.win->col = 59;
	core_set_want(&e);
	core_update(&e);
	CHECK(!core_win_goto(&e, 'w', 0));
	core_update(&e);
	core_draw(&e, NULL, &g);
	CHECK(e.wins->next && e.wins->next->top == 2);
	/* the Visual area shows in every window on the buffer (win_line():
	   wp->w_buffer == curwin->w_buffer) */
	e.ks.visual = 'V';
	e.ks.vline = 5;
	core_draw(&e, NULL, &g);
	for (const Win *w = e.wins; w; w = w->next)
		CHECK(w->top <= 5 && g.c[(w->y + 5 - (int)w->top) * g.cols + w->x + win_numw(w)].bg == FACE_VISUAL);
	/* an area that starts on a line's NUL shows one cell there (win_line()'s
	   "invert at least one char"): v$ojj on "abc" shows the cell after c
	   (measured in nvim --headless, 3 runs) */
	e.ks.visual = 'v';
	e.ks.vline = 2;
	e.ks.vcol = 1;
	e.win->line = 4;
	e.win->col = 0;
	core_update(&e);
	core_draw(&e, NULL, &g);
	CHECK(e.win->top <= 2 && g.c[(e.win->y + 2 - (int)e.win->top) * g.cols + e.win->x + win_numw(e.win) + 1].bg == FACE_VISUAL);
	e.ks.visual = 0;

	/* a heading's background stops at the grid's edge when the windows
	   reach past a terminal too small for them (fuzz_core's case, which
	   the fuzzer once missed in 120 s) */
	char md[] = "/tmp/core_contractXXXXXX.md";
	CHECK(mkstemps(md, 3) >= 0 && (f = fopen(md, "w")) && fputs("# heading\nx\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, md, 1) && !grid_resize(&g, 24, 80));
	e.win->line = 1;
	do core_draw(&e, NULL, &g);
	while (syntax_update(e.buf->syn, e.buf->text, NULL, &r1, &r2));
	CHECK(g.c[win_numw(e.win)].bg == FACE_HEADING_1_BG);   /* not on the cursor line */
	/* nine windows one above another need 18 rows and the command line;
	   the grid has 6 */
	for (int i = 0; i < 8; i++) CHECK(!core_split(&e, 0, 0));
	for (Win *w = e.wins; w; w = w->next)
		if (w != e.win) w->line = w->top = 0;   /* the heading in view, not under the cursor */
	CHECK(!grid_resize(&g, 6, 80));
	core_draw(&e, NULL, &g);
	CHECK(e.layout->size[ROWS] > g.rows);
	CHECK(!core_only(&e));
	/* core_buf_fill: both windows on the buffer clamped to the new text, or
	   kept where they were (SIZE_MAX); found by number while listed */
	CHECK(!core_edit_file(&e, "", 1) && !core_split(&e, 0, 0));
	Buf *nb = e.buf;
	CHECK(core_buf_find(&e, nb->nr) == nb && !core_buf_find(&e, 9999));
	core_buf_fill(&e, nb, "a\nb\nc\nd\n", 8, 9);
	for (Win *w = e.wins; w; w = w->next) { CHECK(w->line == 3); w->top = 3; w->col = 1; }
	e.wins->line = 1;
	core_buf_fill(&e, nb, "p\nq\nr\n", 6, SIZE_MAX);
	CHECK(e.wins->line == 1 && e.wins->next->line == 2 && e.win->col == 0 && e.wins->top == 1 && e.wins->next->top == 2);
	core_buf_fill(&e, nb, "z\n", 2, 1);
	for (Win *w = e.wins; w; w = w->next) CHECK(w->line == 0 && w->top == 0 && !(nb->flags & CORE_EMPTY));
	/* core_buf_append: the window on the last line follows to the new last
	   line, the other stays */
	core_buf_fill(&e, nb, "a\nb\n", 4, 0);
	e.wins->line = e.wins->col = 1;
	core_buf_append(&e, nb, "c\nd\n", 4);
	CHECK(e.wins->line == 3 && e.wins->col == 0 && e.wins->next->line == 0 && buf_lines(nb) == 4);
	CHECK(!core_only(&e));
	/* core_visual: v takes the last character whole (é, two bytes), from
	   either end; V and CTRL-V the lines with the last break, none past the
	   text's end (an empty buffer's line has none) */
	size_t va, vz;
	core_buf_fill(&e, nb, "ab\ncaf\xc3\xa9\n", 9, 1);
	e.ks.vline = 0, e.ks.vcol = 1, e.win->col = 3, e.ks.visual = 'v';
	core_visual(&e, &va, &vz);
	CHECK(e.buf == nb && va == 1 && vz == 8);
	e.ks.vline = 1, e.ks.vcol = 3, e.win->line = 0, e.win->col = 1;
	core_visual(&e, &va, &vz);
	CHECK(va == 1 && vz == 8);
	for (int v = 'V', i = 0; i < 2; i++, v = 22) {
		e.ks.vline = 0;
		e.ks.visual = v;
		core_buf_fill(&e, nb, "ab\ncaf\xc3\xa9\n", 9, 1);
		core_visual(&e, &va, &vz);
		CHECK(va == 0 && vz == 9);
		core_buf_fill(&e, nb, "", 0, 0);
		core_visual(&e, &va, &vz);
		CHECK(va == 0 && vz == 0);
	}
	e.ks.visual = 0;
	/* core_buf_shown: the first window on it, in window order; 0 in none */
	CHECK(!core_split(&e, 0, 0) && !core_edit_file(&e, "", 1) && e.buf != nb);
	long k = e.wins == e.win ? 1 : 2, nr2 = e.buf->nr;   /* the current window's number, its buffer */
	CHECK(core_buf_shown(&e, (int)nr2) == k && core_buf_shown(&e, nb->nr) == 3 - k && !core_buf_shown(&e, 9999));
	/* core_buf_elsewhere: another tab page's windows, which a frame shows
	   and the terminal's tabline does not; never the current tab page's */
	CHECK(!core_buf_elsewhere(&e, nb->nr) && !core_tabnew(&e, NULL) && core_buf_elsewhere(&e, nb->nr) && core_buf_elsewhere(&e, (int)nr2));
	e.tabline = 1;
	CHECK(!core_buf_elsewhere(&e, nb->nr));
	e.tabline = 0;
	CHECK(!core_tabclose(&e, NULL) && !core_buf_elsewhere(&e, nb->nr));
	CHECK(!core_only(&e) && !core_buf_alt(&e) && e.buf == nb && !core_buf_delete(&e, (int)nr2, 1));
	core_buf_fill(&e, nb, "z\n", 2, 0);
	int nr = nb->nr;
	CHECK(!core_buf_delete(&e, nr, 1) && !core_buf_find(&e, nr));   /* :bd keeps it, unlisted */
	unlink(md);
	/* on_yank's flash shows only in the window it was yanked in (the
	   namespace is scoped to it: nvim__ns_set()) */
	e.ks.yank.type = 'V';
	e.ks.yank.l1 = e.ks.yank.l2 = e.win->line;
	CHECK(!core_split(&e, 1, 0));
	core_draw(&e, NULL, &g);
	for (const Win *w = e.wins; w; w = w->next) {
		const Cell *z = &g.c[(w->y + (int)(w->line - w->top)) * g.cols + w->x + win_numw(w)];
		CHECK((z->bg == FACE_INC_SEARCH) == (w == e.win));
	}
	CHECK(!core_only(&e));
	/* and only on text: none on an empty line, where Visual shows a cell
	   ("a", "", "bc", 2Gvjy: measured in nvim --headless, 3 runs) */
	char ey[] = "/tmp/core_contractXXXXXX";
	CHECK(mkstemp(ey) >= 0 && (f = fopen(ey, "w")) && fputs("a\n\nbc\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, ey, 1));
	e.ks.yank.type = 'v';
	e.ks.yank.l1 = 1;
	e.ks.yank.l2 = 2;
	e.ks.yank.c1 = e.ks.yank.c2 = 0;
	e.win->line = 1;
	e.win->col = 0;
	core_draw(&e, NULL, &g);
	CHECK(e.win->top == 0 && g.c[g.cols + win_numw(e.win)].bg == FACE_CURSOR_LINE);
	CHECK(g.c[2 * g.cols + win_numw(e.win)].bg == FACE_INC_SEARCH);
	e.ks.yank.type = 0;
	/* :s's c flag shows its match the same way: "b" of "bc", not "c" */
	e.ks.inc = (KeyArea){ 'v', 2, 0, 2, 0 };
	e.win->line = 0;
	core_draw(&e, NULL, &g);
	CHECK(g.c[2 * g.cols + win_numw(e.win)].bg == FACE_INC_SEARCH && g.c[2 * g.cols + win_numw(e.win) + 1].bg != FACE_INC_SEARCH);
	e.ks.inc.type = 0;
	/* the flash as the keys set it: vly over "é漢x" covers é and both
	   cells of 漢, not x (vim.hl.on_yank's '[ to ']) */
	CHECK((f = fopen(ey, "w")) && fputs("\xc3\xa9\xe6\xbc\xa2x\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, ey, 1));
	keys_feed(&e, 'v', 0);
	keys_feed(&e, 'l', 0);
	keys_feed(&e, 'y', 0);
	core_draw(&e, NULL, &g);
	/* cell 2 is 漢's second half, drawn with its first */
	for (int c = 0; c < 4; c++) if (c != 2) CHECK((g.c[win_numw(e.win) + c].bg == FACE_INC_SEARCH) == (c < 3));
	e.ks.yank.type = 0;
	/* 'hlsearch' over the flash (an extmark under win_line()'s
	   search_attr): "ab ab ab ab", /ab, gg0ly3l shows C C I S S
	   (measured, reviews/pr-106-repro/flash_search.lua) */
	CHECK((f = fopen(ey, "w")) && fputs("ab ab ab ab\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, ey, 1));
	for (const char *k = "/ab\rgg0ly3l"; *k; k++) keys_feed(&e, *k == '\r' ? KEY_ENTER : *k, 0);
	core_draw(&e, NULL, &g);
	const unsigned char fs[] = { FACE_CUR_SEARCH, FACE_CUR_SEARCH, FACE_INC_SEARCH, FACE_SEARCH, FACE_SEARCH };
	for (int c = 0; c < 5; c++) CHECK(g.c[win_numw(e.win) + c].bg == fs[c]);
	e.ks.yank.type = 0;
	/* Buf.bgs: over the cursor line, to the window's edge where the line
	   break has one; a search match lies over it, and Visual over both */
	CHECK((f = fopen(ey, "w")) && fputs("ab ab cd\nefg\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, ey, 1));
	e.buf->faces = parity;
	e.buf->bgs = first;
	const int nw = win_numw(e.win);
	for (int down = 0; down < 2; down++) {
		for (const char *k = down ? "j" : "gg0"; *k; k++) keys_feed(&e, *k, 0);
		core_draw(&e, NULL, &g);
		for (int c = nw; c < e.win->w; c++) {
			int m = c - nw;
			CHECK(g.c[c].bg == (m == 0 || m == 1 || m == 3 || m == 4 ? FACE_SEARCH : FACE_DIFF_ADD_BG)
			      || (!down && m < 2 && g.c[c].bg == FACE_CUR_SEARCH));
			CHECK(g.c[g.cols + c].bg == (!m ? FACE_DIFF_ADD_WORD : down ? FACE_CURSOR_LINE : FACE_NONE));
		}
	}
	for (const char *k = "gg03lv4l"; *k; k++) keys_feed(&e, *k, 0);
	core_draw(&e, NULL, &g);
	const unsigned char vs[] = { FACE_SEARCH, FACE_SEARCH, FACE_DIFF_ADD_BG, FACE_VISUAL, FACE_VISUAL, FACE_VISUAL, FACE_VISUAL };
	for (int c = 0; c < 7; c++) CHECK(g.c[nw + c].bg == vs[c]);
	keys_feed(&e, KEY_ESC, 0);
	e.buf->bgs = NULL; e.buf->faces = NULL;
	unlink(ey);
	core_free(&e);
	for (int i = 0; i < 4; i++) unlink(fn[i]);
	grid_free(&g);
	unlink(path);
	/* a file opened after start-up is watched for outside changes (read
	   again, as it has none of its own: autoread),
	   also one in another directory (on Windows each directory has its
	   own handle); the editor started on the dashboard, with no file */
	char dir[2][32] = { "/tmp/core_wAXXXXXX", "/tmp/core_wBXXXXXX" }, wf[2][48];
	int wnr = 0;
	char many[48];
	CHECK(!core_open(&e, NULL) && core_write(&e, e.buf, 0) == -1 && strstr(e.msg, "E32"));
	for (int i = 0; i < 2; i++) {
		CHECK(mkdtemp(dir[i]));
		snprintf(wf[i], sizeof wf[i], "%s/w", dir[i]);
		CHECK((f = fopen(wf[i], "w")) && fputs("a\n", f) >= 0 && !fclose(f));
		CHECK(!core_edit_file(&e, wf[i], 0));
		if (!i) wnr = e.buf->nr;
		CHECK((f = fopen(wf[i], "w")) && fputs("bb\n", f) >= 0 && !fclose(f));
		for (long long t = loop_now(); loop_now() - t < 2000000000 && text_len(e.buf->text) != 3; ) loop_once(10);
		CHECK(text_len(e.buf->text) == 3 && !core_modified(e.buf));
	}
	/* a buffer not current is read again too (made current for the edit,
	   as aucmd_prepbuf()), the current one left as it is */
	Buf *wa = core_buf_find(&e, wnr);
	size_t clen = text_len(e.buf->text);
	CHECK(wa && wa != e.buf && (f = fopen(wf[0], "w")) && fputs("dddd\n", f) >= 0 && !fclose(f));
	for (long long t = loop_now(); loop_now() - t < 2000000000 && text_len(wa->text) != 5; ) loop_once(10);
	CHECK(text_len(wa->text) == 5 && text_len(e.buf->text) == clen && !core_modified(wa));
	/* a change waiting on the shared fd when another file is opened: that
	   file's first look drains the fd, so the others are looked at first
	   (core_buf_watch; review of PR 206) */
	Buf *wb = e.buf;
	snprintf(many, sizeof many, "%s/n", dir[0]);
	CHECK((f = fopen(many, "w")) && !fclose(f));
	CHECK((f = fopen(wf[1], "w")) && fputs("c\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, many, 0) && wb->changed);   /* seen at once: any later event in the shared /tmp would show it too */
	for (long long t = loop_now(); loop_now() - t < 2000000000 && text_len(wb->text) != 2; ) loop_once(10);
	CHECK(text_len(wb->text) == 2);
	unlink(many);
	/* every file shares the watch fd, which the loop watches once: twenty
	   loaded files leave the loop's 16 slots free for more (review of PR
	   120: without buf_load's loop_unwatch each file takes one) */
	for (int i = 0; i < 20; i++) {
		snprintf(many, sizeof many, "%s/m%d", dir[0], i);
		CHECK((f = fopen(many, "w")) && fputs("a\n", f) >= 0 && !fclose(f));
		CHECK(!core_edit_file(&e, many, 0));
	}
	int pp[2];
	CHECK(!pipe(pp) && !loop_watch(pp[0], NULL, NULL));
	loop_unwatch(pp[0]);
	close(pp[0]), close(pp[1]);
	/* :bd gives its buffer's watch back (file_unwatch), and the shared fd
	   stays in the loop for the others (review of PR 131) */
	CHECK(!core_edit_file(&e, wf[1], 0) && !core_buf_delete(&e, wnr, 0));
	CHECK((f = fopen(wf[1], "w")) && fputs("ccc\n", f) >= 0 && !fclose(f));
	for (long long t = loop_now(); loop_now() - t < 2000000000 && text_len(e.buf->text) != 4; ) loop_once(10);
	CHECK(text_len(e.buf->text) == 4);

	/* core_pane: a buffer shown below is left alone with go 0, the
	   previous window too; go -1 closes it, the cursor back above; *nr 0
	   or gone gives a new buffer below; go 1 stays in it */
	int bn = 0;
	static ToolPane tp = { .how = 'j' };
	Win *top = e.win;
	CHECK(!core_pane(&e, &bn, &tp, 1) && bn && e.win != top && e.buf->nr == bn);
	/* core_tool: nobody's text, read-only, without numbers; the same buffer
	   the next time.  An answer that lands on a file's buffer leaves it
	   alone, saying so (test_git: a file opened in a tool's window) */
	CHECK(e.buf->nofile && e.buf->nomodifiable && e.buf->nonumber);
	CHECK(!core_edit_file(&e, wf[1], 0) && e.buf->nr != bn);
	char had[5] = "";
	core_buf_fill(&e, e.buf, "log\n", 4, 0);
	CHECK(text_len(e.buf->text) == 4 && text_read(e.buf->text, 0, had, 4) == 4 && !strcmp(had, "ccc\n") && strstr(e.msg, "is a file"));
	int again = bn;
	CHECK(!core_tool(&e, &again) && again == bn && e.buf->nr == bn);
	CHECK(!core_win_goto(&e, 'p', 1) && e.win == top && !core_split(&e, 0, 0));
	Win *mid = e.win;
	CHECK(!core_win_goto(&e, 'p', 1) && e.win == top && e.prev == mid);
	CHECK(!core_pane(&e, &bn, &tp, 0) && e.win == top && e.prev == mid && core_buf_shown(&e, bn));
	CHECK(!core_pane(&e, &bn, &tp, -1) && e.win == top && !core_buf_shown(&e, bn));
	CHECK(!core_pane(&e, &bn, &tp, 0) && e.win == top && core_buf_shown(&e, bn));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, bn)) && e.buf->nr == bn);
	CHECK(!core_pane(&e, &bn, &tp, -1) && !core_buf_shown(&e, bn) && e.win->buf->nr != bn);
	/* closed, a pane gives the cursor back to the pane it was opened from,
	   not to the window that gets its space */
	int n2 = 0;
	static ToolPane tp2 = { .how = 'j' };
	CHECK(!core_pane(&e, &bn, &tp, 1) && !core_pane(&e, &n2, &tp2, 1) && e.buf->nr == n2);
	CHECK(!core_close(&e, 0) && e.buf->nr == bn && e.prev && !e.prev->pane && !core_pane(&e, &bn, &tp, -1));   /* CTRL-W p: the window that got the space */
	/* only panes left, each closed in turn: the window freed is never
	   where the cursor came from (ASan) */
	int n3 = 0;
	static ToolPane tp3 = { .how = 'j' };
	CHECK(!core_only(&e) && !core_pane(&e, &bn, &tp, 1) && !core_pane(&e, &n2, &tp2, 1) && !core_pane(&e, &n3, &tp3, 1));
	CHECK(!core_win_goto(&e, 't', 1) && !core_close(&e, 0) && !core_win_goto(&e, 't', 1) && !core_win_goto(&e, 'j', 1) && !core_win_goto(&e, 'j', 1) && e.buf->nr == n3);
	CHECK(!core_close(&e, 0) && e.buf->nr == n2 && !core_close(&e, 0) && e.buf->nr == bn && !e.wins->next);
	int gone = bn;
	CHECK(!core_buf_delete(&e, bn, 1));
	CHECK(!core_pane(&e, &bn, &tp, 0) && bn != gone && core_buf_shown(&e, bn) && e.buf->nr != bn);
	/* from a window of one line, with a size set by hand: it gets room
	   (test_sql_explore's F5 in Windows's leftover results, E36 once) */
	CHECK(!core_pane(&e, &bn, &tp, -1) && !core_split(&e, 0, 0) && !e.win->pane);
	core_resize(&e, 0, 1, 1);
	CHECK(e.win->h == 1 && !core_pane(&e, &bn, &tp, 0) && core_buf_shown(&e, bn) && e.buf->nr != bn);

	/* core_buf_edit on a buffer that is not current (Racket's output):
	   the window at its end follows it, one above the edit stays on its
	   text, the current window on another buffer is untouched, and u
	   undoes it as one step (nvim_buf_set_text()) */
	Buf *ib = core_buf_find(&e, bn);
	CHECK(ib);
	ib->nomodifiable = 0;   /* as racket.c does */
	CHECK(!core_buf_edit(&e, ib, 0, 0, "1\n2\n3", 5));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, bn)) && !core_split(&e, 0, 0));
	Win *at2 = e.win, *end = e.prev;
	at2->line = 1, end->line = 2;
	CHECK(!core_win_goto(&e, 'w', 1) && e.buf != ib);
	Win *cur = e.win;
	size_t cl = cur->line;
	CHECK(!core_buf_edit(&e, ib, 0, 0, "0\n", 2));
	CHECK(at2->line == 2 && end->line == 3 && e.win == cur && cur->line == cl);
	CHECK(!core_buf_edit(&e, ib, text_len(ib->text) - 1, 0, "\n4", 2));
	CHECK(end->line == 4 && at2->line == 2 && cur->line == cl && text_lines(ib->text) == 5);
	ib->nomodifiable = 1;
	CHECK(core_buf_edit(&e, ib, 0, 0, "x", 1) == -1 && strstr(e.msg, "E21"));
	ib->nomodifiable = 0;
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, bn)) && e.buf == ib);
	CHECK(core_undo(&e, 0) >= 0 && text_lines(ib->text) == 4 && core_undo(&e, 0) >= 0 && text_lines(ib->text) == 3);

	core_free(&e);
	for (int i = 0; i < 20; i++) snprintf(many, sizeof many, "%s/m%d", dir[0], i), unlink(many);
	for (int i = 0; i < 2; i++) unlink(wf[i]), rmdir(dir[i]);
	/* core_buf_fill: the windows on the buffer look at the new text again
	   (changed_lines()), so a goto to line 1 of 8 in a new buffer stays
	   there; with the empty buffer's botline 1, scroll_cursor_bot()
	   scrolled and 'scrolloff' moved the cursor to 2 (found by the Org
	   agenda) */
	CHECK(!core_open(&e, path) && !core_split(&e, 1, 0) && !core_edit_file(&e, "", 0));
	int fnr = e.buf->nr;   /* both windows (:vsplit: full height) enter it, neither drawn */
	CHECK(!core_win_goto(&e, 'p', 0) && !core_buf_goto(&e, fnr));
	core_buf_fill(&e, e.buf, "h\nm\nt\nw\nt\nf\ns\ns\n", 16, SIZE_MAX);
	for (int i = 0; i < 2; i++) {   /* and in the other window on it */
		core_goto(&e, 1, 0);
		CHECK(e.win->line == 1);
		CHECK(!core_win_goto(&e, 'p', 0));
	}
	core_free(&e);
	char rm[64];
	snprintf(rm, sizeof rm, "rm -r %s", state);
	CHECK(!system(rm));
	printf("test_core_contract: ok\n");
	return 0;
}
