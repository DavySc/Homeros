/* Review of PR 339, merge-only look at bc6a23e3: Ctrl-C while a command is
   replayed at 30 other cursors (mc_clock_edge()).  Copy to
   tests/test_r339mc.c and run `make test TESTS=r339mc`.
   Ctrl-C is seen at the m-th poll after the command's first key, the
   polls shifted by j calls (see test_r339.c).  After each: Normal mode
   after the Ctrl-C key, no replay left running, the cursor inside the
   text, one u gives the text back, and an x after that still deletes at
   every cursor. */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "../src/keys/k.h"

static Editor e;
static void feed(const char *s)
{
	for (; *s; s++) keys_input(&e, *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}

static int polled, left;
static void ctrl_c(void *ctx, int fd) { (void)ctx, (void)fd; if (!--left) loop_int = 1; }
static void sync_(void *ctx, int fd) { (void)ctx, (void)fd; polled = 1; }

static char *all(size_t *n)
{
	*n = text_len(e.buf->text);
	char *s = malloc(*n + 1);
	CHECK(s && text_read(e.buf->text, 0, s, *n) == *n);
	return s;
}

static const struct { const char *before, *keys; } T[] = {
	{ "", "x" }, { "", "~" }, { "", "vl~" }, { "", "v~" }, { "", "rX" }, { "", "ix\x1b" }, { "", "3ix\x1b" }, { "", ">>" }, { "", "dw" },
	{ "", "yyp" }, { "", "vlrx" }, { "", "J" }, { "", "gUw" }, { "", "A!\x1b" }, { "", "cwzz\x1b" }, { "", "ox\x1b" }, { "yl", "p" }, { "yl", "20p" },
	{ "xu", "." }, { "qa~0qu", "@a" }, { "qa~0qu", "5@a" }, { "", "Vd" }, { "", "vly" }, { "", "gqq" }, { "", "==" }, { "", "\x16jlx" },
};

static int one(size_t i, int j, int m)
{
	static const char path[] = "/tmp/test_r339mc.txt";
	int fd[2], bad = 0;
	FILE *f = fopen(path, "w");
	CHECK(f);
	for (int k = 0; k < 80; k++) fputs("aa bb cc\n", f);
	CHECK(!fclose(f) && !core_open(&e, path) && !pipe(fd));
	feed(T[i].before);
	feed("Q");
	for (int k = 0; k < 30; k++) feed("jQ");
	feed("j");
	size_t len, now;
	char *was = all(&len);
	long nc = (long)(e.buf->mc.n / sizeof(MCursor));
	CHECK(nc == 31);
	CHECK(write(fd[1], "c", 1) == 1 && !loop_watch(fd[0], sync_, NULL));
	for (polled = 0; !polled;) loop_breakcheck();
	loop_unwatch(fd[0]);
	for (int k = 0; k < j; k++) loop_breakcheck();
	left = m;
	CHECK(!loop_watch(fd[0], ctrl_c, NULL));
	feed(T[i].keys);
	loop_unwatch(fd[0]);
	int seen = loop_int;
	loop_int = 0;
	keys_input(&e, KEY_CTRL_C, 0);
	size_t lines = core_lines(&e), l = e.win->line;
	if (l >= lines || e.win->col > core_line_start(&e, l + 1) - core_line_start(&e, l) || e.mode != MODE_NORMAL || mc_replay || VIsual_active) {
		fprintf(stderr, "case %zu (%s) j=%d m=%d: line %zu col %zu of %zu lines, mode %d, replay %d, Visual %d\n", i, T[i].keys, j, m, l, e.win->col, lines, e.mode, mc_replay, VIsual_active);
		bad = 1;
	}
	if (getenv("R339_V")) fprintf(stderr, "case %zu j=%d m=%d: seen %d, %zu bytes (were %zu)\n", i, j, m, seen, text_len(e.buf->text), len);
	now = text_len(e.buf->text);
	char *got = all(&now);
	if (now != len || memcmp(got, was, len)) feed("u");
	free(got);
	got = all(&now);
	if (now != len || memcmp(got, was, len)) {
		fprintf(stderr, "case %zu (%s) j=%d m=%d: one u does not give the text back (%zu bytes, were %zu)\n", i, T[i].keys, j, m, now, len);
		bad = 1;
	}
	nc = (long)(e.buf->mc.n / sizeof(MCursor));
	feed("x");
	if (!bad && text_len(e.buf->text) != len - (size_t)nc - 1) {
		fprintf(stderr, "case %zu (%s) j=%d m=%d: x after it deleted %zu bytes with %ld cursors\n", i, T[i].keys, j, m, len - text_len(e.buf->text), nc);
		bad = 1;
	}
	free(was), free(got);
	close(fd[0]), close(fd[1]);
	core_free(&e);
	return bad;
}

int main(void)
{
	int bad = 0, n = 0;
	for (size_t i = 0; i < sizeof T / sizeof *T; i++)
		for (int m = 1; m <= 6; m++)
			for (int j = 0; j < 32; j++) bad += one(i, j, m), n++;
	fprintf(stderr, "%d runs, %d bad\n", n, bad);
	return bad != 0;
}
