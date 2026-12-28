/* The shortcuts for much text at once give what the plain way gives:
   a long line's columns (lit_plain(), plain()) as counted by the cluster,
   the same line drawn whether or not the shortcut takes it,
   gU, gu, g~ and r on a run of ASCII as one character at a time, and each
   of them one change a line; a put of many lines takes time in proportion
   to them (it was quadratic: 7 s for 40,000 lines). */
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "undo.h"
#include "uni.h"
#include "../src/core/core_int.h"

enum { N = 400, PUT = 2000 };
static const char *const ODD[] = { "\t", "\x01", "\x7f", "e\xcc\x81", " \xcc\x81", "\xe6\xbc\xa2", "\xc4\xb0", "\xff", "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x9a\x80", "\xc3\xa9" };
static char path[] = "/tmp/keys_longXXXXXX", text[N * 9000];
static Editor e;
static long changes;

static void load(size_t n)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fwrite(text, 1, n, f) == n && !fclose(f));
	CHECK(!core_open(&e, path));
}

static void keys(const char *k) { for (; *k; k++) keys_feed(&e, (unsigned char)*k, k[1] != 0); }

static void count(void *ctx, const Text *t, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	(void)ctx, (void)t, (void)pos, (void)ins;
	changes += ndel || nins;   /* the cursor alone is one of no bytes */
}

static void columns(size_t l)
{
	static unsigned char s[9000];
	size_t n = core_line_len(&e, l), v = 0, i = 0, at = rnd((unsigned)n + 1), last = 0, a, z;
	text_read(e.buf->text, core_line_start(&e, l), (char *)s, n);
	size_t want = rnd((unsigned)n + 40), col = (size_t)-1, start = 0, end = 0, vat = 0;
	for (size_t k, w; i < n; i += k, v += w) {
		k = uni_glen(s, n, i), w = (size_t)core_cellw(e.win, s, n, i, v);
		if (i <= at) start = v, end = v + w - 1, vat = i;
		if (col == (size_t)-1 && v + w > want) col = i;
		last = i;
	}
	CHECK(win_vcol_end(e.win, l) == v);
	CHECK(core_col_at(&e, l, want, 0) == (col == (size_t)-1 ? last : col));
	CHECK(core_col_at(&e, l, want, 1) == (col == (size_t)-1 ? n : col));
	CHECK(core_vcol(&e, l, at) == (at < n ? start : v));
	win_vcols(e.win, l, at, &a, &z);
	CHECK(a == (at < n ? start : v) && z == (at < n ? end : v));
	e.win->line = l, e.win->col = at;
	core_clamp(&e);
	CHECK(e.win->col == (at < n ? vat : last));
}

/* line 3, a long one, drawn with the cursor near its end, then in a window
   of other heights (scroll_to_fraction()) */
static void draw(size_t len, int first, int wrap, size_t back, Grid *g)
{
	size_t n = 0;
	for (int i = 0; i < 2; i++) text[n++] = 'x', text[n++] = '\n';
	/* ^A drawn as these two characters are, but it starts the line, so no
	   shortcut is taken */
	if (first) text[n++] = '\x01'; else text[n++] = '^', text[n++] = 'A';
	for (size_t i = 0; i < len; i++) text[n++] = (char)(' ' + i * 7 % 95);
	memcpy(text + n, "\xe6\xbc\xa2\tend\n", 8), n += 8;
	for (int i = 0; i < 40; i++) text[n++] = 'y', text[n++] = '\n';
	load(n);
	core_set_wrap(&e, wrap);
	for (int i = 0; i < 3; i++) {
		static const int ROWS[] = { 24, 12, 30 };
		CHECK(!grid_resize(&g[i], ROWS[i], 80));
		layout_resize(&e, ROWS[i], 80);
		if (!i) e.win->line = 2, e.win->col = core_line_len(&e, 2) - 1 - back, core_set_want(&e);
		core_update(&e);
		core_draw(&e, NULL, &g[i]);
		g[i].rows = e.win->h;   /* the status line names the byte column */
	}
	core_free(&e);
}

static void drawn(void)
{
	for (int i = 0; i < 200; i++) {
		Grid g[2][3] = { 0 };
		size_t len = 400 + rnd(4000), back = rnd(2) ? 0 : rnd(300);
		for (int s = 0; s < 2; s++) draw(len, s, i % 2, back, g[s]);
		for (int k = 0; k < 3; k++) {
			CHECK(g[0][k].rows == g[1][k].rows && g[0][k].crow == g[1][k].crow && g[0][k].ccol == g[1][k].ccol);
			for (int c = 0; c < g[0][k].rows * 80; c++) {
				const Cell *a = &g[0][k].c[c], *b = &g[1][k].c[c];
				CHECK(a->len == b->len && !memcmp(grid_text(a), grid_text(b), a->len));
			}
			grid_free(&g[0][k]), grid_free(&g[1][k]);
		}
	}
}

