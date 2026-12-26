/* requirements (design/FEATURES.md): F2.5 */
/* The system clipboard with 'clipboard' unnamedplus (Davy, 2026-11-18),
   through a fake backend: every yank and delete into the unnamed register,
   "+ or "* sets it, every put of those reads it (Neovim's set_clipboard()
   and get_clipboard()).  A text read back as it was set keeps its type;
   other text is lines when it ends in a line break.  Without a backend
   clipboard (NULL, the conform driver) the registers are Neovim's without
   a provider, which the recorded traces check.  src/keys/clip_oracle.lua
   types the same keys into Neovim with a fake provider (measured once,
   2026-11-18: the same text and clipboard after each of the 10 steps). */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "grid.h"
#include "../src/keys/k.h"

static char clip[256];
static long clipn = -1;    /* -1: the clipboard cannot be read */
static int sets;

static int fake_set(const char *s, size_t n)
{
	CHECK(n < sizeof clip);
	memcpy(clip, s, n);
	clipn = (long)n;
	sets++;
	return 0;
}

/* returns the whole length, copying at most max bytes, as backend.h says */
static long fake_get(char *buf, size_t max)
{
	if (clipn > 0) memcpy(buf, clip, (size_t)clipn < max ? (size_t)clipn : max);
	return clipn;
}

static void keys(Editor *e, const char *s)
{
	for (; *s; s++) keys_feed(e, *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}

/* a mouse key at a text cell, the screen drawn first as the editor draws
   it before a person clicks (4: the number column) */
static void mouse(Editor *e, int what, int row, int col)
{
	static Grid g;
	if (!grid_resize(&g, e->rows, e->cols)) core_draw(e, NULL, &g);
	keys_feed(e, key_mouse(what, row, col + 4), 0);
}

static void click(Editor *e, int row, int col)
{
	mouse(e, KEY_MOUSE_LEFT, row, col);
	mouse(e, KEY_MOUSE_RELEASE, row, col);
}

static int is(Editor *e, const char *want)
{
	static char b[1024];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	if (strcmp(b, want)) fprintf(stderr, "text: [%s]\nwant: [%s]\n", b, want);
	return !strcmp(b, want);
}

static int clip_is(const char *s) { return clipn == (long)strlen(s) && !memcmp(clip, s, (size_t)clipn); }

static void open_with(Editor *e, const char *path, const char *t)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(t, f) >= 0 && !fclose(f));
	CHECK(!core_open(e, path));
	e->clip_set = fake_set;
	e->clip_get = fake_get;
}

/* The copy on letting go must change nothing but the clipboard (the
   review of PR 197 found the wanted column lost): the same random keys,
   a third of them mouse keys, with a clipboard that keeps nothing and with
   none give the same text, cursor, wanted column, mode, Visual area,
   drag and marks after every key, and after a tail of keys that read what
   a yank leaves behind (gv, '[, '], 1v). */
static int nostore(const char *s, size_t n) { (void)s; (void)n; sets++; return 1; }
static unsigned long long lcg;
static unsigned next(unsigned n) { lcg = lcg * 6364136223846793005ULL + 1442695040888963407ULL; return (unsigned)(lcg >> 33) % n; }
static unsigned long long state(Editor *e)
{
	static char b[4096];
	unsigned long long h = 1469598103934665603ULL;
	size_t n = text_read(e->buf->text, 0, b, sizeof b), v[] = { e->win->line, e->win->col, e->win->top, e->win->want, (size_t)e->mode,
		(size_t)e->ks.visual, e->ks.visual ? e->ks.vline : 0, e->ks.visual ? e->ks.vcol : 0, (size_t)e->dragging };
	for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)b[i]) * 1099511628211ULL;
	for (size_t i = 0; i < sizeof v / sizeof *v; i++) h = (h ^ v[i]) * 1099511628211ULL;
	for (int i = 0; i < MARK_N; i++) if (e->buf->mark[i].set) h = ((h ^ e->buf->mark[i].line) * 1099511628211ULL ^ e->buf->mark[i].col) * 1099511628211ULL;
	return h;
}
static void run(Editor *e, const char *path, unsigned seed, int clipboard, unsigned long long *h)
{
	static const char k[] = "hjkl0$wbeGxdcyp~uivVo<>.123`'[]g\x1b\x1b";
	static const char *tail[] = { "\x1b\x1b", "gv", "\x1b`[", "`]", "1v", "\x1bj" };
	static Grid g;
	normal_reset(), ops_reset(), edit_reset(), motion_reset();
	CHECK(!core_open(e, path));
	e->clip_set = clipboard ? nostore : NULL;
	lcg = seed;
	for (int i = 0; i < 200; i++) {
		if (!grid_resize(&g, e->rows, e->cols)) core_draw(e, NULL, &g);
		static const int what[] = { KEY_MOUSE_LEFT, KEY_MOUSE_DRAG, KEY_MOUSE_DRAG, KEY_MOUSE_RELEASE };
		unsigned r = next(3);
		keys_feed(e, r ? (unsigned char)k[next(sizeof k - 1)] : key_mouse(what[next(4)], (int)next(8), (int)next(30)), 0);
		h[i] = state(e);
	}
	for (int i = 0; i < 6; i++) keys(e, tail[i]), h[200 + i] = state(e);
	core_free(e);
}

