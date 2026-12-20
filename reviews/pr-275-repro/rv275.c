/* Review of PR 275: probes of buf_reload's follow path.  Build as a test:
   cp reviews/pr-275-repro/rv275.c tests/test_zzrv.c && make test TESTS=zzrv
   (remove tests/test_zzrv.c afterwards).  Each probe prints what it saw;
   nothing is CHECKed but the set-up, so one run shows every result.
   RV=diff SEED=n runs the differential probe alone. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "loop.h"
#include "undo.h"
#include "core.h"

static char dir[] = "/tmp/homeros-rv-XXXXXX", path[256], path2[256];

static void put(const char *p, const char *s, size_t n)
{
	int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	CHECK(fd >= 0 && write(fd, s, n) == (ssize_t)n);
	close(fd);
}
static size_t slurp(const char *p, char *b, size_t n)
{
	int fd = open(p, O_RDONLY);
	if (fd < 0) return 0;
	ssize_t r = read(fd, b, n);
	close(fd);
	return r < 0 ? 0 : (size_t)r;
}
static void settle(void) { for (long long t = loop_now(); loop_now() - t < 200000000; ) loop_once(50); }
/* bytes appended from outside, the watch's event read and its timer run */
static void append(Editor *e, Buf *b, const char *p, const char *s, size_t n)
{
	int a = open(p, O_WRONLY | O_APPEND);
	struct pollfd pf = { b->watch, POLLIN, 0 };
	CHECK(a >= 0 && write(a, s, n) == (ssize_t)n && !close(a) && poll(&pf, 1, 1000) == 1);
	core_watch(e, b->watch);
	settle();
}
static void feed(Editor *e, const char *k) { for (; *k; k++) keys_feed(e, *k == '~' ? KEY_ESC : *k == '^' ? 0x12 : *k, 0); }
static void show(const char *what, Editor *e)
{
	static char t[1 << 16];
	size_t n = text_read(e->buf->text, 0, t, sizeof t - 1);
	printf("    %-34s text \"", what);
	for (size_t i = 0; i < n && i < 60; i++) t[i] == '\n' ? printf("\\n") : t[i] == '\r' ? printf("\\r") : putchar(t[i]);
	printf("\" seq %lu empty %d noeol %d dos %d modified %d\n", undo_seq(e->buf->undo), !!(e->buf->flags & CORE_EMPTY),
	       e->buf->noeol, e->buf->dos, core_modified(e->buf));
}
static void file(const char *what)
{
	char f[256];
	size_t n = slurp(path, f, sizeof f);
	printf("    %-34s file %zu bytes \"", what, n);
	for (size_t i = 0; i < n; i++) f[i] == '\n' ? printf("\\n") : f[i] == '\r' ? printf("\\r") : putchar(f[i]);
	puts("\"");
}

/* 1: a file made in the editor, saved, appended to outside, then u and :w */
static void empty_undo(void)
{
	Editor e;
	puts("  P1 new empty file, ihello<Esc>, :w, outside appends \"world\\n\", u, :w");
	put(path, "", 0);
	CHECK(!core_open(&e, path));
	feed(&e, "ihello~");
	CHECK(!core_write(&e, e.buf, 0));
	append(&e, e.buf, path, "world\n", 6);
	show("after the append", &e);
	feed(&e, "u");
	show("after u", &e);
	printf("    core_lines %zu, core_write %d (%s)\n", core_lines(&e), core_write(&e, e.buf, 0), e.msg);
	file("after :w");
	core_free(&e);
	puts("  P1b \"a\\n\", dd, :w (0 bytes), outside appends \"\\nx\\n\", u, CTRL-R, :w");
	put(path, "a\n", 2);
	CHECK(!core_open(&e, path));
	feed(&e, "dd");
	CHECK(!core_write(&e, e.buf, 0));
	append(&e, e.buf, path, "\nx\n", 3);
	show("after the append", &e);
	feed(&e, "u");
	show("after u", &e);
	feed(&e, "^");
	show("after CTRL-R", &e);
	printf("    core_write %d (%s)\n", core_write(&e, e.buf, 0), e.msg);
	file("after :w");
	core_free(&e);
}

/* 2: the last line had no newline and is then continued */
static void partial(void)
{
	Editor e;
	puts("  P2 \"a\\nbc\" (no newline), outside appends \"def\\n\", then \"g\\nh\", then \"\\n\"");
	put(path, "a\nbc", 4);
	CHECK(!core_open(&e, path));
	show("opened", &e);
	append(&e, e.buf, path, "def\n", 4);
	show("after \"def\\n\"", &e);
	append(&e, e.buf, path, "g\nh", 3);
	show("after \"g\\nh\"", &e);
	append(&e, e.buf, path, "\n", 1);
	show("after \"\\n\"", &e);
	append(&e, e.buf, path, "i", 1);
	show("after \"i\"", &e);
	append(&e, e.buf, path, "j\n", 2);
	show("after \"j\\n\"", &e);
	core_free(&e);
}

