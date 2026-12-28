/* The line memo (package 4, src/core/draw.c): in each case a line is
   drawn, so the memo keeps it, then one input of the line changes while
   the line's text does not, and the next frame must draw it anew.  Under
   the sanitizers the memo's full-draw check (draw.c, MEMO_CHECK) stops the
   editor at the first stale cell; without them the cell checks below
   catch it.  Neovim's win_update() redraws these lines through its
   redraw_later() calls (drawscreen.c). */
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "syntax.h"
#include "../src/core/core_int.h"

static Editor e;
static Grid g;
static char file[64];
static size_t r1, r2;

/* the clock, 3 s ahead from its jump_at-th reading on (0: never), or
   stopped while frozen */
static int jump_at, frozen;
static long long ahead;
int clock_gettime(clockid_t c, struct timespec *ts)
{
	static struct timespec last;
	long r = frozen ? (*ts = last, 0) : syscall(SYS_clock_gettime, c, ts);
	if (jump_at && !--jump_at) ahead += 3;
	if (!frozen) ts->tv_sec += ahead, last = *ts;
	return (int)r;
}

static void frame(void)
{
	if (e.buf->syn) while (syntax_update(e.buf->syn, e.buf->text, NULL, &r1, &r2)) {}
	core_update(&e);
	core_draw(&e, NULL, &g);
}

static void keys(const char *s)
{
	for (; *s; s++) {
		keys_feed(&e, *s == '\n' ? KEY_ENTER : *s == 'E' ? KEY_ESC : *s == 'Q' ? 22 : (unsigned char)*s, s[1] != 0);
		frame();
	}
}

/* file with text, in a rows x cols window, drawn once */
static void open_text(const char *ext, const char *text, int rows, int cols)
{
	snprintf(file, sizeof file, "/tmp/core_memoXXXXXX%s", ext);
	int fd = mkstemps(file, (int)strlen(ext));
	CHECK(fd >= 0 && write(fd, text, strlen(text)) == (ssize_t)strlen(text) && !close(fd));
	CHECK(!core_open(&e, file) && !grid_resize(&g, rows, cols));
	layout_resize(&e, rows, cols);
	frame();
}

static void close_text(void)
{
	core_free(&e);
	grid_free(&g);
	unlink(file);
}

/* text row r's cell at text column c */
static const Cell *at(int r, int c)
{
	return &g.c[(e.win->y + r) * g.cols + e.win->x + win_numw(e.win) + c];
}

/* a background (Buf.bgs) on line marked, its line break too */
static int marked;
static void plain(const Buf *b, size_t a, size_t z, unsigned char *face) { (void)b; memset(face, FACE_NONE, z - a); }
static void bgs(const Buf *b, size_t a, size_t z, unsigned char *bg)
{
	size_t s = text_line_start(b->text, (size_t)marked), t = text_line_start(b->text, (size_t)marked + 1);
	for (size_t i = a; i < z; i++) bg[i - a] = i >= s && i < t ? FACE_DIFF_ADD_BG : FACE_NONE;
}

/* the text after line marked's end (Buf.eol) */
static VirtText note;
static int eol(const Buf *b, size_t l, const VirtText **v) { (void)b; return *v = &note, l == (size_t)marked; }

