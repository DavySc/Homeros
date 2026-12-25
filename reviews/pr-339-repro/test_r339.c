/* Review of PR 339: Ctrl-C at every point of each long command.
   Copy to tests/test_r339.c and run `make test TESTS=r339`.
   Part 1 (argv none): loop_breakcheck polls on every 32nd call, so j calls
   before the command put the poll that sees Ctrl-C at the command's
   (32 - j)th call; j = 32 is loop_int already set as the command starts
   (what a poll in the call before leaves).  After each: the cursor is
   inside the text, Normal mode after the Ctrl-C key, and u gives the text
   back.
   Part 2 (R339=long): commands with a huge count or a wrap that the PR does
   not name, each in a child with Ctrl-C waiting and 5 s. */
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "../src/keys/k.h"

static void feed(Editor *e, const char *s)
{
	for (; *s; s++) keys_feed(e, *s == '\r' ? KEY_ENTER : *s, s[1] != 0);
}

static void text(const char *path, const char *s, size_t n, const char *t)
{
	FILE *f = fopen(path, "w");
	CHECK(f);
	for (size_t i = 0; i < n; i++) fputc(s[i % strlen(s)], f);
	CHECK(fputs(t, f) >= 0 && !fclose(f));
}

static int polled;
static void ctrl_c(void *ctx, int fd) { (void)ctx, (void)fd; loop_int = 1; }
static void sync_(void *ctx, int fd) { (void)ctx, (void)fd; polled = 1; }

static char *all(Editor *e, size_t *n)
{
	*n = text_len(e->buf->text);
	char *s = malloc(*n + 1);
	CHECK(s && text_read(e->buf->text, 0, s, *n) == *n);
	return s;
}

static const char path[] = "/tmp/test_r339.rkt";
static const struct { const char *text, *before, *keys; } T[] = {
	{ "aa b\n", "yl", "P" }, { "aa b\n", "yl", "p" }, { "aa b\n", "yl", "3P" }, { "\naa b\n", "jylk", "P" }, { "\naa b\n", "jylk", "p" },
	{ "aa b\n", "yl", "\x16jjp" }, { "aa b\n", "yl", "vp" }, { "aa b\n", "yl", "gP" }, { "aa b\n", "yy", "p" }, { "aa b\n", "yy", "3P" },
	{ "aa b\n", "yj", "3]p" }, { "aa b\n", "vjy", "3p" }, { "aa b\n", "\x16jly", "3p" },
	{ "aa b\n", "", ">>" }, { "aa b\n", "", ">G" }, { "aa b\n", "", "3>>" }, { "aa b\n", "", "\x16jj>" }, { "(a\n", "", "==" }, { "(a\n", "", "=G" },
	{ "aa b\n", "", "gUU" }, { "aa b\n", "", "gUG" }, { "aa b\n", "", "g~w" }, { "aa b\n", "", "\x16GlgU" }, { "aa b\n", "", "~" }, { "aa b\n", "", "9~" },
	{ "aa b\n", "", "J" }, { "aa b\n", "", "3J" }, { "aa b\n", "", "VGJ" }, { "aa b\n", "", "gJ" }, { "aa b\n", "", "gqq" }, { "aa b\n", "", "gqG" }, { "aa b\n", "", "gqap" },
	{ "aa b\n", "", "Vrx" }, { "aa b\n", "", "VGrx" }, { "aa b\n", "", "\x16jlrx" }, { "aa b\n", "", "vr\r" },
	{ "aa b\n", "qa~0qu", "5@a" }, { "aa b\n", "qaylpq", "50@a" }, { "aa b\n", "qaylPjq", "50@a" }, { "aa b\n", "qaJq", "50@a" }, { "aa b\n", "qa>>jq", "50@a" },
	{ "aa b\n", "qagUlq", "50@a" }, { "aa b\n", "qayyp3Jq", "50@a" }, { "aa b\n", "qagqqjq", "50@a" }, { "aa b\n", "qavrxjq", "50@a" },
	{ "aa b\n", "", "l" }, { "aa b\n", "", "5l" }, { "aa b\n", "", "dl" }, { "aa b\n", "", "\x16" "9lx" }, { "aa b\n", "", "1\x16x" }, { "aa b\n", "", "v3 d" },
	{ "aa b\n", "\x16jy", "3p" }, { "aa b\n", "\x16jy", "50P" }, { "aa b\n", "qa\x16jyPq", "20@a" }, { "aa b\n", "", "3rx" }, { "aa b\n", "qa5lq", "50@a" },
	{ "aa b\n", "ix\x1bu", "50." }, { "aa b\n", "", "50ix\x1b" }, { "aa b\n", "", "50ox\x1b" }, { "aa b\n", "", "\x16jI50\x1b" },
};

