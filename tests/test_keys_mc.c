/* requirements (design/FEATURES.md): F3.7 */
/* Multiple cursors (src/keys/mc.c).  tools/conform.py --mc compares them
   with Neovim 0.13's on random keys (tests/conform-mc-recorded.json, which
   make test replays); this tests what it cannot: Davy's own <C-n>, which
   is my-nvim's (lua/config/core/multicursor.lua: a cursor at the word,
   the word the search, n), with that config's own expectations on "foo
   bar foo baz foo", one undo step for a cascade, and the drawing. */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "../src/keys/k.h"
#include "loop.h"
#include "paste.h"

static Editor e;

static void feed(const char *s)
{
	for (; *s; s++) keys_input(&e, *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}

static int is(const char *text, size_t col, long cursors)
{
	char b[64];
	size_t n = text_read(e.buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	long k = (long)(e.buf->mc.n / sizeof(MCursor));
	if (strcmp(b, text) || e.win->col != col || k != cursors)
		fprintf(stderr, "[%s] col %zu, %ld cursors; want [%s] col %zu, %ld\n", b, e.win->col, k, text, col, cursors);
	return !strcmp(b, text) && e.win->col == col && k == cursors;
}

/* the buffer holds text alone, no cursors, the cursor on its start */
static void fresh(const char *text)
{
	feed("\x0cggdGi");
	feed(text);
	feed("\x1bgg0");
}

static int clips;
static int clip(const char *t, size_t n) { (void)t, (void)n; clips++; return 0; }

/* a press at column a of the first line, a drag to b (none where it is), a release */
static void drag(int a, int b)
{
	keys_feed(&e, key_mouse(KEY_MOUSE_LEFT, 0, a), 0);
	if (b != a) keys_feed(&e, key_mouse(KEY_MOUSE_DRAG, 0, b), 0);
	keys_feed(&e, key_mouse(KEY_MOUSE_RELEASE, 0, b), 0);
}

static size_t cursor(long i) { return ((const MCursor *)e.buf->mc.s)[i].at; }

int main(void)
{
	char path[] = "/tmp/keys_mcXXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "foo bar foo baz foo\n", 20) == 20 && !close(fd));
	CHECK(!core_open(&e, path));

	/* <C-n><C-n>ciwX<Esc>: "X bar X baz X" (my-nvim's test) */
	feed("\x0e\x0e");
	CHECK(is("foo bar foo baz foo\n", 16, 2));
	feed("ciwX\x1b");
	CHECK(is("X bar X baz X\n", 12, 2));
	/* one undo step takes all three back, and the cursors where they were */
	feed("u");
	CHECK(is("foo bar foo baz foo\n", 16, 2));
	const MCursor *c = (const MCursor *)e.buf->mc.s;
	CHECK(c[0].at == 0 && c[1].at == 8);
	/* redo: the cursors where the cascade left them */
	feed("\x12");
	c = (const MCursor *)e.buf->mc.s;
	CHECK(is("X bar X baz X\n", 12, 2) && c[0].at == 0 && c[1].at == 6);
	feed("u\x0c");
	CHECK(is("foo bar foo baz foo\n", 16, 0));

	/* <C-n>ciwX<Esc> from the first: "X bar X baz foo" */
	feed("0\x0e");
	CHECK(is("foo bar foo baz foo\n", 8, 1));
	feed("ciwX\x1b");
	CHECK(is("X bar X baz foo\n", 6, 1));

	/* a cursor draws in CurSearch (hl-MCursor), the primary does not */
	static Grid g;
	CHECK(!grid_resize(&g, e.rows, e.cols));
	core_draw(&e, NULL, &g);
	int cs = 0, at = -1;
	for (int x = 0; x < g.cols; x++)
		if (g.c[x].bg == FACE_CUR_SEARCH) cs++, at = x;
	CHECK(cs == 1 && *grid_text(&g.c[at]) == 'X' && at < 6);
	/* one past a line's end (an extmark there: Q cannot place it) in the
	   cell after it (mcursor.lua's display_win()) */
	feed("\x0c");
	MCursor m = { 15, 1 };
	CHECK(!str_add(&e.buf->mc, (const char *)&m, sizeof m));
	grid_clear(&g);
	core_draw(&e, NULL, &g);
	cs = 0;
	for (int x = 0; x < g.cols; x++)
		if (g.c[x].bg == FACE_CUR_SEARCH) cs++, at = x;
	CHECK(cs == 1 && at > 0 && *grid_text(&g.c[at - 1]) == 'o');
	/* nor in a cell another character's cursor takes: one on the first
	   character past the window's right edge, which a line drawn no
	   further than that edge (nowrap) does not show */
	feed("\x0c");
	static char lng[301];
	static int cell[300];
	memset(lng, 'a', 300);
	fresh(lng);
	for (m.at = 0; m.at < 300; m.at++) {
		e.buf->mc.n = 0;
		CHECK(!str_add(&e.buf->mc, (const char *)&m, sizeof m));
		grid_clear(&g);
		core_draw(&e, NULL, &g);
		cell[m.at] = -1;
		for (int x = 0; x < g.rows * g.cols; x++)
			if (g.c[x].bg == FACE_CUR_SEARCH) {
				CHECK(cell[m.at] < 0);
				cell[m.at] = x;
			}
		for (size_t j = 0; j < m.at; j++) CHECK(cell[m.at] < 0 || cell[j] != cell[m.at]);
	}
	CHECK(cell[0] >= 0 && cell[299] < 0);
	e.buf->mc.n = 0;
	grid_free(&g);

	/* what Neovim 0.13 does, measured with tools/conform.py's harness (one
	   run each; the random cases seldom meet them) */
	/* two cursors an edit puts on one place: the one that was first on the
	   lines stays (mc_cleanup(): the marktree's order), here the overlap,
	   whose command is not replayed: one line goes */
	fresh("ab\nab\ncd\nef");
	feed("jQkQdd");
	CHECK(is("ab\ncd\nef\n", 0, 1) && cursor(0) == 0);
	/* and here the other: it runs dk at the top, which fails, and goes
	   as it is on the primary's place */
	fresh("ab\nab\ncd\nef");
	feed("jQkQjdk");
	CHECK(is("cd\nef\n", 0, 0));
	/* the cursor the primary stood on goes where its edit left the
	   primary before the others run: dd keeps the column, the extmark
	   goes to the line's start, where the other cursor's dd ends */
	fresh("ab\ncd }\nefghij");
	feed("Q]}Qdd");
	CHECK(is("efghij\n", 3, 2) && cursor(0) == 0 && cursor(1) == 3);
	/* and the one a replay moved there goes before those there: the
	   first placed one's dd (on the second line) runs first, the other's
	   keeps its column, ending where the first went; it stays, as undo
	   shows */
	fresh("ab\ncd\nef\ngh\nij\nkl");
	feed("jlQkQ4jdd");
	CHECK(is("ef\ngh\nkl\n", 1, 1) && cursor(0) == 1);
	feed("u");
	CHECK(is("ab\ncd\nef\ngh\nij\nkl\n", 1, 1) && cursor(0) == 1);
	/* an insert that typed nothing: the cursor the primary stood on
	   follows it, as Esc moved it */
	fresh("foo bar");
	feed("wQi\x1b");
	CHECK(is("foo bar\n", 3, 1) && cursor(0) == 3);
	/* every replay starts from the registers the primary's command left
	   (Neovim: each cursor's own, the same here), not those the replay
	   before it left: "Plyl" pastes "a" at each */
	fresh("Plyl\na b c");
	feed("\"qy$ddylwQwQ0@q");
	CHECK(is("aa ab ac\n", 1, 2) && cursor(0) == 4 && cursor(1) == 7);
	/* undo puts a cursor back before one placed after the edit: the
	   cursors stay in place order (Neovim: cursors at 1:0 and 1:2) */
	fresh("ab cd\nef");
	feed("QjAx\x1bkQu");
	CHECK(is("ab cd\nef\n", 1, 2) && cursor(0) == 0 && cursor(1) == 2);
	/* a Visual command runs again as typed, its text object at each
	   cursor (Neovim: "foo " three times; the redo buffer would delete
	   one character at the others) */
	fresh("foo bar\nfoo bar\nfoo bar");
	feed("wQjQjviwd");
	CHECK(is("foo \nfoo \nfoo \n", 3, 2));
	fresh("foo foo foo");
	feed("QwQwviwU");
	CHECK(is("FOO FOO FOO\n", 8, 2));

	/* a replay that closes its window ends the cascade, in the window
	   and buffer it went to (it read the other buffer's cursors) */
	char other[] = "/tmp/keys_mc_oXXXXXX";
	int fo = mkstemp(other);
	CHECK(fo >= 0 && write(fo, "other\n", 6) == 6 && !close(fo));
	fresh("foo bar\nfoo bar\nfoo bar");
	char k[128];
	snprintf(k, sizeof k, "\x17s\x17s:e %s\r\x17wqqx\x17" "cqu\x17sQjQ@q", other);
	feed(k);
	CHECK(!strcmp(e.buf->path, other) && e.buf->mc.n == 0);

	/* the sandbox gives the primary back its own: the Visual marks (the
	   last replay's are on line 2), the Insert mark, the view's top line,
	   the column j keeps; the clipboard is written once */
	fresh("foo bar\nfoo bar\nfoo bar");
	feed("wQjQjviwdgg`<");
	CHECK(e.win->line == 2);
	fresh("foo bar\nfoo bar\nfoo bar");
	feed("wQjQjciwX\x1bgg`^");
	CHECK(e.win->line == 2 && e.win->col == 4);
	/* "q xj: the replay's j on the last line fails, the primary's j keeps
	   column 4 from line 1 over "ab" (Neovim: 3:4) */
	fresh("xj\nabcdefgh\nab\nabcdefgh\nabcdefgh");
	feed("\"qy$dd3jQgg5|@qj");
	CHECK(is("abcdfgh\nab\nabcdefgh\nbcdefgh\n", 4, 1) && e.win->line == 2);
	/* "q xzt: each replay scrolls its own line to the top; the primary
	   keeps its own zt (Neovim: line('w0') 94 in a 24-row window) */
	fresh("xzt");
	feed("\"qy$");
	for (int i = 0; i < 99; i++) feed("ox\x1b");
	feed("ggQG");
	size_t top = e.win->top;
	CHECK(top > 50);
	feed("@q");
	CHECK(e.win->top == 93 && e.win->line == 99);
	/* a replay whose register beeps (CTRL-O fz finds no z) leaves Insert
	   mode open: Esc ends it, as feedkeys(…, "x") does (Neovim: the
	   primary stays at col 2, the x after it deletes at both) */
	fresh("xa\x16\x0f" "fzX\x16\x1b\nabzz\ncd");
	feed("\"qy$jjQk@q");
	CHECK(is("xa\x0f" "fzX\x1b\nbzXz\nd\n", 2, 1));
	feed("x");
	CHECK(is("xa\x0f" "fzX\x1b\nbzz\n\n", 2, 1));
	fresh("ab\ncd");
	clips = 0, e.clip_set = clip;
	feed("Qjx");
	CHECK(clips == 1);
	e.clip_set = NULL;

	/* a command that went to another buffer, edited there: its cursors
	   are not the other buffer's (one x there) */
	char third[] = "/tmp/keys_mc_tXXXXXX";
	int ft = mkstemp(third);
	CHECK(ft >= 0 && write(ft, "other\n", 6) == 6 && !close(ft));
	snprintf(k, sizeof k, ":e %s\x16\rx", third);   /* "q: that, in one command */
	fresh(k);
	feed("0\"qy$");
	fresh("ab");
	snprintf(k, sizeof k, ":w\r:e %s\rlQ:e %s\rlQ0@q", third, path);
	feed(k);
	CHECK(!strcmp(e.buf->path, third) && text_len(e.buf->text) == 5 && e.buf->mc.n == sizeof(MCursor) && !e.buf->mclast.n);
	unlink(third);
	snprintf(k, sizeof k, ":e! %s\r", path);
	feed(k);

	/* Q, gQ and ]C [C as Neovim 0.13 has them: 3Q, Q and gQ in a
	   recording refused; gQ only on lines that are still there; ]C sets
	   the jump mark; d[C refused while cursors are (all measured) */
	fresh("a\nb\nc");
	feed("3Q");
	CHECK(is("a\nb\nc\n", 0, 0));
	feed("qaQq");
	CHECK(is("a\nb\nc\n", 0, 0));
	feed("Q\x0cqagQq");
	CHECK(is("a\nb\nc\n", 0, 0));
	fresh("a\nb\nc");
	feed("GQ\x0ckdjgQ");
	CHECK(is("a\n", 0, 0));
	fresh("a\nb\nc");
	feed("QG]C``");
	CHECK(e.win->line == 2);
	feed("d[C");
	CHECK(is("a\nb\nc\n", 0, 1) && e.win->line == 2);
	/* ]C from a line's end puts the cursor back on its last character */
	fresh("ab");
	feed("$Q\x0cx[C");
	CHECK(is("a\n", 0, 0) && e.win->col == 0);

	/* <C-n>: with no word on the line the string, escaped as * escapes it
	   (no \< \>: "." is no word), and a new pattern searches with no
	   offset */
	fresh(".. ,, ..");
	feed("\x0e");
	CHECK(is(".. ,, ..\n", 6, 1));
	fresh("foo x\nfoo y\nfoo z");
	feed("/foo/e\r\x0cgg\x0e");
	CHECK(e.win->line == 1 && e.win->col == 0);

	/* a replay's keys that leave Insert or Visual mode or an operator
	   open are ended there, as feedkeys(…, "x") ends them, before the
	   next cursor's replay */
	fresh("ab");
	static const int kv[][2] = { { 'i', 'x' }, { 'v', 'l' }, { 'd', '2' } };
	for (int i = 0; i < 3; i++) {
		keys_run(kv[i], 2, i == 1);
		CHECK(e.mode == MODE_NORMAL && !VIsual_active && !normal_pending());
	}
	/* a replay that the register's own beep leaves in Insert mode is
	   ended there, as feedkeys() ends it (measured) */
	fresh("i\nab\ncd");
	feed("\"qylddQjl@q\x7f\x1b");
	CHECK(is("ab\nd\n", 0, 1) && e.mode == MODE_NORMAL);

	/* an error message ends the macro at its own cursor only */
	fresh("abcd\nabcd\nabcd\nabcd");
	feed("qqx:s/zz/y/\rxqjQjQj@q");
	CHECK(is("cd\nbcd\nbcd\nbcd\n", 0, 2));

	/* Ctrl-C stops the command at the cursors it has not reached */
	fresh("ab\nab");
	feed("Qjv");
	loop_int = 1;
	feed("~");
	loop_int = 0;
	CHECK(is("ab\nAb\n", 0, 1));

	/* the register "" uses is the primary's: its d} took a line (1), the
	   replay's a word ("-); Neovim's CTRL-L would join each cursor's own
	   registers into the primary's (mc_reg_gather(), not built) */
	fresh("a\n\nb c");
	feed("jjwQggd}\x0cp");
	CHECK(is("\na\nb \n", 0, 0) && e.win->line == 1);

	/* a Visual command at a cursor runs as typed: its j fails on the last
	   line and d still deletes the one character (Neovim: both lines
	   empty) */
	fresh("a\nb\nc");
	feed("jjQggvjd");
	CHECK(is("\n\n", 0, 1) && e.mode == MODE_NORMAL);

	/* a paste: in Insert mode at each cursor; in Normal and Visual mode at
	   the primary only, and a cursor where it goes in ends up after it */
	fresh("ab\nab");
	feed("Qji");
	paste(&e, "X\nY");
	feed("z\x1b");
	CHECK(is("X\nYzab\nX\nYzab\n", 1, 1));
	fresh("ab\nab");
	feed("Qj");
	paste(&e, "X");
	CHECK(is("ab\naXb\n", 1, 1));
	feed("V");
	paste(&e, "X");
	CHECK(is("ab\nX\n", 0, 1));
	fresh("ab");
	feed("o\x1bQ");
	paste(&e, "X\nY\n");
	CHECK(is("ab\nX\nY\n\n", 0, 1) && cursor(0) == 7);

	/* a reload and a buffer filled anew drop the cursors */
	fresh("ab");
	feed("Q:e!\r");
	CHECK(e.buf->mc.n == 0);
	feed("Q");
	e.buf->id.exists = 0;   /* as a buffer no file is read into: a file's is never filled */
	core_buf_fill(&e, e.buf, "x\n", 2, 0);
	CHECK(e.buf->mc.n == 0);

	unlink(other);
	unlink(path);
	/* the column j keeps is the primary's after a cascade: its dj put
	   it on a shorter line, to be taken as it is (set_curswant), where
	   the replay's dj beeped on the last line and kept its own column
	   (review of PR 257, rv20) */
	fresh("abcdef\nabcdef\nxy\nabcdefgh");
	feed("GQgg6|djj");
	CHECK(e.win->line == 1 && e.win->col == 1);
	/* <C-n> on a place that has a cursor adds none there (rv28) */
	fresh("foo bar foo");
	feed("Q\x0e");
	CHECK(is("foo bar foo\n", 8, 1));

	/* Insert mode (mc_ins_cascade()): the command that began it runs at
	   every cursor at once, what is typed shows there as it is typed, a
	   BS runs there as it is typed, the rest at Esc; one undo step */
	fresh("ab\nab");
	feed("QjAxy");
	CHECK(is("abxy\nabxy\n", 4, 1) && e.mode == MODE_INSERT);
	feed("\x7f");
	CHECK(is("abx\nabx\n", 3, 1) && e.mode == MODE_INSERT);
	feed("\x1b");
	CHECK(is("abx\nabx\n", 2, 1) && cursor(0) == 2);
	feed("u");
	CHECK(is("ab\nab\n", 1, 1));
	/* C stuffs c$, which runs before the replay's Esc */
	fresh("ab\nab");
	feed("QjlCx\x1b");
	CHECK(is("x\nax\n", 1, 1));
	/* two cursors the command meets on one place merge before the text */
	fresh("ab");
	feed("QlIx\x1b");
	CHECK(is("xab\n", 0, 0));
	/* an autoindent the replay's Esc would take: the command runs once
	   text is typed, and its Esc keeps the indent there */
	fresh("  a\nb");   /* autoindent types the second one's */
	feed("QjoX\x1b");
	CHECK(is("  a\n  X\n  b\n  X\n", 2, 1) && e.win->line == 3);
	/* a replayed BS joins lines only if the primary's did */
	fresh("xa\nb");
	feed("jQkli\x7f\x1b");
	CHECK(is("a\nb\n", 0, 1));
	/* a counted change runs whole at Esc: 3S on the one line left beeps
	   at the cursor, which stays (atom_ins_start()'s count) */
	fresh("  ab\n");
	feed("Qg_3S0\x1b");
	CHECK(is("  0\n", 2, 1) && cursor(0) == 0);
	/* a cursor the Enter splits its line at goes with the text after it */
	fresh("abcd");
	feed("$Q0i\r");
	CHECK(is("\nabc\nd\n", 0, 1) && cursor(0) == 5);
	/* CTRL-O ends the insert at the cursors as Esc does; its command does
	   not run there, and the insert it returns to does only after a
	   command that edited (measured, Neovim 0.13) */
	feed("\x1b");
	fresh("abc d\nabc d");
	feed("QjAx\x0f" "dby\x1b");
	CHECK(is("abc dyx\nabc xy\n", 5, 1) && cursor(0) == 5);
	fresh("abc d\nabc d");
	feed("QjIx\x0f" "ly\x0f" "xz\x1b");
	CHECK(is("zxabc d\nxayzc d\n", 3, 1) && cursor(0) == 0);
	fresh("ab\nab\nab");
	feed("QjQjAx\x0fQy\x1b");
	CHECK(is("abx\nabx\nabxy\n", 3, 3));
	/* the cursors dropped while the insert runs end it there */
	fresh("ab\nab");
	feed("QjAx");
	e.buf->id.exists = 0;
	core_buf_fill(&e, e.buf, "x\n", 2, 0);
	feed("y\x1b");
	CHECK(!e.buf->mc.n && !e.buf->mclast.n && e.mode == MODE_NORMAL);
	/* CTRL-R and CTRL-G run at the cursors with the key after them */
	fresh("ab\nab");
	feed("yiwQjAx\x12" "0y\x1b");
	CHECK(is("abxaby\nabxaby\n", 5, 1) && cursor(0) == 5);
	fresh("ab\nab");
	feed("QjAx\x07uy\x7f\x1b");
	CHECK(is("abx\nabx\n", 2, 1) && cursor(0) == 2);
	/* CTRL-A inserts at the cursors what it inserted at the primary */
	fresh("ab\nab");
	feed("iz\x1bQjAx\x01\x01y\x1b");
	CHECK(is("zabxy\nabxy\n", 3, 1) && cursor(0) == 4);
	/* a click: what was typed before it stays at the cursors, and what
	   follows goes there and at the click (mc_ins_cascade_restart()) */
	fresh("ab\nab\nab");
	feed("QjQjAx");
	keys_feed(&e, key_mouse(KEY_MOUSE_LEFT, 0, 4), 0);
	keys_feed(&e, key_mouse(KEY_MOUSE_RELEASE, 0, 4), 0);
	feed("y\x1b");
	CHECK(is("yabxy\nabxy\nabx\n", 0, 2));
	/* a drag ends the insert, whose text stays at every cursor (Neovim
	   0.13 loses it at the first), and begins a selection, which starts
	   on the text: at the cursor the Tab is narrower than it was shown */
	fresh("abc\nefgh");
	feed("QjA\tx");
	drag(11, 4);
	CHECK(is("abc x\nefgh    x\n", 0, 1) && cursor(0) == 4);
	feed("o");
	CHECK(e.win->col == 4);
	feed("\x1b\x1b");
	/* and keeps to the text selected, after what the insert put there */
	fresh("abcd\nefgh");
	feed("QjIxy");
	drag(8, 9);
	feed("d");
	CHECK(is("xyab\nxyefgh\n", 4, 1));
	feed("\x1b");
	/* both ends in text just typed at a cursor: what showed selected */
	fresh("ab cd ef gh");
	feed("QwQwiXY");
	drag(4, 9);
	feed("~\x1b");
	CHECK(is("xyAB xYcd XYef gh\n", 0, e.buf->mc.n / sizeof(MCursor)));
	fresh("ab cd ef gh");
	feed("QwQwiXY");
	drag(13, 10);
	feed("~\x1b");
	CHECK(is("XYab XyCD XYef gh\n", 5, e.buf->mc.n / sizeof(MCursor)));
	/* an insert from Visual mode runs whole at the cursors then: a double
	   click on the character the cursor is at, so that nothing moves */
	fresh("a b\nd e\ng h");
	feed("QjQjvcX");
	drag(6, 6);
	drag(6, 6);
	feed("\x1bW\x1b");
	CHECK(is("X Wb\nX e\nX h\n", 2, 2) && cursor(0) == 0 && cursor(1) == 5);
	/* which leaves the text selected, wherever it goes */
	fresh("abcd\nefgh");
	feed("QjvcXY");
	drag(7, 6);
	feed("d\x1b");
	CHECK(is("XYb\nXYfgh\n", 2, 1));
	/* a click that CTRL-G took is none of its keys: with nothing else
	   typed since CTRL-O there is none to drop */
	fresh("a b\nd e");
	feed("QjR\x0f");
	drag(5, 5);
	feed("\x07");
	drag(6, 6);
	feed("\x1b");
	CHECK(e.mode == MODE_NORMAL);
	/* CTRL-G u never reaches the cursors: their text before it is in the
	   undo step before it */
	fresh("ab\nab");
	feed("QjAx\x07uy\x1bu");
	CHECK(is("abx\nabx\n", 2, 1));
	feed("u");
	CHECK(is("ab\nab\n", e.win->col, 1));
	/* an arrow key moves the insertion point at the cursors too */
	fresh("ab\nab");
	feed("QjAx");
	keys_feed(&e, KEY_LEFT, 0);
	feed("y");
	CHECK(is("abyx\nabyx\n", 3, 1) && cursor(0) == 3);
	feed("\x1b");
	/* one that did nothing at the primary runs at no cursor */
	static const int noop[] = { KEY_LEFT, KEY_UP, KEY_BS, 23, 21 };
	for (int i = 0; i < 5; i++) {
		fresh("ab\nab");
		feed("jlQk0i");
		keys_feed(&e, noop[i], 0);
		feed("x\x1b");
		CHECK(is("xab\naxb\n", 0, 1));
	}
	/* a cursor the cascade brings to the primary's place goes, the
	   overlap too once another one is there (mc_cleanup()'s order) */
	fresh("abcdef");
	feed("llllQ0lQ]CCC\x1b");
	CHECK(is("aC\n", 1, 0));
	/* an insert a register began, or one from Visual mode, runs whole at
	   the cursors at its end, as typed */
	fresh("ix\nab\nab");
	feed("\"qyiwjQj@qy\x1b");
	CHECK(is("ix\nxyab\nxyab\n", 1, 1) && cursor(0) == 4);
	fresh("ab\nab");
	feed("QjvlcX\x1b");
	CHECK(is("X\nX\n", 0, 1) && cursor(0) == 0);
	/* a block insert runs whole at each cursor, as one from a register
	   does: a CTRL-W in it deletes what the register inserted */
	fresh("ab\nab\nab\nab");
	feed("Qjj\x16jIx\x1b");
	CHECK(is("xab\nxab\nxab\nxab\n", 0, 1));
	fresh("Ax\nabc\nabc");
	feed("\"qyiwjQjl@qy\x17");
	CHECK(is("Ax\nabc\nabc\n", e.win->col, 1));
	feed("\x1b");
	/* CTRL-C ends it at the cursors as Esc does */
	fresh("ab\nab");
	feed("QjAx\x03");
	CHECK(is("abx\nabx\n", 2, 1) && cursor(0) == 2);
	/* a cursor whose arrow key beeps after the entry stays */
	fresh("abc\nabc");
	feed("Qjlli");
	keys_feed(&e, KEY_LEFT, 0);
	feed("y\x1b");
	CHECK(is("yabc\naybc\n", 1, 1) && cursor(0) == 0);
	/* undo puts the primary where it was, whichever line a cursor is on */
	fresh("ab\nab");
	feed("jQkAx\x1bu");
	CHECK(is("ab\nab\n", e.win->col, 1) && e.win->line == 0);

	/* zq{motion} (part 3; tools/conform.py --mc compares the rest):
	   Davy's SPC M is zq*, a cursor at every match of the word; its steps
	   say nothing (no "search hit BOTTOM") and show the matches no more
	   (:nohlsearch), and the primary's gv selects its own match */
	fresh("foo bar foo\nfoo");
	feed("2w M");   /* around the end to the first */
	CHECK(is("foo bar foo\nfoo\n", 8, 3) && !strcmp(e.msg, "/\\<foo\\>") && no_hlsearch);
	fresh("foo bar foo\nfoo");
	feed(" M");
	CHECK(is("foo bar foo\nfoo\n", 0, 3) && !strcmp(e.msg, "/\\<foo\\>") && no_hlsearch);
	feed("\x0cgvd");
	CHECK(is(" bar foo\nfoo\n", 0, 0));

	return 0;
}
