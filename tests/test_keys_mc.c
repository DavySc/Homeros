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
	unlink(path);
	return 0;
}