static int one(size_t i, int j)
{
	Editor e;
	int fd[2], bad = 0;
	if (getenv("R339_V")) fprintf(stderr, "case %zu j=%d\n", i, j);
	text(path, T[i].text, 400, "end\n");
	CHECK(!core_open(&e, path) && !pipe(fd));
	feed(&e, T[i].before);
	size_t len, now;
	char *was = all(&e, &len);
	int mod = core_modified(e.buf);
	if (j == 32) loop_int = 1;
	else {
		/* the counter is private: a poll that finds the pipe readable is its zero */
		CHECK(write(fd[1], "c", 1) == 1 && !loop_watch(fd[0], sync_, NULL));
		for (polled = 0; !polled;) loop_breakcheck();
		loop_unwatch(fd[0]);
		for (int k = 0; k < j; k++) loop_breakcheck();
		CHECK(!loop_watch(fd[0], ctrl_c, NULL));
	}
	feed(&e, T[i].keys);
	if (j != 32) loop_unwatch(fd[0]);
	loop_int = 0;
	keys_feed(&e, KEY_CTRL_C, 0);
	size_t lines = core_lines(&e), l = e.win->line;
	if (l >= lines || e.win->col > core_line_start(&e, l + 1) - core_line_start(&e, l) || e.mode != MODE_NORMAL) {
		fprintf(stderr, "case %zu (%s then %s) j=%d: cursor line %zu col %zu of %zu lines, mode %d\n", i, T[i].before, T[i].keys, j, l, e.win->col, lines, e.mode);
		bad = 1;
	}
	if (text_len(e.buf->text) != len || core_modified(e.buf) != mod) feed(&e, "u");
	char *got = all(&e, &now);
	if (now != len || memcmp(got, was, len) || core_modified(e.buf) != mod) {
		fprintf(stderr, "case %zu (%s then %s) j=%d: one u does not give the text back (%zu bytes, were %zu)\n", i, T[i].before, T[i].keys, j, now, len);
		bad = 1;
	}
	free(was), free(got);
	close(fd[0]), close(fd[1]);
	core_free(&e);
	return bad;
}

static const char *const L[] = {
	"/a\r2000000000n", "2000000000x", "2000000000~", "2000000000J", "2000000000rx", "2000000000ox\x1b", "2000000000Ax\x1b", "2000000000Rx\x1b",
	"x2000000000u", "xu2000000000\x12", "2000000000gJ", "2000000000>>", "2000000000dd", "2000000000w", "2000000000j", "fa2000000000;",
	"2000000000*", ":s/a/b\r2000000000&", "2000000000g&", ":s/a/b\ru2000000000@:", "2000000000\x05", "2000000000\x04", "2000000000%",
	"2000000000|", "2000000000\x0f", "2000000000g;", "yy2000000000]p", "yl2000000000gp", "yy2000000000gp", "yl\x16G2000000000p", "\x16jy2000000000p", "vjy2000000000p",
	"2000000000i\x16" "065\x1b", "yl2000000000i\x12\"\x1b", "2000000000==", "2000000000gqq", "2000000000\x01", "2000000000yy", "2000000000cwx\x1b",
	"2000000000sx\x1b", "\x16G2000000000Ix\x1b", "2000000000gUU", "2000000000g~~", "2000000000<<", "2000000000}", "2000000000G", "2000000000gg",
	"2000000000\x06", "2000000000\x02", "2000000000zj", "2000000000gt", "2000000000\x17w", "2000000000gv", "2000000000gi\x1b", "2000000000gn",
	"2000000000(", "2000000000]]", "2000000000dw", "2000000000yw", "2000000000cc\x1b", "2000000000S\x1b", "2000000000Cx\x1b", "2000000000D", "2000000000X",
	"2000000000p", "yl2000000000P", "qaxq2000000000@@", ":%s/a/b/g\r", ":g/a/s/a/b/\r", "2000000000:s/a/b\r", "2000000000Y", "2000000000gww",
	"2000000000\x16jx", "v2000000000ad", "2000000000dap", "2000000000yiw", "2000000000zf", "2000000000zo", "2000000000zc", "2000000000ma", "2000000000=j",
	"2000000000!!cat\r", "2000000000gcc", "/a\r2000000000N", "/a\r2000000000gn", "?a\r2000000000n", "2000000000#", "2000000000ta", "2000000000,",
	"2000000000h", "2000000000l", "2000000000k", "2000000000-", "2000000000+", "2000000000_", "2000000000$", "2000000000b", "2000000000e", "2000000000ge", "2000000000{", "2000000000)",
	"2000000000H", "2000000000L", "2000000000\x19", "2000000000\x15", "2000000000\x09", "2000000000n",
};

int main(void)
{
	int bad = 0;
	if (!getenv("R339")) {
		for (size_t i = 0; i < sizeof T / sizeof *T; i++)
			for (int j = 0; j <= 32; j++)
				if (getenv("R339_FROM") ? (size_t)atoi(getenv("R339_FROM")) <= i && i <= (size_t)atoi(getenv("R339_TO")) : !getenv("R339_CASE") || ((size_t)atoi(getenv("R339_CASE")) == i && atoi(getenv("R339_J")) == j)) bad += one(i, j);
		printf("test_r339: %zu commands, Ctrl-C at 33 points each: %d bad\n", sizeof T / sizeof *T, bad);
		unlink(path);
		return bad != 0;
	}
	for (size_t i = 0; i < sizeof L / sizeof *L; i++) {
		fflush(NULL);
		if (getenv("R339_AT") && (size_t)atoi(getenv("R339_AT")) != i) continue;   /* one command, under gdb: no child */
		pid_t p = getenv("R339_AT") ? 0 : fork();
		if (!p) {
			Editor e;
			int fd[2];
			text(path, "aa b\n", 1500, "end\n");
			CHECK(!core_open(&e, path) && !pipe(fd) && write(fd[1], "c", 1) == 1 && !loop_watch(fd[0], ctrl_c, NULL));
			alarm(5);
			feed(&e, L[i]);
			_exit(text_len(e.buf->text) > 100000 ? 3 : 0);
		}
		int st;
		waitpid(p, &st, 0);
		if (st) {
			printf("%zu ", i);
			for (const char *s = L[i]; *s; s++) *s < 32 ? printf("<%02x>", *s) : putchar(*s);
			if (WIFSIGNALED(st)) printf(": %s\n", WTERMSIG(st) == SIGALRM ? "NOT STOPPED in 5 s" : "killed by another signal");
			else printf(": exit %d\n", WEXITSTATUS(st));
			bad++;
		}
	}
	printf("test_r339 long: %d of %zu\n", bad, sizeof L / sizeof *L);
	unlink(path);
	return 0;
}
