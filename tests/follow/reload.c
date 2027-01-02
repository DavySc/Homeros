/* An open file under a random outside writer, saves, edits and undo, for
   tests/follow/ReloadFollow.tla.  Usage: reload HISTORIES SEED.  Prints the
   module with T, the histories, each step <<name, text, modified, changed, odd>>.  A text is the number of
   the file's version it equals, 100 more once edited, 999 any other; odd: the
   file's length is not the one the buffer knows.  Some histories begin with a
   change between the load and the watch.  A move does what the file manager's
   answer() does: a look, the rename (or a copy, as onto another file system),
   core_buf_rename; its look is its own test's (test_tools_oilbuf). */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "loop.h"

static char dir[] = "/tmp/homeros-rtrace-XXXXXX", names[2][64], *path = names[0], vers[100][64];
static int ver;          /* the file's version now */
static int loading, fd, part, gone;   /* read, not watched yet; the outside writer's file, half written, deleted */
static long long skew;   /* time passes only when the test says so */
static Editor e;
static const char *sep;

int clock_gettime(clockid_t c, struct timespec *t)
{
	(void)c;
	long long now = 1000000000000 + skew;
	*t = (struct timespec){ now / 1000000000, now % 1000000000 };
	return 0;
}
static void step(const char *s)
{
	char b[64] = "";
	int v = 999;
	struct stat st;
	long long len = stat(path, &st) ? -1 : st.st_size;
	if (loading) {   /* what was read is version 0 */
		printf("%s<<\"%s\", 0, FALSE, FALSE, %s>>", sep, s, len == (long long)strlen(vers[0]) ? "FALSE" : "TRUE");
		sep = ", ";
		return;
	}
	b[text_read(e.buf->text, 0, b, sizeof b - 1)] = 0;
	for (int i = 0; i <= ver; i++) if (!strcmp(b, vers[i])) v = i; else if (*b == 'x' && *vers[i] && !strcmp(b + 1, vers[i])) v = 100 + i;
	printf("%s<<\"%s\", %d, %s, %s, %s>>", sep, s, v, core_modified(e.buf) ? "TRUE" : "FALSE", e.buf->changed ? "TRUE" : "FALSE",
	       len == (e.buf->id.exists ? (long long)e.buf->id.size : -1) ? "FALSE" : "TRUE");
	sep = ", ";
}
/* the watch's events read, by us or by the 32nd key (loop_breakcheck), which
   may be before or after the change that key belongs to */
static const char *doing;   /* that change, until logged */
static int was;
static void done(void) { if (doing) step(doing); doing = NULL; }
static void seen(void *ctx, int fd)
{
	if (core_modified(e.buf) != was) done();
	core_watch(ctx, fd);
	step("Wake");
}
static void keys(const char *s, const char *k)
{
	doing = s, was = core_modified(e.buf);
	loop_unwatch(e.buf->watch), loop_watch(e.buf->watch, seen, &e);
	for (; *k; k++) keys_feed(&e, *k, 0);
	done();
}
/* 0: none there */
static int wake(void)
{
	struct pollfd p = { e.buf->watch, POLLIN, 0 };
	if (poll(&p, 1, 0) != 1) return 0;
	seen(&e, e.buf->watch);
	return 1;
}
static void turn(const char *s) { wake(); loop_once(0); step(s); }

/* the outside writer's next step; a version is 4 + n bytes */
static void outside(int n)
{
	if (part) {
		ver++;
		snprintf(vers[ver], sizeof *vers, "v%02d%.*s\n", ver, n, "+++++++++++++");
		CHECK(write(fd, vers[ver], strlen(vers[ver])) > 0 && !close(fd));
		step("OutsideData");
	} else {
		CHECK((fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0);
		strcpy(vers[++ver], "?");   /* half written: no text may equal it */
		gone = 0;
		step("OutsideTrunc");
	}
	part = !part;
}
static void outside_delete(void)
{
	CHECK(!unlink(path));
	strcpy(vers[++ver], "?"), gone = 1;
	step("OutsideDelete");
}
/* our own inotify_add_watch wins over libc's: the writer comes in before it */
int inotify_add_watch(int in, const char *p, uint32_t mask)
{
	if (loading) {
		for (int k = rand() % 4; k; k--) if (part || gone || rand() % 3) outside(rand() % 2); else outside_delete();
		loading = 0;
	}
	return (int)syscall(SYS_inotify_add_watch, in, p, mask);
}
static void move(void)
{
	char *to = names[path == names[0]];
	core_watch(&e, e.buf->watch);
	step("MoveLook");
	/* a change after the look, done or not, of another length, as "ok" has it */
	if (!part && !gone && rand() % 4 == 0)
		for (int k = rand() % 2; k >= 0; k--) outside(12 + (e.buf->id.size == 16));
	if (gone) { step("Rename"); return; }
	int copy = !part && rand() % 2;
	if (copy) {
		char b[64];
		int in = open(path, O_RDONLY), out = open(to, O_WRONLY | O_CREAT | O_EXCL, 0644);
		ssize_t n = read(in, b, sizeof b);
		CHECK(in >= 0 && out >= 0 && n >= 0 && write(out, b, (size_t)n) == n && !close(in) && !close(out) && !unlink(path));
		ver++;
		memcpy(vers[ver], vers[ver - 1], sizeof *vers);
		strcpy(vers[ver - 1], "?");
	} else CHECK(!rename(path, to));
	path = to;
	CHECK(!core_buf_rename(&e, e.buf, path));
	step(copy ? "Copy" : "Rename");
}

int main(int argc, char **argv)
{
	CHECK(argc == 3 && mkdtemp(dir) && !setenv("XDG_STATE_HOME", dir, 1));
	srand((unsigned)atoi(argv[2]));
	for (int k = 0; k < 2; k++) snprintf(names[k], sizeof *names, "%s/%c", dir, "fg"[k]);
	puts("---- MODULE FileReloadT ----\nT == {");
	for (int h = atoi(argv[1]); h; h--) {
		sep = "<<";
		fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644), part = ver = gone = 0;
		CHECK(write(fd, strcpy(vers[0], "v00\n"), 4) == 4 && !close(fd));
		loading = 1;
		CHECK(!core_open(&e, path) && !loading);
		step("Look");
		for (int k = 16; k; k--) switch (rand() % 9) {
		case 0: case 1:
			outside(rand() % 2);
			break;
		case 2:
			if (!part && !gone && rand() % 2) outside_delete();
			break;
		case 3: case 4:
			if (wake()) turn("Turn");
			break;
		case 5:
			if (part) break;
			wake();
			skew += 100000000;
			turn("Quiet");
			break;
		case 6:
			if (core_modified(e.buf)) { keys("Undo", "u"); if (rand() % 2) turn("Turn"); }
			else keys("Edit", "ggIx\33");
			break;
		case 7:
			move();
			break;
		default:
			if (part || !core_modified(e.buf)) break;
			ver++;
			vers[ver][text_read(e.buf->text, 0, vers[ver], sizeof *vers - 1)] = 0;
			CHECK(!core_write(&e, e.buf, 1));
			gone = 0;
			step("Save");
		}
		/* a timer still set fires, or its once-a-second deadline would
		   reach into the next history (core_free cancels it) */
		wake(), skew += 100000000, loop_once(0);
		if (part) close(fd);
		printf("%s>>%s\n", *sep == '<' ? sep : "", h > 1 ? "," : "}\n====");
		core_free(&e);
		unlink(path);
	}
	return 0;
}