/* 3: CRLF, and a file rewritten with the same bytes */
static void crlf(void)
{
	Editor e;
	puts("  P3 \"a\\r\\nb\\r\\n\", outside appends \"c\\r\\n\", then \"d\\n\"; then the same bytes written again");
	put(path, "a\r\nb\r\n", 6);
	CHECK(!core_open(&e, path));
	show("opened", &e);
	append(&e, e.buf, path, "c\r\n", 3);
	show("after \"c\\r\\n\"", &e);
	append(&e, e.buf, path, "d\n", 2);
	show("after \"d\\n\"", &e);
	char f[64];
	size_t n = slurp(path, f, sizeof f);
	put(path, f, n);
	struct pollfd pf = { e.buf->watch, POLLIN, 0 };
	CHECK(poll(&pf, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	show("after the same bytes again", &e);
	core_free(&e);
}

/* 4: two windows, marks, the cursor on the last line, a buffer that is
   not the current one */
static void windows(void)
{
	Editor e;
	puts("  P4 two windows on the file and a second buffer current");
	put(path, "one\ntwo\nthree\n", 14);
	put(path2, "other\n", 6);
	CHECK(!core_open(&e, path));
	feed(&e, "Gmajmb:split\rgg:e ");
	feed(&e, path2);
	feed(&e, "\r");
	Buf *b = NULL;
	for (Buf *x = e.bufs; x; x = x->next) if (x->path && !strcmp(x->path, path)) b = x;
	CHECK(b && b != e.buf && b->watch >= 0);
	unsigned long seq = undo_seq(b->undo);
	append(&e, b, path, "four\nfive\n", 10);
	printf("    other buffer: lines %zu seq %lu -> %lu, mark a line %zu set %d, current buffer \"%s\"\n",
	       text_lines(b->text), seq, undo_seq(b->undo), b->mark[0].line, b->mark[0].set, e.buf->path);
	for (Win *w = e.wins; w; w = w->next) printf("    window on %s: line %zu col %zu\n", w->buf->path, w->line, w->col);
	core_free(&e);
}

/* 5: the differential probe.  Editor B (a child process: the keys module
   keeps state per process) gets random keys and saves, and no appends;
   editor A gets the same keys, and its file is appended to from outside
   at the steps where B had no changes.  Every key works on a line both
   have ({k}G first), so A's text must be B's text and then everything
   appended, with B's undo state and modified flag, and never CORE_EMPTY. */
typedef struct { char op[24]; unsigned long seq; int mod, empty, noeol; size_t n; } Rec;
static char btext[1 << 16];

static void run_b(unsigned seed, int steps, int noempty, FILE *out)
{
	Editor B;
	rng = 88172645463325252ULL + seed * 7919ULL;
	for (int i = 0; i < 20; i++) rnd(2);
	put(path2, "l1\nl2 x\n\tl3\nl4\nl5\n", 18);
	CHECK(!core_open(&B, path2));
	for (int s = 0; s < steps; s++) {
		Rec r = { 0 };
		size_t lb = core_lines(&B);
		unsigned k = 1 + rnd((unsigned)lb), c = rnd(12);
		int empty = !!(B.buf->flags & CORE_EMPTY);
		/* an empty B: A's file has 0 bytes and its buffer one "\n", so the file is not the buffer grown */
		if (c == 0 && !core_modified(B.buf) && !empty) snprintf(r.op, sizeof r.op, "append");
		else if (c <= 2) {
			int w = core_write(&B, B.buf, 1);
			if (B.mode != MODE_NORMAL || w) { printf("    B: mode %d, :w %d (%s) at step %d\n", B.mode, w, B.msg, s); fflush(stdout); _exit(1); }
			snprintf(r.op, sizeof r.op, ":w");
		} else {
			static const char *ks[] = { "x", "dd", "yyP", "iq~", "Oz~", "u", "^", "u", "^", "u", "dd", "J", "o~", "0D" };
			const char *key = ks[rnd(sizeof ks / sizeof *ks)];
			/* J on B's last line joins A's first appended line; an empty B has no line in A */
			if (*key == 'J' && k == lb) continue;
			if (empty && *key != 'u' && *key != '^') continue;
			if (noempty && lb == 1 && (*key == 'd' || *key == 'J')) continue;
			snprintf(r.op, sizeof r.op, "%uG%s", k, key);
			feed(&B, r.op);
		}
		r.seq = undo_seq(B.buf->undo), r.mod = core_modified(B.buf), r.empty = !!(B.buf->flags & CORE_EMPTY), r.noeol = B.buf->noeol;
		r.n = r.empty ? 0 : text_read(B.buf->text, 0, btext, sizeof btext);
		fwrite(&r, sizeof r, 1, out), fwrite(btext, 1, r.n, out);
	}
	fclose(out);
	_exit(0);
}

static int diff(unsigned seed, int steps, int noempty)
{
	static char tail[1 << 16], a[1 << 17], rec[300];
	size_t nt = 0;
	static Editor A;   /* static: the yank flash timer (unflash) outlives core_free and writes the Editor */
	int appends = 0, s = 0;
	const char *why = NULL;
	Rec r;
	snprintf(rec, sizeof rec, "%s/rec", dir);
	fflush(stdout);
	pid_t pid = fork();
	CHECK(pid >= 0);
	if (!pid) run_b(seed, steps, noempty, fopen(rec, "w"));
	int st;
	CHECK(waitpid(pid, &st, 0) == pid && WIFEXITED(st) && !WEXITSTATUS(st));
	FILE *in = fopen(rec, "r");
	put(path, "l1\nl2 x\n\tl3\nl4\nl5\n", 18);
	CHECK(in && !core_open(&A, path));
	for (; !why && fread(&r, sizeof r, 1, in) == 1; s++) {
		CHECK(fread(btext, 1, r.n, in) == r.n);
		if (!strcmp(r.op, "append")) {
			char add[16];
			int n = snprintf(add, sizeof add, "t%d\n", appends++);
			unsigned long seq = undo_seq(A.buf->undo);
			if (core_modified(A.buf)) { why = "A has changes where B has none"; break; }
			append(&A, A.buf, path, add, (size_t)n);
			if (undo_seq(A.buf->undo) != seq) { why = "the append made an undo step"; break; }
			memcpy(tail + nt, add, (size_t)n), nt += (size_t)n;
		} else if (!strcmp(r.op, ":w")) {
			if (core_write(&A, A.buf, 0)) { why = A.msg; break; }
			size_t nf = slurp(path, a, sizeof a), want = r.n + nt - (A.buf->noeol && r.n + nt ? 1 : 0);
			if (nf != want || memcmp(a, btext, r.n) || memcmp(a + r.n, tail, nf - r.n)) { why = ":w saved other bytes than B's text and the appended lines"; printf("    saved %zu bytes, B's text %zu, appended %zu\n", nf, r.n, nt); break; }
		} else feed(&A, r.op);
		size_t na = text_read(A.buf->text, 0, a, sizeof a);
		if (getenv("RVTEXT")) printf("    %d %s\n", s, r.op);
		if (nt && (A.buf->flags & CORE_EMPTY)) why = "CORE_EMPTY with appended text";
		else if (nt + r.n ? na != r.n + nt || memcmp(a, btext, r.n) || memcmp(a + r.n, tail, nt) : !(A.buf->flags & CORE_EMPTY)) why = "text";
		else if (undo_seq(A.buf->undo) != r.seq) why = "undo_seq";
		else if (core_modified(A.buf) != r.mod) why = "modified";
		if (why) {
			printf("    A \""); for (size_t i = 0; i < na; i++) a[i] == '\n' ? printf("\\n") : putchar(a[i]);
			printf("\" seq %lu modified %d empty %d\n    B \"", undo_seq(A.buf->undo), core_modified(A.buf), !!(A.buf->flags & CORE_EMPTY));
			for (size_t i = 0; i < r.n; i++) btext[i] == '\n' ? printf("\\n") : putchar(btext[i]);
			printf("\" seq %lu modified %d empty %d, appended %zu bytes\n", r.seq, r.mod, r.empty, nt);
		}
	}
	if (why) printf("    seed %u step %d after \"%s\": %s\n", seed, s, r.op, why);
	fclose(in);
	core_free(&A);
	return why ? -1 : appends;
}

int main(void)
{
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f", dir);
	snprintf(path2, sizeof path2, "%s/g", dir);
	const char *rv = getenv("RV");
	if (!rv) { empty_undo(); partial(); crlf(); windows(); return 0; }
	unsigned s0 = getenv("SEED") ? (unsigned)atoi(getenv("SEED")) : 1, n = getenv("N") ? (unsigned)atoi(getenv("N")) : 10;
	int bad = 0, apps = 0;
	for (unsigned s = s0; s < s0 + n; s++) {
		int r = diff(s, 150, !strcmp(rv, "noempty"));
		if (r < 0) bad++; else apps += r;
	}
	printf("  differential (%s): seeds %u..%u, %d failed, %d appends in the passing ones\n", rv, s0, s0 + n - 1, bad, apps);
	return 0;
}