int main(void)
{
	/* a diff's backgrounds, moved from one line to its equal, and from an
	   empty one: their text and colours are the same */
	open_text(".txt", "ab\nab\n\n\nzz\n", 10, 30);
	keys("G");
	e.buf->faces = plain;
	e.buf->bgs = bgs;
	for (int i = 0; i < 4; i++) {
		marked = i;
		frame();
		for (int l = 0; l < 4; l++) CHECK((at(l, 0)->bg == FACE_DIFF_ADD_BG) == (l == i));
	}
	/* the text after a line's end: moved, another text, another colour */
	e.buf->bgs = NULL, e.buf->eol = eol;
	for (int i = 0; i < 8; i++) {
		marked = i / 4, note = (VirtText){ i & 1 ? "x" : "y", i & 2 ? FACE_COMMENT : FACE_DIAG_WARN };
		frame();
		for (int l = 0; l < 2; l++) CHECK(*grid_text(at(l, 3)) == (l == marked ? *note.s : ' ') && (l != marked || at(l, 3)->face == note.face));
	}
	close_text();

	/* 'hlsearch': a search set from the last line lights line 3, which
	   is not the cursor's line in either frame */
	open_text(".txt", "ab\nxy\nab\nzz\n", 10, 30);
	keys("G");
	CHECK(at(2, 0)->bg != FACE_SEARCH);
	keys("/ab\n");
	CHECK(e.win->line == 0 && at(2, 0)->bg == FACE_SEARCH && at(2, 1)->bg == FACE_SEARCH);
	/* and moved on the line: as many matches as before */
	keys("/b\n");
	CHECK(at(2, 0)->bg != FACE_SEARCH && at(2, 1)->bg == FACE_SEARCH);
	close_text();

	/* the kind of Visual mode: with $ a linewise and a block area give an
	   empty middle line the same columns, but only the linewise one
	   inverts its line-end cell (win_update()'s w_old_visual_mode) */
	open_text(".txt", "abc\n\ndef\nxyz\n", 10, 30);
	keys("Vjj$");
	CHECK(at(1, 0)->bg == FACE_VISUAL);
	keys("Q");
	CHECK(e.ks.visual == 22 && at(1, 0)->bg != FACE_VISUAL);
	keys("V");
	CHECK(at(1, 0)->bg == FACE_VISUAL);
	keys("E");
	close_text();

	/* an underline arriving (here the Lean abbreviation's, as a
	   diagnostic's) on a line the cursor is not on, moving, and going */
	open_text(".txt", "ab\ncd\nef\n", 10, 30);
	e.under.b = e.buf, e.under.a = 3, e.under.z = 5;
	frame();
	CHECK(at(1, 0)->ul == FACE_MARKUP_UNDERLINE && at(1, 1)->ul == FACE_MARKUP_UNDERLINE);
	e.under.a = 4;
	frame();
	CHECK(!at(1, 0)->ul && at(1, 1)->ul == FACE_MARKUP_UNDERLINE);
	e.under.b = NULL;
	frame();
	CHECK(!at(1, 0)->ul);
	close_text();

	/* conceal: 'conceallevel' set while the line stays (SPC u p) */
	open_text(".org", "* h\na \\alpha c\nzz\n", 10, 30);
	keys("G");
	CHECK(*grid_text(at(1, 2)) == 0xce);
	e.win->conceal = 0;
	frame();
	CHECK(*grid_text(at(1, 2)) == '\\');
	e.win->conceal = 2;
	frame();
	CHECK(*grid_text(at(1, 2)) == 0xce);
	/* the cursor on a concealed line ('concealcursor' n): its place
	   comes from the cursor's column, which no other input shows (no
	   'hlsearch' match on the line: CurSearch would show it) */
	e.buf->concealcursor = "n";
	keys("k0");
	int c0 = g.ccol;
	keys("W");
	keys("W");
	CHECK(e.win->line == 1 && e.win->col == 9 && g.ccol == c0 + 4);
	close_text();

	/* render-markdown: drawn in Normal mode, raw in Insert mode, on a
	   line the cursor is not on */
	open_text(".md", "# head\n\ntext\n", 10, 30);
	keys("G");
	CHECK(*grid_text(at(0, 0)) != '#');
	keys("i");
	CHECK(*grid_text(at(0, 0)) == '#');
	keys("E");
	CHECK(*grid_text(at(0, 0)) != '#');
	close_text();

	/* the top line from skipcol: its "<<<", over the number column, in
	   two frames alike, in the window above, whose cursor line it is
	   while the cursor is in the one below */
	open_text(".txt", "0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz\nb\n", 10, 20);
	core_set_wrap(&e, 1);
	keys("$\x17s\x17jj");
	frame();
	const Win *o = e.wins == e.win ? e.wins->next : e.wins;
	CHECK(o != e.win && o->skipcol && e.win->line == 1);
	CHECK(*grid_text(&g.c[o->y * g.cols + o->x + win_numw(o) - 1]) == '<');
	close_text();

	/* the extra cursors: one placed on a line the cursor then leaves,
	   then cleared (CTRL-L) while the line stays */
	open_text(".txt", "ab\nab\nab\n", 10, 30);
	keys("j");
	keys_feed(&e, 'Q', 0);
	keys("j");
	frame();
	CHECK(e.win->line == 2 && at(1, 0)->bg == FACE_CUR_SEARCH);
	keys("\x0c");
	CHECK(!e.buf->mc.n && at(1, 0)->bg != FACE_CUR_SEARCH);
	close_text();
	/* and one moved along such a line between two frames (Q off, Q on a
	   column over) */
	open_text(".txt", "abcd\nabcd\nabcd\nabcd\n", 10, 30);
	keys("j");
	keys_feed(&e, 'Q', 0);
	keys("jj");
	CHECK(at(1, 0)->bg == FACE_CUR_SEARCH);
	for (const char *k = "kkQlQjj"; *k; k++) keys_feed(&e, *k, 0);
	frame();
	CHECK(e.win->line == 3 && at(1, 0)->bg != FACE_CUR_SEARCH && at(1, 1)->bg == FACE_CUR_SEARCH);
	close_text();

	/* 'redrawtime': the frame's time for a window's matches (2 s) runs
	   out within the memo's draw (the clock jumps 3 s at its third
	   reading, while matching) but not within the check's second draw,
	   so the two draws light different lines; the check leaves such a
	   frame alone (keys_hl_late()), since neither shows a stale line */
	open_text(".txt", "aaaaaaaaaaaaaaab\naaaaaaaaaaaaaaab\naaaaaaaaaaaaaaab\nx\n", 10, 40);
	keys("G/\\(a*\\)*c\\|b\n");
	CHECK(at(1, 15)->bg == FACE_SEARCH && at(2, 15)->bg == FACE_SEARCH);
	jump_at = 3;
	frame();
	CHECK(!jump_at && at(2, 15)->bg != FACE_SEARCH);
	/* keys_hl_late() says so once: a window's matches from its top,
	   the clock jumping while they are searched for */
	size_t ms, mz;
	jump_at = 2;
	keys_hl(&e, e.win, e.win->top, 0, &ms, &mz);
	CHECK(!jump_at && keys_hl_late() == 1 && keys_hl_late() == 0);
	/* a frame as slow but whose matches keep their time (the clock jumps
	   before the frame's deadline is set) is compared, and lights all */
	keys("gg");
	jump_at = 1;
	frame();
	CHECK(!jump_at && at(1, 15)->bg == FACE_SEARCH && at(2, 15)->bg == FACE_SEARCH);
	/* and keys_hl_late() says 0 for matches that kept their time: lines
	   searched to their ends while the clock jumps after the frame's
	   deadline is set, and a search that gives up at its step limit
	   ('maxmempattern'), not its time, while the clock stands still */
	keys("/b\n");
	keys_hl_late();
	jump_at = 2;
	for (size_t l = 0; l < 4; l++) keys_hl(&e, e.win, l, 0, &ms, &mz);
	jump_at = 0;
	CHECK(keys_hl_late() == 0);
	close_text();
	open_text(".txt", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n", 10, 60);
	frozen = 1;
	for (const char *k = "/\\(a*\\)*c\\|b"; *k; k++) keys_feed(&e, *k, 1);
	keys_feed(&e, KEY_ENTER, 0);   /* no frame: each would search for a while */
	keys_hl_late();
	CHECK(!keys_hl(&e, e.win, 0, 0, &ms, &mz));
	frozen = 0;
	CHECK(keys_hl_late() == 0);
	close_text();

	/* a frame drawn again is the same frame: Insert mode's cursor past the
	   end of a line that fills the window keeps the row it needs below
	   (fuzz_core; Neovim's Backspace moves it back), and gives it up after */
	char fill[256] = "";
	open_text(".txt", "", 5, 20);
	core_set_wrap(&e, 1);
	int w1 = e.win->w - win_numw(e.win), n = w1 * e.win->h;
	memset(fill, 'x', (size_t)n);
	CHECK(n > 0 && n < 200 && !core_edit(&e, 0, 0, fill, (size_t)n));
	for (const char *k = "AyDDDD"; *k; k++) {   /* D: Backspace, then the same frame thrice */
		if (*k == 'D' && k[-1] != 'D') keys_feed(&e, KEY_BS, 0);
		else if (*k != 'D') keys_feed(&e, (unsigned char)*k, 0);
		frame();
		CHECK(e.win->skipcol == (size_t)w1 && g.crow == e.win->y + e.win->h - 1);
	}
	keys("E");
	CHECK(!e.win->skipcol && g.crow == e.win->y + e.win->h - 1);
	/* two rows more, cut back by CTRL-W: one row skipped, not both (PR 354's review) */
	memset(fill, 'z', (size_t)(2 * w1 - 2));
	CHECK(!core_edit(&e, (size_t)n - 1, 1, " ", 1) && !core_edit(&e, (size_t)n, 0, fill, (size_t)(2 * w1 - 2)));
	for (const char *k = "A\x17" "D"; *k; k++) {
		if (*k != 'D') keys_feed(&e, *k, 0);
		frame();
		CHECK(e.win->skipcol == (size_t)w1 * (*k == 'A' ? 2 : 1) && g.crow == e.win->y + e.win->h - 1);
	}
	keys("E");
	close_text();

	printf("test_core_memo: 14 cases, each line drawn anew\n");
	return 0;
}
