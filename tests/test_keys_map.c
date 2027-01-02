/* requirements (design/FEATURES.md): F1.1 F7.1 */
/* Davy's Normal-mode maps (FEATURES.md 4), fed through keys_input() as
   main.c feeds keys.  Neovim with nnoremap <Space>ff <Nop> and <Space>fg <Nop>
   on "abcb" (measured once, 2026-11-19, nvim --headless, feedkeys 'xt'):
   " x" gives "acb" at column 1, " fb" stays "abcb" at column 3, "  ffx"
   gives "acb" at column 1: a key that completes no map runs Space's own
   motion, then the keys, each checked for a map again.  (Here SPC ff opens
   a picker, which would take the x, so x comes after it closes; SPC x is
   Davy's diagnostics group, so a lone Space is tried with X.) */
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "kitten.h"
#include "loop.h"
#include "tools.h"

static void feed(Editor *e, const char *s)
{
	for (; *s; s++) keys_input(e, *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}

/* a picker opens in its Insert mode: Esc, then Esc closes it */
static int picked(Editor *e) { return tools_key(e, KEY_ESC) && tools_key(e, KEY_ESC) && !tools_key(e, KEY_ESC); }

static int at(Editor *e, const char *text, size_t col)
{
	char b[64];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	if (strcmp(b, text) || e->win->col != col) fprintf(stderr, "[%s] col %zu, want [%s] col %zu\n", b, e->win->col, text, col);
	return !strcmp(b, text) && e->win->col == col;
}

/* row r of g holds s */
static int row_has(const Grid *g, int r, const char *s)
{
	char b[512];
	size_t n = 0;
	for (int c = 0; c < g->cols; c++) {
		const Cell *x = &g->c[r * g->cols + c];
		memcpy(b + n, grid_text(x), x->len);
		n += x->len;
	}
	b[n] = 0;
	return strstr(b, s) != NULL;
}

static int face_at(const Grid *g, int r, int c) { return g->c[r * g->cols + c].face; }

/* draws the panel until it shows: the time it took, or -1 after 400 ms */
static long long wait_hint(Editor *e, Grid *g)
{
	long long t0 = loop_now();
	for (core_changed = 0; loop_now() - t0 < 400000000LL; loop_once(10)) {
		grid_clear(g);
		keys_draw(e, g);
		if (row_has(g, g->rows - 2, "<esc> close")) return core_changed ? loop_now() - t0 : -2;
	}
	return -1;
}

int main(void)
{
	/* outside any Git repository; SQL, whose SPC l, L and r the panel shows */
	char path[] = "/tmp/keys_mapXXXXXX.sql";
	int fd = mkstemps(path, 4);
	CHECK(fd >= 0 && write(fd, "abcb\n", 5) == 5 && !close(fd));
	static Editor e;
	CHECK(!core_open(&e, path));

	/* no map: Space's motion, then the keys */
	feed(&e, " X");
	CHECK(at(&e, "bcb\n", 0));
	feed(&e, "u0 fb");
	CHECK(at(&e, "abcb\n", 3));
	/* a lone operator or register is half typed too (keys.h): the keys
	   that follow go to it, not to a picker, git, SQL or snippets */
	feed(&e, "0d");
	CHECK(e.ks.pending);
	feed(&e, "\033\"a");
	CHECK(e.ks.pending);
	feed(&e, "\033");
	CHECK(!e.ks.pending && at(&e, "abcb\n", 0));
	feed(&e, "0  ");
	CHECK(e.ks.pending && at(&e, "abcb\n", 1));
	feed(&e, "ff");                            /* SPC ff is a picker */
	CHECK(picked(&e) && at(&e, "abcb\n", 1));
	feed(&e, "x");
	CHECK(at(&e, "acb\n", 1));

	/* the maps; a lone SPC waits (no 'timeoutlen', as with which-key) */
	feed(&e, " fg");
	CHECK(picked(&e) && !e.ks.pending);
	feed(&e, " gl");
	CHECK(!strcmp(e.msg, "Not in a Git repository"));
	/* - and SPC e: the file manager (tools.h), q back */
	Buf *before = e.buf;
	feed(&e, "-");
	CHECK(e.buf->path && !strncmp(e.buf->path, "oil://", 6));
	feed(&e, "q");
	CHECK(e.buf == before);
	feed(&e, " e");
	CHECK(e.buf->path && !strncmp(e.buf->path, "oil://", 6));
	feed(&e, "q");
	CHECK(e.buf == before);
	/* the save kitten's (my-nvim): <leader>uk turns it off and on, and
	   :KittenPaw plays it */
	feed(&e, " uk");
	CHECK(!strcmp(e.msg, "Kitten on save: off"));
	feed(&e, " uk");
	CHECK(!strcmp(e.msg, "Kitten on save: on"));
	/* SQL (package 22): SPC r opens the results split, :Connect opens the
	   connections picker (Esc shuts it), :Disconnect ends its session,
	   :Declare lists or sets its variables, :Compare runs on several (here
	   no results, no file and no session) */
	feed(&e, " r");
	CHECK(!strcmp(e.msg, "sql: no results yet (F5 runs the query)") && !e.ks.pending);
	feed(&e, ":Connect\r");
	CHECK(tools_key(&e, KEY_ESC) == 1 && tools_key(&e, KEY_ESC) == 1 && !tools_key(&e, KEY_ESC));   /* insert, then normal mode, then shut */
	feed(&e, ":Disconnect\r");
	CHECK(!strncmp(e.msg, "sql: ", 5));
	e.msg[0] = 0;
	feed(&e, ":Declare\r");
	CHECK(!strncmp(e.msg, "sql: ", 5));
	e.msg[0] = 0;
	feed(&e, ":Compare a\r");
	CHECK(!strncmp(e.msg, "sql: ", 5));
	feed(&e, " l");   /* SPC l and SPC L: the plans */
	CHECK(!strncmp(e.msg, "sql: ", 5) && !e.ks.pending);
	e.msg[0] = 0;
	feed(&e, " L");
	CHECK(!strncmp(e.msg, "sql: ", 5) && !e.ks.pending);
	feed(&e, ":Debug a.exe\r");   /* the debugger (package 23) */
	CHECK(!strncmp(e.msg, "debug: ", 7));
	Buf *here = e.buf;
	e.msg[0] = 0;
	feed(&e, ":Watch x\r");   /* its :Watch: Watch 1 shown below, the cursor staying, nothing said */
	CHECK(!e.msg[0] && e.buf == here && e.wins->next && !core_win_goto(&e, 'w', 2) && !core_close(&e, 1) && e.buf == here && !e.wins->next);
	feed(&e, ":Memory &x\r");   /* its :Memory: Memory 1 shown below, the cursor staying, nothing said */
	CHECK(!e.msg[0] && e.buf == here && e.wins->next && !core_win_goto(&e, 'w', 2) && !core_close(&e, 1) && e.buf == here && !e.wins->next);
	feed(&e, ":Memoryx\r");   /* no command of the debugger's */
	CHECK(e.msg[0] && !e.wins->next);
	e.msg[0] = 0;
	feed(&e, ":Disassembly\r");   /* its :Disassembly: the windows shown below, the cursor staying, nothing said */
	CHECK(!e.msg[0] && e.buf == here && e.wins->next && !core_win_goto(&e, 'w', 2) && !core_close(&e, 1) && e.buf == here && !e.wins->next);
	feed(&e, ":Disassembly x\r");   /* it takes nothing */
	CHECK(!strcmp(e.msg, "E488: Trailing characters: x") && !e.wins->next);
	feed(&e, ":Break\r");   /* its :Break alone: the breakpoints listed, here none */
	CHECK(strstr(e.msg, "no breakpoints"));
	feed(&e, ":Break iff\r");   /* its :Break if {expression} */
	CHECK(strstr(e.msg, ":Break if"));
	feed(&e, ":Breakx\r");   /* no command of the debugger's */
	CHECK(!strstr(e.msg, ":Break if") && !strstr(e.msg, "no breakpoints"));
	setenv("XDG_CONFIG_HOME", "/nonexistent", 1);
	feed(&e, ":Connect 127.0.0.1:1\r");
	CHECK(!strncmp(e.msg, "sql: 127.0.0.1:1", 16) && !strstr(e.msg, "no connections file"));   /* no file: a host */
	/* SPC i s, the snippet picker, also in Visual mode (around the area);
	   no other map there: Space is its motion */
	feed(&e, " is");
	CHECK(picked(&e));
	feed(&e, "0v is");
	CHECK(picked(&e) && e.ks.visual);
	feed(&e, "\0330v ff");
	CHECK(!tools_key(&e, KEY_ESC));
	feed(&e, "\0330v x");
	CHECK(at(&e, "b\n", 0));
	feed(&e, "u");
	/* z then a key past 255 (z<Up>): no fold command, a beep, nothing read
	   past nv_zet()'s table (fuzz_keys_all found it) */
	keys_input(&e, 'z', 1);
	keys_input(&e, KEY_UP, 0);
	CHECK(!e.ks.pending);
	/* SPC u p: 'conceallevel' 2 or 0 (Davy's org-toggle-pretty-entities) */
	e.win->conceal = 2;
	feed(&e, " up");
	CHECK(!e.win->conceal);
	feed(&e, " up");
	CHECK(e.win->conceal == 2);
	static Grid g;
	CHECK(!grid_resize(&g, 24, 80));
	feed(&e, ":KittenPaw\r");
	kitten_draw(&e, &g);
	int drawn = 0;
	for (int i = 0; i < 24 * 80; i++) drawn |= *grid_text(&g.c[i]) != ' ';
	CHECK(drawn);

	/* which-key's panel: typed fast, none; after 200 ms the keys after
	   the prefix in which-key's order (maps, then groups with +), above
	   the command line; <BS> goes up a level, <Esc> closes and runs
	   nothing (which-key.nvim's view.lua and state.lua) */
	feed(&e, " ");                             /* <c-d> typed fast is Vim's */
	keys_input(&e, 4, 0);
	CHECK(!e.ks.pending);
	feed(&e, " g");                            /* a NUL (Ctrl-Space) ends no map */
	keys_input(&e, 0, 0);
	feed(&e, "\0330 ");
	keys_draw(&e, &g);
	CHECK(!row_has(&g, 22, "SPC"));
	CHECK(wait_hint(&e, &g) >= 190000000LL);
	CHECK(row_has(&g, 22, "<esc> close  <bs> back") && !row_has(&g, 22, "scroll") && !row_has(&g, 23, "SPC"));
	CHECK(!row_has(&g, 11, "\xe2\x9e\x9c") && !row_has(&g, 21, "\xe2\x9e\x9c"));
	CHECK(row_has(&g, 12, "D \xe2\x9e\x9c Dashboard") && row_has(&g, 13, "e \xe2\x9e\x9c File manager") && row_has(&g, 14, "l \xe2\x9e\x9c SQL estimated plan") && row_has(&g, 15, "L \xe2\x9e\x9c SQL actual plan") && row_has(&g, 16, "M \xe2\x9e\x9c Multicursor: every match of word") && row_has(&g, 17, "r \xe2\x9e\x9c SQL results") && row_has(&g, 18, ", \xe2\x9e\x9c Buffers"));
	CHECK(row_has(&g, 19, "5 \xe2\x9e\x9c +frame") && row_has(&g, 20, "c \xe2\x9e\x9c +compile") && row_has(&g, 12, "f \xe2\x9e\x9c +find") && row_has(&g, 16, "m \xe2\x9e\x9c +SQL") && row_has(&g, 19, "u \xe2\x9e\x9c +toggle") && row_has(&g, 20, "x \xe2\x9e\x9c +diagnostics") && row_has(&g, 18, "s \xe2\x9e\x9c +search"));
	CHECK(face_at(&g, 12, 5) == FACE_NORMAL_FLOAT && face_at(&g, 12, 7) == FACE_WK_SEPARATOR && face_at(&g, 12, 9) == FACE_WK_DESC && face_at(&g, 12, 49) == FACE_WK_GROUP);
	CHECK(g.c[22 * 80 + 79].bg == FACE_NORMAL_FLOAT && g.c[11 * 80].bg == FACE_NORMAL_FLOAT && g.c[10 * 80].bg != FACE_NORMAL_FLOAT && g.c[23 * 80].bg != FACE_NORMAL_FLOAT);
	/* the cursor under it (which-key's no_overlap): 2 rows below the cursor
	   and over the command line; at the bottom, 4 high over it, cut */
	g.crow = 15;
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 23, "<esc> close") && row_has(&g, 18, "D \xe2\x9e\x9c") && row_has(&g, 22, "M \xe2\x9e\x9c") && row_has(&g, 18, "f \xe2\x9e\x9c") && !row_has(&g, 17, "\xe2\x9e\x9c") && g.c[16 * 80].bg != FACE_NORMAL_FLOAT);
	g.crow = 21;
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(*grid_text(&g.c[23 * 80 + 19]) == '<' && row_has(&g, 23, "<esc> close  <bs> back  <c-d>/<c-u> scroll") && row_has(&g, 21, "D \xe2\x9e\x9c") && row_has(&g, 22, "e \xe2\x9e\x9c") && !row_has(&g, 20, "\xe2\x9e\x9c"));
	CHECK(g.c[20 * 80].bg == FACE_NORMAL_FLOAT && g.c[19 * 80].bg != FACE_NORMAL_FLOAT);
	/* <c-d> and <c-u>: half the panel's rows, within its 9 lines */
	keys_input(&e, 4, 0);
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(e.ks.pending && row_has(&g, 20, "e \xe2\x9e\x9c") && row_has(&g, 21, "l \xe2\x9e\x9c") && row_has(&g, 22, "L \xe2\x9e\x9c"));
	keys_input(&e, 4, 0);
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 20, "L \xe2\x9e\x9c") && row_has(&g, 21, "M \xe2\x9e\x9c") && row_has(&g, 22, "r \xe2\x9e\x9c"));
	keys_input(&e, 21, 0);
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 20, "e \xe2\x9e\x9c") && row_has(&g, 22, "L \xe2\x9e\x9c"));
	keys_input(&e, 21, 0);
	keys_input(&e, 21, 0);                     /* past its top: stays there */
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 21, "D \xe2\x9e\x9c") && !row_has(&g, 20, "\xe2\x9e\x9c") && !row_has(&g, 23, "\xe2\x9e\x9c"));
	for (int i = 0; i < 5; i++) keys_input(&e, 4, 0);   /* past its end: stays there, so <c-u> from it */
	keys_input(&e, 21, 0);
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 20, "r \xe2\x9e\x9c") && row_has(&g, 21, ", \xe2\x9e\x9c") && row_has(&g, 22, "5 \xe2\x9e\x9c"));
	keys_input(&e, 4, 0);                      /* another level: from its top */
	feed(&e, "g");
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 21, "b \xe2\x9e\x9c Git branches"));
	keys_input(&e, KEY_BS, 0);
	/* one column, 21 lines in 5 rows: <c-d> 3 lines, <c-u> 2 (which-key's
	   ceil of -5/2), each clamped as typed; the rows above stay */
	static Grid n;
	CHECK(!grid_resize(&n, 24, 40));
	n.crow = 17;
	keys_draw(&e, &n);                         /* the step and the end are the panel's as drawn */
	keys_input(&e, 4, 0);
	grid_clear(&n);
	keys_draw(&e, &n);
	CHECK(row_has(&n, 19, "l \xe2\x9e\x9c") && !row_has(&n, 18, "\xe2\x9e\x9c") && !row_has(&n, 17, "\xe2\x9e\x9c"));
	keys_input(&e, 21, 0);
	grid_clear(&n);
	keys_draw(&e, &n);
	CHECK(row_has(&n, 19, "D \xe2\x9e\x9c"));
	for (int i = 0; i < 4; i++) keys_input(&e, 4, 0);
	keys_input(&e, 21, 0);
	grid_clear(&n);
	keys_draw(&e, &n);
	CHECK(row_has(&n, 19, "g \xe2\x9e\x9c") && !row_has(&n, 18, "\xe2\x9e\x9c"));
	n.crow = 0;                                /* now it fits: from its top */
	grid_clear(&n);
	keys_draw(&e, &n);
	CHECK(row_has(&n, 3, "D \xe2\x9e\x9c"));
	grid_free(&n);
	g.crow = 14;
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 23, "<esc> close") && row_has(&g, 17, "D \xe2\x9e\x9c"));
	g.crow = 10;                               /* the row above it: it moves too */
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 13, "D \xe2\x9e\x9c") && g.c[11 * 80].bg != FACE_NORMAL_FLOAT);
	g.crow = 0;
	feed(&e, "f");                             /* short ones: which-key's columns of 20 at least */
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 19, "f \xe2\x9e\x9c Find Files            r \xe2\x9e\x9c Registers"));
	keys_input(&e, KEY_BS, 0);
	feed(&e, "g");                             /* shown: at once */
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(row_has(&g, 22, " SPC \xc2\xbb +git ") && row_has(&g, 18, "b \xe2\x9e\x9c Git branches") && row_has(&g, 19, "B \xe2\x9e\x9c Open in the browser") && row_has(&g, 19, "s \xe2\x9e\x9c Git status"));
	keys_input(&e, KEY_BS, 0);
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(e.ks.pending && row_has(&g, 18, "Buffers") && !row_has(&g, 22, "git"));
	keys_input(&e, KEY_BS, 0);
	grid_clear(&g);
	keys_draw(&e, &g);
	CHECK(!e.ks.pending && !row_has(&g, 22, "SPC") && at(&e, "acb\n", 0));
	feed(&e, "03 \033x");                      /* Esc: nothing runs, the count goes */
	CHECK(!e.ks.pending && at(&e, "cb\n", 0));
	feed(&e, "u");
	feed(&e, " u");
	keys_draw(&e, &g);
	CHECK(!row_has(&g, 22, "SPC"));            /* the delay starts again */
	feed(&e, "k");
	CHECK(!strcmp(e.msg, "Kitten on save: off"));
	CHECK(wait_hint(&e, &g) < 0);              /* a map run stops the delay */
	feed(&e, " uk ");
	CHECK(wait_hint(&e, &g) > 0);
	feed(&e, "X");                             /* no map: Space, X; the panel goes */
	keys_draw(&e, &g);
	CHECK(at(&e, "cb\n", 0) && wait_hint(&e, &g) < 0);
	feed(&e, "u0v ");                          /* Visual: SPC i s, and in a .sql SPC m s */
	CHECK(wait_hint(&e, &g) > 0 && row_has(&g, 19, "i \xe2\x9e\x9c +insert") && !row_has(&g, 18, "\xe2\x9e\x9c") && row_has(&g, 20, "m \xe2\x9e\x9c +SQL"));
	feed(&e, "\033\033");
	char *sql = e.buf->path;
	e.buf->path = "w.cpp";
	feed(&e, "v ");
	CHECK(wait_hint(&e, &g) > 0 && row_has(&g, 19, "i \xe2\x9e\x9c +insert") && !row_has(&g, 18, "\xe2\x9e\x9c") && !row_has(&g, 20, "\xe2\x9e\x9c"));
	feed(&e, "\033\033");
	e.buf->path = sql;
	/* SPC m is the buffer's language's, its heading too: C++'s in a .cpp, Zig's in a .zig, .NET's
	   in a .cs, SQL's in a .sql, Lean's in a .lean; SPC m d is C++'s only */
	char *p0 = e.buf->path, *files[] = { "w.cpp", "w.zig", "w.cs", "w.lean", "w.sql" }, *heads[] = { "+C/C++ ", "+Zig ", "+.NET ", "+Lean ", "+SQL " }, *rows[] = { "C++: ", "Zig: ", ".NET: ", "Lean: ", "SQL: " };
	for (int z = 0; z < 5; z++) {
		char head[32];
		e.buf->path = files[z];
		snprintf(head, sizeof head, " SPC \xc2\xbb %s", heads[z]);
		feed(&e, " m");
		CHECK(wait_hint(&e, &g) > 0 && row_has(&g, 22, head));
		int n[5] = { 0 }, d = 0;
		for (int r = 0; r < 22; r++) {
			for (int l = 0; l < 5; l++) n[l] += row_has(&g, r, rows[l]);
			d += row_has(&g, r, "d \xe2\x9e\x9c");
		}
		CHECK(n[z] && n[0] + n[1] + n[2] + n[3] + n[4] == n[z] && !d == (z > 0));
		feed(&e, "\033");
	}
	e.buf->path = p0;
	static Grid small;                         /* shorter than the list: cut, no write outside */
	CHECK(!grid_resize(&small, 6, 30));
	small.crow = 5;                            /* under the panel: it stays */
	feed(&e, " ");
	CHECK(wait_hint(&e, &small) > 0 && row_has(&small, 4, "SPC") && row_has(&small, 1, "D \xe2\x9e\x9c") && row_has(&small, 2, "e \xe2\x9e\x9c") && !row_has(&small, 5, "SPC"));
	small.crow = 0;                            /* over it: 2 rows below, 2 rows of the list */
	grid_clear(&small);
	keys_draw(&e, &small);
	CHECK(row_has(&small, 5, "<esc> close") && row_has(&small, 3, "D \xe2\x9e\x9c") && row_has(&small, 4, "e \xe2\x9e\x9c") && !row_has(&small, 2, "\xe2\x9e\x9c"));
	for (int rows = 1; rows < 4; rows++) {     /* no room: nothing, no write outside */
		CHECK(!grid_resize(&small, rows, 30));
		small.crow = 0;
		keys_draw(&e, &small);
		CHECK(!row_has(&small, 0, "\xe2\x9e\x9c") && !row_has(&small, rows - 1, "<esc>"));
	}
	feed(&e, "\033");
	grid_free(&small);
	grid_free(&g);

	/* after a count or a register the map runs and takes them, as a <Cmd>
	   map does; an operator, Visual and Insert keep Space (Neovim, measured
	   once as above: "2 ff" stays at column 0, with <Cmd>echo<CR> "2 ffx"
	   gives "bcb", "v ffd" gives "cb", "i ff" Esc gives " ffabcb") */
	feed(&e, "u0");
	CHECK(at(&e, "abcb\n", 0));
	feed(&e, "2\"a ff");
	CHECK(picked(&e) && !e.ks.pending && at(&e, "abcb\n", 0));
	feed(&e, "x");
	CHECK(at(&e, "bcb\n", 0));
	feed(&e, "ud ");
	CHECK(!tools_key(&e, KEY_ESC) && at(&e, "bcb\n", 0));
	feed(&e, "u0v ffd");
	CHECK(!tools_key(&e, KEY_ESC) && at(&e, "cb\n", 0));
	feed(&e, "u0i ff\x1b");
	CHECK(!tools_key(&e, KEY_ESC) && at(&e, " ffabcb\n", 2));
	feed(&e, "2 X");                            /* no map: the count is Space's */
	CHECK(at(&e, " ffbcb\n", 3));

	/* a register's name is read unmapped: "-p puts the small delete
	   register, while "a- runs the map (Neovim's normal_cmd_get_more_chars()
	   with no_mapping; reviews/pr-74-repro/nvim-regname.lua) */
	feed(&e, "uu0xyl\"-p");   /* yl: the unnamed register differs from "- */
	CHECK(at(&e, "bacb\n", 1));
	e.msg[0] = 0;
	feed(&e, "\"a-");
	CHECK(e.buf->path && !strncmp(e.buf->path, "oil://", 6) && !e.ks.pending);
	feed(&e, "q");

	/* keys_visual() for git's views (PR 119): Visual mode ends as Esc
	   ends it, so x deletes one character; it starts with its other end at
	   column 0, so d deletes to the cursor */
	feed(&e, "0lvl");
	keys_visual(&e, 0, 0);
	CHECK(!e.ks.visual && e.buf->mark[MARK_GT].set);
	feed(&e, "x");
	CHECK(at(&e, "bab\n", 2));
	keys_visual(&e, 'v', 0);
	CHECK(e.ks.visual == 'v' && !e.ks.vline && !e.ks.vcol);
	feed(&e, "d");
	CHECK(at(&e, "\n", 0));
	core_free(&e);

	/* the keys after a failed map go through the chain again: on the
	   dashboard SPC q is Space, then the dashboard's q, which quits (Neovim
	   checks them against buffer-local maps; nvim-replay.lua) */
	static Editor d;
	CHECK(!core_open(&d, NULL));
	tools_dash(&d, 0);
	feed(&d, " q");
	CHECK(d.quit);
	core_free(&d);
	unlink(path);

	/* nvim-orgmode's cit and ciT, in .org buffers only: each one undoable
	   change; elsewhere c is Vim's at once, and in Org c then w is cw */
	char org[] = "/tmp/keys_mapXXXXXX.org";
	fd = mkstemps(org, 4);
	CHECK(fd >= 0 && write(fd, "* a b\n", 6) == 6 && !close(fd));
	CHECK(!core_open(&d, org));
	feed(&d, "cit");
	CHECK(at(&d, "* TODO a b\n", 0));
	feed(&d, "$cit");
	CHECK(at(&d, "* NEXT a b\n", 9));
	feed(&d, "ciT");
	CHECK(at(&d, "* TODO a b\n", 9));
	feed(&d, "u");
	CHECK(at(&d, "* NEXT a b\n", 9));
	feed(&d, "xcitu");                         /* not the x before it */
	CHECK(at(&d, "* NEXT a \n", 8));
	feed(&d, "u");
	CHECK(at(&d, "* NEXT a b\n", 9));
	feed(&d, "0wwcwc\x1b");
	CHECK(at(&d, "* NEXT c b\n", 7));
	CHECK(!grid_resize(&g, 24, 80));
	feed(&d, "c");                             /* no panel after Org's c, and <BS> is its motion */
	CHECK(wait_hint(&d, &g) < 0);
	keys_input(&d, KEY_BS, 1);
	feed(&d, "X\033");
	CHECK(at(&d, "* NEXTXc b\n", 6));
	grid_free(&g);
	feed(&d, "u");
	CHECK(at(&d, "* NEXT c b\n", 6));
	/* DONE stamps CLOSED with the local clock (a zone 5:45 east, named as
	   POSIX TZ does, so no zone files are needed); a minute may turn */
	setenv("TZ", "XST-5:45", 1);
	tzset();
	char want[2][32], got[32] = "";
	time_t t = time(NULL);
	strftime(want[0], sizeof want[0], "CLOSED: [%Y-%m-%d %a %H:%M]", localtime(&t));
	feed(&d, "citcit");
	t = time(NULL);
	strftime(want[1], sizeof want[1], "CLOSED: [%Y-%m-%d %a %H:%M]", localtime(&t));
	text_read(d.buf->text, core_line_start(&d, 1), got, 31);
	CHECK(!strncmp(got, want[0], strlen(want[0])) || !strncmp(got, want[1], strlen(want[1])));
	core_free(&d);
	unlink(org);
	CHECK(!core_open(&d, NULL));
	feed(&d, "i* TODO a\0330cit");             /* outside Org cit is Vim's: no tag, so nothing */
	CHECK(d.mode == MODE_NORMAL && at(&d, "* TODO a\n", 0));
	core_free(&d);
	/* frames (tab pages): Emacs's C-x 5 keys as SPC 5, gt, CTRL-W T */
	strcpy(path + sizeof path - 11, "XXXXXX");   /* not SQL */
	fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "abcb\n", 5) == 5 && !close(fd) && !core_open(&d, path));
	feed(&d, "grn");                           /* no server here */
	CHECK(!strcmp(d.msg, "vim.lsp: method \"textDocument/rename\" is not supported by any server activated for this buffer"));
	int ntab = 0;
	feed(&d, "\x1b 52");                       /* make-frame (Esc: the c above left an operator) */
	for (Tab *t = d.tabs; t; t = t->next) ntab++;
	CHECK(ntab == 2 && d.tab == d.tabs->next && d.buf == d.tabs->win->buf);
	feed(&d, " 5o");                           /* other-frame wraps */
	CHECK(d.tab == d.tabs);
	feed(&d, "gt");
	CHECK(d.tab == d.tabs->next);
	feed(&d, "1gt");
	CHECK(d.tab == d.tabs);
	feed(&d, "\x17v 5mb");                     /* the window into frame b */
	CHECK(d.tab == d.tabs->next && d.wins->next && !d.tabs->wins->next);
	feed(&d, " 5m2 5mx");                      /* a number, a letter no frame has: nothing moves */
	CHECK(d.tab == d.tabs->next && d.wins->next);
	feed(&d, "\x17T");                         /* CTRL-W T: a third frame */
	CHECK(d.tab == d.tabs->next->next && !d.wins->next && !d.tabs->next->wins->next);
	feed(&d, "yy2pgT");                        /* back one frame */
	CHECK(d.tab == d.tabs->next);
	feed(&d, "gTGgt");                         /* and again; the first frame's cursor on line 3 */
	CHECK(d.tab == d.tabs->next && d.tabs->wins->line == 2);
	feed(&d, "ggdd");                          /* mark_adjust() moves it in every frame */
	CHECK(d.tabs->wins->line == 1);
	feed(&d, "uu 50");                         /* delete-frame: the next one, alt_tabpage() */
	CHECK(d.tab == d.tabs->next && !d.tab->next);
	feed(&d, " 51");                           /* delete-other-frames */
	CHECK(!d.tabs->next && d.tab == d.tabs);
	feed(&d, " 50");
	CHECK(!strcmp(d.msg, "E784: Cannot close last tab page"));
	/* frame letters (Davy, 2026-11-25): a, then the first free one but SPC
	   5's own f, m, n and o, none past 22; SPC 5 {letter} enters that frame,
	   SPC 5 n {letter} changes this one's to one no other frame has */
	char ks[24] = { 0 };
	feed(&d, " 5na");                          /* the frame left is the first one made since */
	CHECK(d.tab->key == 'a');
	for (int i = 0; i < 22; i++) CHECK(!core_tabnew(&d, NULL));
	ntab = 0;
	for (Tab *t = d.tabs; t; t = t->next) ks[ntab++] = t->key ? t->key : '0';
	CHECK(!strcmp(ks, "abcdeghijklpqrstuvwxyz0"));
	feed(&d, " 5c 5m");
	keys_input(&d, 0, 0);                      /* Ctrl-@: not the 23rd frame's, which has none */
	CHECK(d.tab == d.tabs->next->next && d.tab->wins);
	feed(&d, " 5nf 5na");                      /* SPC 5 f's, the first frame's: kept */
	CHECK(d.tab->key == 'c');
	feed(&d, " 5n0 5a");
	CHECK(d.tab == d.tabs);
	feed(&d, "gt 5n0 5c");                     /* 0 is not a letter: c kept */
	CHECK(d.tab == d.tabs->next->next);
	feed(&d, " 5ny");                          /* the 22nd frame's */
	CHECK(d.tab->key == 'c');
	feed(&d, " 5z 50 5c 5nz 5a 5z");           /* z's frame gone: z is free */
	CHECK(d.tab == d.tabs->next->next && d.tab->key == 'z');
	feed(&d, " 51");
	CHECK(!d.tabs->next);
	feed(&d, "ggdGiabcdefghij\x1b" "0v 5l\x1b");  /* Visual mode has no SPC 5: Space, 5l */
	CHECK(at(&d, "abcdefghij\n", 6));
	feed(&d, "0 5x 5{ 5n{");                   /* no frame's key: a beep, the text kept */
	CHECK(at(&d, "abcdefghij\n", 0) && d.tab->key == 'z' && !d.ks.pending);
	feed(&d, "2 5zx");                         /* the count before goes with the jump */
	CHECK(at(&d, "bcdefghij\n", 0) && !d.ks.pending);
	feed(&d, " ");                             /* SPC l, L and r are SQL's: not shown here */
	CHECK(!grid_resize(&g, 24, 80) && wait_hint(&d, &g) > 0 && row_has(&g, 22, "SPC"));
	for (int r = 0; r < 24; r++) CHECK(!row_has(&g, r, "SQL"));
	feed(&d, "\x1b 5");
	CHECK(wait_hint(&d, &g) > 0);
	feed(&d, "zuuu");                          /* the jump closes which-key's panel */
	CHECK(wait_hint(&d, &g) < 0);
	grid_free(&g);
	CHECK(!core_tabnew(&d, ""));               /* :tabnew, gt, :bd N: the frame showing N goes */
	int nr = d.buf->nr;
	feed(&d, "gt");
	CHECK(!core_buf_delete(&d, nr, 0) && !d.tabs->next);
	feed(&d, " 5f");                           /* the picker, in a new frame */
	CHECK(picked(&d) && d.tabs->next && d.tab == d.tabs->next);
	/* the system focused another frame: what is half typed ends */
	feed(&d, "0ia");
	keys_input(&d, KEY_FOCUS, 0);
	CHECK(d.mode == MODE_NORMAL && at(&d, "aabcb\n", 0));
	feed(&d, "d");
	keys_input(&d, KEY_FOCUS, 0);
	feed(&d, "x");
	CHECK(!d.ks.pending && at(&d, "abcb\n", 0));
	feed(&d, " 5m");
	keys_input(&d, KEY_FOCUS, 0);
	feed(&d, "2x");                            /* a count, not a frame */
	CHECK(!d.ks.pending && at(&d, "cb\n", 0));
	/* the new frame's window takes its status line through win_new_height():
	   the cursor keeps its fraction (nvim 0.12, 3 runs: topline 44) */
	feed(&d, "yy99p\x17s50Gzb 52");
	CHECK(d.win->top == 43 && d.win->line == 49);
	/* SPC 5 m: the window keeps its view in the frame it moves to */
	char mv[] = "\x17v60Gzt 5m?";
	mv[sizeof mv - 2] = d.tabs->key;
	feed(&d, mv);
	CHECK(d.tab == d.tabs && d.win->line == 59 && d.wins->next);
	/* gt and back: CTRL-W p is the frame's previous window (enter_tabpage()) */
	Win *was = d.win;
	feed(&d, "\x17wgtgT\x17p");
	CHECK(d.tab == d.tabs && d.win == was);
	/* another frame, on another buffer, is drawn as its own OS window shows
	   it: without this frame's Visual area, yank flash, command line, mode
	   or tabline (the window backends show none) */
	static Grid gf;
	CHECK(!core_tabnew(&d, "") && !grid_resize(&gf, 12, 40));
	Tab *other = d.tab;
	feed(&d, "ihello\rworld\x1b");
	core_draw(&d, NULL, &gf);                  /* no tabline in an OS window */
	CHECK(row_has(&gf, 0, "hello"));
	feed(&d, "1gt");
	int vis = 0, inc = 0;
	feed(&d, "ggVj");                          /* lines 1 and 2, which the other buffer has too */
	core_draw(&d, other, &gf);
	for (int i = 0; i < gf.rows * gf.cols; i++) vis += gf.c[i].bg == FACE_VISUAL;
	feed(&d, "\x1bggyy");
	core_draw(&d, other, &gf);
	for (int i = 0; i < gf.rows * gf.cols; i++) inc += gf.c[i].bg == FACE_INC_SEARCH;
	feed(&d, ":");
	core_draw(&d, other, &gf);
	CHECK(!vis && !inc && row_has(&gf, 0, "hello") && !row_has(&gf, 0, "X") && !row_has(&gf, gf.rows - 1, ":"));
	feed(&d, "\x1bV");
	core_draw(&d, other, &gf);
	CHECK(!row_has(&gf, gf.rows - 1, "VISUAL"));
	/* the system focused another frame: Visual and which-key's panel end */
	keys_input(&d, KEY_FOCUS, 0);
	CHECK(!d.ks.visual);
	feed(&d, " ");
	CHECK(!grid_resize(&gf, 24, 80) && wait_hint(&d, &gf) > 0);
	keys_input(&d, KEY_FOCUS, 0);
	CHECK(wait_hint(&d, &gf) == -1);
	/* a buffer refilled (git status, the compile buffer, SQL results) is
	   shown from its start in every frame that shows it */
	feed(&d, "Ggt");
	Tab *first = d.tabs;
	CHECK(d.tab != first);
	Buf *big = first->win->buf;
	big->id.exists = 0;   /* as theirs: a file's buffer is never filled */
	core_buf_fill(&d, big, "x\ny\n", 4, SIZE_MAX);
	core_draw(&d, first, &gf);
	CHECK(first->win->line == 1 && row_has(&gf, 0, "x") && row_has(&gf, 1, "y"));
	grid_free(&gf);
	core_free(&d);
	unlink(path);
	/* a move onto a Tab leaves w_virtcol as it was (coladvance()), so the
	   curswant a window option sets is the Tab's last cell: in nvim 0.12
	   4G 4H :set wrap j ends on 5,7 (measured) */
	strcpy(path + sizeof path - 11, "XXXXXX");   /* not SQL */
	fd = mkstemp(path);
	static const char tab[] = "a\nb\nc\n\t \nabcdefghijkl 5\nabcdefghijkl 6\n";
	CHECK(fd >= 0 && write(fd, tab, sizeof tab - 1) == sizeof tab - 1 && !close(fd) && !core_open(&d, path));
	for (const char *k = "4G4H"; *k; k++) keys_input(&d, *k, 0), core_update(&d);
	core_set_wrap(&d, 1);
	keys_input(&d, 'j', 0);
	CHECK(d.win->line == 4 && d.win->col == 7);
	/* a block A before a wide character keeps it whole (Neovim splits its bytes) */
	feed(&d, "gg3ddjdG");
	for (int i = 0; i < 2; i++) {
		feed(&d, "0lDa"), keys_input(&d, i ? 0x1F4BB : 0x597D, 0), feed(&d, "\0330\x16" "Ax\033");
		CHECK(at(&d, i ? "\tx\xf0\x9f\x92\xbb\n" : "\tx\xe5\xa5\xbd\n", 1));
	}
	/* and gi where one has come to lie over the last insert's end */
	feed(&d, "$ib\033xgix\033");
	CHECK(at(&d, "\tx\xf0\x9f\x92\xbbx\n", 6));
	/* where a byte that is not UTF-8 is a character of its own */
	fd = open(path, O_WRONLY | O_TRUNC);
	CHECK(fd >= 0 && write(fd, "25 \xb0\n", 5) == 5 && !close(fd));
	feed(&d, ":e!\r$ib\033gic\033");
	CHECK(at(&d, "25 bc\xb0\n", 4));
	core_free(&d);
	unlink(path);
	puts("test_keys_map: ok");
	return 0;
}