int main(void)
{
	char path[] = "/tmp/keys_clipXXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && !close(fd));
	static Editor e;

	/* keys stuffed, dropped by a beep, stuffed again: only the last are read */
	open_with(&e, path, "abcd\n");
	const int xx[] = { 'x', 'x' };
	stuff(xx, 2), beep(), stuff(xx, 1);
	keys(&e, "l");
	CHECK(is(&e, "acd\n") || is(&e, "bcd\n"));
	core_free(&e);

	/* yanks and deletes set it: lines end in a line break */
	open_with(&e, path, "one two\nthree\n");
	keys(&e, "yy");
	CHECK(clip_is("one two\n"));
	keys(&e, "dw");                    /* the small delete register */
	CHECK(clip_is("one ") && is(&e, "two\nthree\n"));
	/* other registers and the black hole leave it */
	keys(&e, "\"ayyj\"_dd");
	CHECK(clip_is("one ") && is(&e, "two\n"));
	/* text another program copied: a put reads it */
	strcpy(clip, "x\ny\n"); clipn = 4;
	keys(&e, "p");
	CHECK(is(&e, "two\nx\ny\n"));
	strcpy(clip, "ab"); clipn = 2;
	keys(&e, "gg0P");
	CHECK(is(&e, "abtwo\nx\ny\n"));
	/* "+ and "* are the same clipboard; "" is the unnamed register
	   without it (adjust_clipboard_name(): only NUL is implicit) */
	keys(&e, "\"*yiw");
	CHECK(clip_is("abtwo"));
	strcpy(clip, "q"); clipn = 1;
	keys(&e, "\"+P");
	CHECK(is(&e, "qabtwo\nx\ny\n"));
	core_free(&e);

	/* a block keeps its type through the clipboard, as Neovim's provider
	   cache keeps it */
	open_with(&e, path, "ab\ncd\n");
	keys(&e, "\x16jy");
	CHECK(clip_is("a\nc\n"));
	keys(&e, "$p");
	CHECK(is(&e, "aba\ncdc\n"));
	core_free(&e);

	/* Visual p puts the clipboard, and the replaced text goes there */
	open_with(&e, path, "ab cd\n");
	strcpy(clip, "XY"); clipn = 2;
	keys(&e, "wviwp");
	CHECK(is(&e, "ab XY\n") && clip_is("cd"));
	core_free(&e);

	/* a clipboard that cannot be read: the unnamed register's last text */
	open_with(&e, path, "ab\n");
	keys(&e, "yl");
	sets = 0;
	clipn = -1;
	keys(&e, "p");
	CHECK(is(&e, "aab\n") && sets == 0);
	core_free(&e);

	/* Davy's ask (2026-12-21): paste a server after :Connect.  CTRL-R
	   {register} on the command line, getcmdline()'s: "+ and "* read the
	   clipboard, lines go in apart by CR, Esc after CTRL-R stays on the
	   line, CTRL-R CTRL-R and CTRL-O wait for the register, one that cannot
	   be read ("!", an empty "b") puts nothing and "_ nothing, "" is the
	   last yank's; a paste past the line's room keeps what fits.
	   clip_oracle.lua types the same keys into Neovim 0.12.7 (measured
	   2026-12-21, 1 run: the same command lines) */
	open_with(&e, path, "word one\n");
	strcpy(clip, "srv1\\INST,1433"); clipn = 14;
	keys(&e, ":Connect \x12+");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 22 && e.cmdpos == 22 && !memcmp(e.cmd, "Connect srv1\\INST,1433", 22));
	strcpy(clip, "a\nb\n"); clipn = 4;
	keys(&e, "\x1b:\x12*");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 3 && !memcmp(e.cmd, "a\rb", 3));
	keys(&e, "\x1b\"ayiw");
	strcpy(clip, "x"); clipn = 1;
	keys(&e, ":\x12\x1by\x12\x12+\x12\x0f+\x12!z\x12" "bz\x12_z\x12\"");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 10 && !memcmp(e.cmd, "yxxzzzword", 10));
	memset(clip, 'x', 255); clipn = 255;
	keys(&e, "\x12+");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 252 && e.cmdpos == 252 && !memcmp(e.cmd, "yxxzzzwordx", 11));
	/* CTRL-R CTRL-P is c_CTRL-R_CTRL-P, no register modifier: the key
	   after it is typed (Neovim: "xey"); ": is the last command line, "%
	   the file */
	keys(&e, "\x1b:x\x12\x10" "ey");
	CHECK(e.cmdlen == 3 && e.cmdpos == 3 && !memcmp(e.cmd, "xey", 3));
	keys(&e, "\x1b:1\n:\x12:");
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == 1 && e.cmd[0] == '1');
	keys(&e, "\x1b:\x12%");
	CHECK(e.cmdlen == strlen(path) && e.cmdpos == e.cmdlen && !memcmp(e.cmd, path, e.cmdlen));
	clipn = -1;
	core_free(&e);

	/* Davy's ask (2026-12-01): select with the mouse, and letting go of
	   the button copies, Visual mode staying on.  A drag, a double
	   click's word, a triple click's line; two clicks further apart than
	   'mousetime' (500 ms) are two single clicks (the review of PR 197
	   wrote this) */
	open_with(&e, path, "alpha beta gamma\nsecond line here\nthird\n");
	mouse(&e, KEY_MOUSE_LEFT, 0, 6);
	mouse(&e, KEY_MOUSE_DRAG, 1, 5);
	CHECK(clipn == -1);
	mouse(&e, KEY_MOUSE_RELEASE, 1, 5);
	CHECK(clip_is("beta gamma\nsecond") && e.ks.visual == 'v' && e.win->line == 1 && e.win->col == 5);
	click(&e, 1, 9);
	mouse(&e, KEY_MOUSE_LEFT, 1, 9);   /* a press copies nothing, a double click's neither */
	CHECK(clip_is("beta gamma\nsecond"));
	mouse(&e, KEY_MOUSE_RELEASE, 1, 9);
	CHECK(clip_is("line") && e.ks.visual == 'v');
	for (int i = 0; i < 3; i++) click(&e, 2, 1);
	CHECK(clip_is("third\n") && e.ks.visual == 'V');
	keys(&e, "\x1b");
	click(&e, 0, 2);
	usleep(600000);
	click(&e, 0, 2);
	CHECK(!e.ks.visual && e.win->line == 0 && e.win->col == 2);
	/* the wheel is no release of a held button (the text fits the window,
	   so it scrolls nothing) */
	mouse(&e, KEY_MOUSE_LEFT, 0, 4);
	mouse(&e, KEY_WHEEL_UP, 2, 1);
	CHECK(e.win->line == 0 && e.win->col == 4);
	mouse(&e, KEY_MOUSE_RELEASE, 0, 4);
	core_free(&e);

	/* the wheel sideways scrolls nothing with 'wrap' (do_mousescroll_horiz());
	   in Insert mode the completion popup keeps the current window still
	   (ins_mousescroll()) */
	static char t[8192];
	for (int i = 0; i < 60; i++) strcat(t, "a line that passes the window's right edge when it does not wrap, by a good way\n");
	open_with(&e, path, t);
	core_set_wrap(&e, 1);
	mouse(&e, KEY_WHEEL_RIGHT, 2, 1);
	CHECK(e.win->left == 0);
	core_set_wrap(&e, 0);
	mouse(&e, KEY_WHEEL_RIGHT, 2, 1);
	CHECK(e.win->left == 6);
	keys(&e, "i");
	static const PumItem items[2] = { { .word = "x" }, { .word = "y" } };
	core_pum(&e, items, 2, 0, 0);
	mouse(&e, KEY_WHEEL_DOWN, 2, 1);
	CHECK(e.win->top == 0);
	core_pum(&e, NULL, 0, -1, 0);
	mouse(&e, KEY_WHEEL_DOWN, 2, 1);
	CHECK(e.win->top == 3);
	keys(&e, "\x1b");
	core_free(&e);

	open_with(&e, path, "alpha beta\n\tgamma  delta epsilon\nzeta eta theta iota kappa\n\nlambda mu\nnu xi omicron\n");
	core_free(&e);
	for (unsigned seed = 1, d = 0; seed <= 200; seed++) {
		unsigned long long a[206], b[206];
		run(&e, path, seed, 1, a);
		run(&e, path, seed, 0, b);
		for (int i = 0; i < 206 && !d; i++) if (a[i] != b[i]) d = 1, fprintf(stderr, "seed %u: the copy changed the state at key %d\n", seed, i);
		CHECK(!d);
	}

	unlink(path);
	puts("test_keys_clip: ok");
	return 0;
}