/* seconds to put `n` lines */
static double put(size_t n)
{
	struct timespec a, b;
	memset(text, '\n', n);
	load(n);
	keys("yG");
	clock_gettime(CLOCK_MONOTONIC, &a);
	keys("p");
	clock_gettime(CLOCK_MONOTONIC, &b);
	CHECK(core_lines(&e) == 2 * n);
	core_free(&e);
	return (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9;
}

int main(void)
{
	size_t n = 0;
	CHECK(mkstemp(path) >= 0);
	alarm(120);   /* a walk that never ends fails instead of holding its shard */
	for (int l = 0; l < N; l++) {
		unsigned odd = rnd(3) ? rnd(4000) + 1 : 0;   /* one in how many bytes is not plain */
		for (unsigned k = rnd(8000); k--;) {
			if (odd && !rnd(odd)) { const char *o = ODD[rnd(sizeof ODD / sizeof *ODD)]; memcpy(text + n, o, strlen(o)), n += strlen(o); k -= k > 20 ? 20 : k; }
			else text[n++] = (char)(' ' + rnd(95));
		}
		text[n++] = '\n';
	}
	load(n);
	for (int i = 0; i < 10; i++) for (size_t l = 0; l < N; l++) columns(l);
	/* a line past the last has no columns, and its walk ends */
	size_t a, z;
	win_vcols(e.win, 2 * N, 1000, &a, &z);
	CHECK(!a && !z && !win_vcol_end(e.win, 2 * N));
	core_free(&e);

	/* a letter that ends a piece of the text, its mark in the next */
	memset(text, 'a', 8000), text[7999] = '\n';
	load(8000);
	text_chunk(e.buf->text, 0, &n);
	core_free(&e);
	CHECK(n > 600 && n < 7000);
	memcpy(text + n - 1, "e\xcc\x81", 3);
	load(8000);
	e.win->col = n + 1;   /* in the mark */
	win_check_cursor(e.win);
	CHECK(e.win->col == n - 1);
	core_free(&e);
	memcpy(text, "ab\xc3\xa9\n", 5);
	load(5);
	e.win->col = 9;   /* past the end: the last character's first byte, at once (a second look would mend it) */
	win_check_cursor(e.win);
	CHECK(e.win->col == 2);
	core_free(&e);

	drawn();

	/* a character past ASCII over ASCII */
	memcpy(text, "abcdef\n", 7);
	load(7);
	keys("vllr"), keys_feed(&e, 0xe9, 0);
	CHECK(text_len(e.buf->text) == 10 && text_has(e.buf->text, 0, "\xc3\xa9\xc3\xa9\xc3\xa9" "def\n", 10));
	core_free(&e);

	/* r CTRL-V with a NUL or an NL changes nothing: no line holds one, as Neovim's do */
	memcpy(text, "abc\n", 4);
	load(4);
	keys("r\x16" "000" "r\x16" "010" "vlr\x16" "000" "\x1b");
	CHECK(text_len(e.buf->text) == 4 && text_has(e.buf->text, 0, "abc\n", 4));
	core_free(&e);

	/* a line at a time and a character at a time: the same text */
	static const char *const OP[] = { "gU", "gu", "g~" };
	for (int o = 0; o < 3; o++) {
		static char one[9000], all[9000];
		char k[32];
		n = 0;
		for (int i = 0; i < 300; i++) {
			const char *c = rnd(9) ? (char[]){ (char)(' ' + rnd(95)), 0 } : ODD[rnd(sizeof ODD / sizeof *ODD)];
			memcpy(text + n, c, strlen(c)), n += strlen(c);
		}
		text[n++] = '\n';
		load(n);
		snprintf(k, sizeof k, "%s$", OP[o]);
		keys(k);
		size_t len = text_read(e.buf->text, 0, all, sizeof all);
		keys("u");
		CHECK(text_has(e.buf->text, 0, text, n) && text_len(e.buf->text) == n);
		keys("0");
		snprintf(k, sizeof k, "%sl", OP[o]);
		for (size_t c = (size_t)-1; c != e.win->col;) c = e.win->col, keys(k), keys("l");
		CHECK(text_read(e.buf->text, 0, one, sizeof one) == len && !memcmp(one, all, len));
		core_free(&e);
	}

	/* one change a line, not one a character */
	for (int i = 0; i < 1000; i++) text[i] = i % 100 == 99 ? '\n' : 'a';
	static const char *const RUN[] = { "gUG", "VGrx" };
	for (int i = 0; i < 2; i++) {
		load(1000);
		keys(RUN[i]);
		undo_hook(e.buf->undo, count, NULL);
		changes = 0;
		keys("u");
		CHECK(changes == 10 && text_has(e.buf->text, 0, text, 1000));
		core_free(&e);
	}

	/* linear: 16 times the lines, not 256 times the time */
	double t = 1e9, few = 1e9;
	for (int i = 0; i < 3; i++) {
		double f = put(PUT), m = put(16 * PUT);
		if (f < few) few = f;
		if (m < t) t = m;
	}
	CHECK(t < 80 * few);
	unlink(path);
	puts("test_keys_long: long lines and many lines at once as the plain way");
	return 0;
}
