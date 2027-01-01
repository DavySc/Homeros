/* The journal through the core: random keys with saves, then a crash (the
   journal's bytes kept, the editor dropped), then a reopen, 500 times: the
   reopened buffer has the text and flags the crashed one had, and noeol
   too unless the buffer is empty (an empty buffer saves 0 bytes either way);
   it is marked modified exactly when the text differs from the file.  Also:
   an outside change reads a buffer without changes again (autoread) and
   gives one with changes W11 at the next edit, E13 at a plain :w, and a
   recovered buffer whose file changed since keeps the old identity, so :w
   is refused there too.  And a text without a name: recovered by core_left,
   which counts none it could not open; with no journal to be had it says E303
   once, not at every key. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/syscall.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "loop.h"
#include "undo.h"
#include "core.h"

static char dir[] = "/tmp/homeros-core-XXXXXX", path[256], jname[700];
static void put(const char *p, const char *s);

/* the test's own inotify_add_watch wins over libc's: armed, it lets an
   outside writer in just before the watch is added */
static int late;
int inotify_add_watch(int fd, const char *p, uint32_t mask)
{
	if (late) { late = 0; put(path, "late\n"); }
	return (int)syscall(SYS_inotify_add_watch, fd, p, mask);
}

/* and its fsync: armed, a directory's fails */
static int no_dirsync;
int fsync(int fd)
{
	struct stat st;
	if (no_dirsync && !fstat(fd, &st) && S_ISDIR(st.st_mode)) { errno = EIO; return -1; }
	return (int)syscall(SYS_fsync, fd);
}

static void put(const char *p, const char *s)
{
	int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	CHECK(fd >= 0 && write(fd, s, strlen(s)) == (ssize_t)strlen(s));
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

/* drops the editor as a crash would: the clean close removes the journal,
   so its bytes are put back */
static void crash(Editor *e)
{
	static char j[1 << 20];
	size_t n = slurp(jname, j, sizeof j);
	core_free(e);
	int fd = open(jname, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	CHECK(fd >= 0 && write(fd, j, n) == (ssize_t)n);
	close(fd);
}

static void sessions(void)
{
	static const int keys[] = { 'h', 'j', 'k', 'l', '0', '$', 'w', 'b', 'G', 'x', 'd', 'i', 'a', 'I', 'A',
		'o', 'O', 'u', KEY_CTRL_R, KEY_ESC, KEY_ENTER, KEY_BS, KEY_TAB, ' ', 'q', 0xE9, '2', -1 };
	static const char *texts[] = { "ab \xce\xbb" "d\n\tef\n\n  gh", "", "x\n", "no eol" };
	static char a[1 << 16], b[1 << 16], f[1 << 16];
	int recovered = 0;
	for (int s = 0; s < 500; s++) {
		Editor e, g;
		put(path, texts[rnd(4)]);
		CHECK(!core_open(&e, path));
		for (int i = 0, n = (int)rnd(40); i < n; i++) {
			int k = keys[rnd(sizeof keys / sizeof *keys)];
			if (k < 0) { if (e.mode == MODE_NORMAL) core_write(&e, e.buf, 0); }
			else keys_feed(&e, k, i + 1 < n);
		}
		size_t na = text_read(e.buf->text, 0, a, sizeof a);
		unsigned flags = e.buf->flags;
		int noeol = e.buf->noeol;
		crash(&e);
		CHECK(!core_open(&g, path));
		size_t nb = text_read(g.buf->text, 0, b, sizeof b), nf = slurp(path, f, sizeof f);
		/* what each would save: states that save the same bytes are one state
		   (one empty line with noeol saves 0 bytes, as the empty buffer does,
		   and a 0-byte file reads back empty: Neovim's ML_EMPTY) */
		size_t sa = flags & CORE_EMPTY ? 0 : na - (noeol ? 1 : 0);
		size_t sb = g.buf->flags & CORE_EMPTY ? 0 : nb - (g.buf->noeol ? 1 : 0);
		CHECK(sb == sa && !memcmp(a, b, sa));
		/* recovered exactly when the crashed buffer would save something else
		   than the file has; then the buffer itself comes back */
		int differs = !(sa == nf && !memcmp(a, f, nf));
		CHECK(core_modified(g.buf) == differs);
		if (differs) {
			CHECK(nb == na && !memcmp(a, b, na) && g.buf->flags == flags);
			CHECK((flags & CORE_EMPTY) || g.buf->noeol == noeol);
		}
		recovered += differs;
		core_free(&g);
	}
	printf("  500 crashed sessions reopened exactly (%d with unsaved text recovered)\n", recovered);
}

/* past the watch's quiet time (100 ms), its timer run */
static void settle(void)
{
	for (long long t = loop_now(); loop_now() - t < 200000000; ) loop_once(50);
}

/* the file replaced from outside, the watch's event read and its timer run */
static void outside_put(Editor *e, const char *s)
{
	char other[300];
	snprintf(other, sizeof other, "%s/other", dir);
	put(other, s);
	CHECK(!rename(other, path));
	struct pollfd p = { e->buf->watch, POLLIN, 0 };
	CHECK(poll(&p, 1, 1000) == 1);
	core_watch(e, e->buf->watch);
	settle();
}

static void outside(void)
{
	Editor e;
	put(path, "one\n");
	CHECK(!core_open(&e, path) && e.buf->watch >= 0);
	/* 'autoread' (Davy, 2026-12-04): a buffer without changes is read
	   again, as one change u undoes, with no warning */
	outside_put(&e, "outside\n");
	size_t n;
	const unsigned char *l = core_line(&e, 0, &n);
	CHECK(n == 7 && !memcmp(l, "outside", 7) && !core_modified(e.buf) && !e.buf->changed);
	struct stat sb;   /* as saved: the journal empty, a plain :w writes */
	CHECK(!stat(jname, &sb) && sb.st_size == 0);
	keys_feed(&e, 'x', 0);
	CHECK(!strstr(e.msg, "W11") && !core_write(&e, e.buf, 0));
	/* one with changes keeps them, warned at its next edit */
	keys_feed(&e, 'x', 0);
	outside_put(&e, "outside 2\n");
	l = core_line(&e, 0, &n);
	CHECK(n == 5 && !memcmp(l, "tside", 5));
	keys_feed(&e, 'x', 0);
	CHECK(strstr(e.msg, "W11"));
	e.msg[0] = 0;
	keys_feed(&e, 'x', 0);
	CHECK(!strstr(e.msg, "W11"));                     /* once */
	outside_put(&e, "outside 2\n");
	keys_feed(&e, 'x', 0);
	CHECK(!strstr(e.msg, "W11"));                     /* once, whatever changes next */
	CHECK(core_write(&e, e.buf, 0) == -1 && strstr(e.msg, "E13"));
	/* its changes undone, the file it missed is read */
	for (int i = 0; i < 4; i++) keys_feed(&e, 'u', 0);
	settle();
	l = core_line(&e, 0, &n);
	CHECK(n == 9 && !memcmp(l, "outside 2", 9) && !core_modified(e.buf) && !e.buf->changed);
	/* and what was typed is not gone: g- goes to it, g+ back to the file's */
	keys_feed(&e, 'g', 0), keys_feed(&e, '-', 0);
	l = core_line(&e, 0, &n);
	CHECK(memcmp(l, "outside 2", 9) && core_modified(e.buf));
	keys_feed(&e, 'g', 0), keys_feed(&e, '+', 0);
	l = core_line(&e, 0, &n);
	CHECK(n == 9 && !memcmp(l, "outside 2", 9) && !core_modified(e.buf));
	/* a file cut short under the cursor: the cursor on its last line */
	outside_put(&e, "1\n2\n3\n4\n5\n");
	keys_feed(&e, 'G', 0);
	outside_put(&e, "1\n2\n");
	CHECK(e.win->line == 1 && core_lines(&e) == 2);
	/* :e! after a change that left the start of the file: one undo step */
	keys_feed(&e, 'd', 0), keys_feed(&e, 'd', 0);
	for (const char *k = ":e!\r"; *k; k++) keys_feed(&e, *k, 0);
	CHECK(core_lines(&e) == 2);
	keys_feed(&e, 'u', 0);
	CHECK(core_lines(&e) == 1);
	keys_feed(&e, 0x12, 0);
	/* a writer's O_TRUNC has an event before its data's: read once, when
	   the file is quiet, the cursor kept (review of PR 239) */
	outside_put(&e, "a\nb\nc\n");
	keys_feed(&e, 'g', 0), keys_feed(&e, 'g', 0), keys_feed(&e, 'j', 0);
	int fd = open(path, O_WRONLY | O_TRUNC);
	struct pollfd p = { e.buf->watch, POLLIN, 0 };
	CHECK(fd >= 0 && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	loop_once(0);                                       /* the loop between the writer's steps */
	CHECK(write(fd, "a\nB\nc\nd\n", 8) == 8 && !close(fd) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	CHECK(e.win->line == 1 && core_lines(&e) == 4);
	keys_feed(&e, 'u', 0);
	CHECK(core_lines(&e) == 3);                         /* one undo step */
	keys_feed(&e, 0x12, 0);
	/* the changes undone between those two steps: read after the second */
	keys_feed(&e, 'x', 0);
	CHECK((fd = open(path, O_WRONLY | O_TRUNC)) >= 0 && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	keys_feed(&e, 'u', 0);
	loop_once(0);
	CHECK(core_lines(&e) == 4);
	CHECK(write(fd, "a\nb\n", 4) == 4 && !close(fd) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	CHECK(core_lines(&e) == 2);
	/* deleted while it has changes: a plain :w makes it again */
	keys_feed(&e, 'x', 0);
	CHECK(!unlink(path) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	CHECK(core_modified(e.buf) && !core_write(&e, e.buf, 0) && !access(path, F_OK));
	/* 'undoreload' 10000: a buffer of 10000 lines read with an undo step,
	   past it none, the history gone (Neovim, measured) */
	static char big[20004];
	for (int i = 0; i < 10001; i++) big[2 * i] = 'x', big[2 * i + 1] = '\n';
	big[20000] = 0;
	outside_put(&e, big);
	big[20000] = 'x', big[0] = 'z';                     /* not only grown */
	outside_put(&e, big);
	keys_feed(&e, 'u', 0);
	CHECK(core_lines(&e) == 10000);
	keys_feed(&e, 0x12, 0);
	big[20002] = 'y', big[0] = 'w';                     /* "y" with no newline */
	outside_put(&e, big);
	keys_feed(&e, 'u', 0);
	CHECK(core_lines(&e) == 10002);
	/* the old history's marks go with it: its group 2, a join, does not
	   join the new history's group 2 (review of PR 249) */
	for (const char *k = "10Gx5GJ"; *k; k++) keys_feed(&e, *k, 0);
	CHECK(!core_write(&e, e.buf, 0));
	big[0] = 'v';
	outside_put(&e, big);
	for (const char *k = "10Gx20Gyypjmbjmckku"; *k; k++) keys_feed(&e, *k, 0);
	CHECK(e.buf->mark['b' - 'a'].set && e.buf->mark['c' - 'a'].set && core_lines(&e) == 10002);
	/* past 10000 lines too, a file that only grew keeps the history */
	keys_feed(&e, 'x', 0);
	CHECK(!core_write(&e, e.buf, 0));
	int a = open(path, O_WRONLY | O_APPEND);
	CHECK(a >= 0 && write(a, "\nz\n", 3) == 3 && !close(a) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	keys_feed(&e, 'u', 0);
	CHECK(core_lines(&e) == 10003 && core_modified(e.buf));
	keys_feed(&e, 0x12, 0);
	/* a folder in its place (cannot be read: marked), then a file: read */
	CHECK(!unlink(path) && !mkdir(path, 0700) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	CHECK(core_lines(&e) == 10003 && e.buf->changed && !rmdir(path));
	/* deleted: the text stays (Neovim's E211), also past 10000 lines, where
	   the history would go with it, and a plain :w makes the file again */
	CHECK(poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	CHECK(core_lines(&e) == 10003 && strstr(e.msg, "E211") && !e.buf->changed && !core_write(&e, e.buf, 0) && !access(path, F_OK));
	/* deleted, then made again by its writer: read; meanwhile a change
	   beside it says nothing again */
	CHECK(!unlink(path) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	*e.msg = 0;
	CHECK(!mkdir(path, 0700) && !rmdir(path) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	CHECK(!*e.msg);
	/* a file that grew from what is shown: its end appended, its noeol
	   too; one that only starts the same but for a byte: read with an undo
	   step (review of PR 275) */
	outside_put(&e, "x");
	outside_put(&e, "x\ny\n");
	CHECK(core_lines(&e) == 2 && !e.buf->noeol);
	outside_put(&e, "x\nyz\nw\n");
	l = core_line(&e, 1, &n);
	CHECK(core_lines(&e) == 3 && n == 2 && !memcmp(l, "yz", 2));
	keys_feed(&e, 'u', 0);
	l = core_line(&e, 1, &n);
	CHECK(core_lines(&e) == 2 && n == 1 && *l == 'y');
	keys_feed(&e, 0x12, 0);
	/* an undo back to an empty buffer, a log's end appended since: not
	   empty, so :w writes it */
	outside_put(&e, "");
	for (const char *k = "ihello\x1b"; *k; k++) keys_feed(&e, *k, 0);
	CHECK(!core_write(&e, e.buf, 0));
	a = open(path, O_WRONLY | O_APPEND);
	CHECK(a >= 0 && write(a, "world\n", 6) == 6 && !close(a) && poll(&p, 1, 1000) == 1);
	core_watch(&e, e.buf->watch);
	settle();
	keys_feed(&e, 'u', 0);
	CHECK(!core_write(&e, e.buf, 0));
	char w[16];
	CHECK(slurp(path, w, sizeof w) == 7 && !memcmp(w, "\nworld\n", 7));
	outside_put(&e, "outside 3\n");
	l = core_line(&e, 0, &n);
	CHECK(n == 9 && !memcmp(l, "outside 3", 9) && !core_modified(e.buf) && !e.buf->changed);
	/* a file that keeps changing, a log, is read at least once a second
	   (Davy, 2026-12-12): a line appended every 50 ms */
	long long t0 = loop_now();
	unsigned long seq = undo_seq(e.buf->undo);
	for (int i = 0; i < 40 && core_lines(&e) == 1; i++) {
		a = open(path, O_WRONLY | O_APPEND);
		CHECK(a >= 0 && write(a, "+\n", 2) == 2 && !close(a) && poll(&p, 1, 1000) == 1);
		core_watch(&e, e.buf->watch);
		for (long long t = loop_now(); loop_now() - t < 50000000; ) loop_once(10);
	}
	CHECK(core_lines(&e) > 1 && loop_now() - t0 < 1500000000);
	settle();
	/* a file that only grew: no undo step, the history kept (Davy, 2026-12-18) */
	CHECK(undo_seq(e.buf->undo) == seq && !core_modified(e.buf));
	/* a second past the first change while the loop was held: read at once */
	size_t had = core_lines(&e);
	for (int i = 0; i < 2; i++) {
		a = open(path, O_WRONLY | O_APPEND);
		CHECK(a >= 0 && write(a, "+\n", 2) == 2 && !close(a) && poll(&p, 1, 1000) == 1);
		core_watch(&e, e.buf->watch);
		if (!i) nanosleep(&(struct timespec){ 1, 100000000 }, NULL);
	}
	for (long long t = loop_now(); loop_now() - t < 50000000; ) loop_once(10);
	CHECK(core_lines(&e) == had + 2);
	keys_feed(&e, 'x', 0);
	/* crashed now; the file changes again before the reopen */
	crash(&e);
	put(path, "again\n");
	CHECK(!core_open(&e, path) && core_modified(e.buf) && strstr(e.msg, "changed since"));
	CHECK(core_write(&e, e.buf, 0) == -1 && strstr(e.msg, "E13"));
	char b[64];
	CHECK(slurp(path, b, sizeof b) == 6 && !memcmp(b, "again\n", 6));
	CHECK(!core_write(&e, e.buf, 1));                 /* :w! */
	core_free(&e);
	CHECK(access(jname, F_OK));                         /* a clean close leaves no journal */
	puts("  outside change: read again without changes once quiet (autoread), as saved, the cursor on the file's end if cut short, one undo step up to 10000 lines; with them W11 once at the next edit, E13 at :w, read once undone, kept across a crash; :w! writes");
}

static void put_journal(const char *j, size_t n)
{
	int fd = open(jname, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	CHECK(fd >= 0 && write(fd, j, n) == (ssize_t)n);
	close(fd);
}

/* One empty line with noeol saves 0 bytes, as the empty buffer does: after
   a crash the file's empty buffer comes back, unmodified (review by thread 0
   of package 5's keys: d$ ... dw reaches it, as in Neovim). */
static void empty_pair(void)
{
	Editor e;
	put(path, "a");
	CHECK(!core_open(&e, path) && e.buf->noeol);
	keys_feed(&e, 'x', 0);
	CHECK(text_len(e.buf->text) == 1 && !(e.buf->flags & CORE_EMPTY) && e.buf->noeol);
	crash(&e);
	put(path, "");
	CHECK(!core_open(&e, path) && (e.buf->flags & CORE_EMPTY) && !core_modified(e.buf));
	core_free(&e);
	puts("  one empty line with noeol and the empty buffer: the same saved state across a crash");
}

/* A power loss right after :w can bring back the journal from before it:
   equal bytes are nothing to recover, whatever FileId the journal holds. */
static void after_save(void)
{
	static char j[1 << 16];
	Editor e;
	put(path, "one\n");
	CHECK(!core_open(&e, path));
	keys_feed(&e, 'x', 0);
	size_t n = slurp(jname, j, sizeof j);
	CHECK(n > 0 && !core_write(&e, e.buf, 0));
	struct stat sb;   /* a save empties the journal, which would otherwise only grow */
	CHECK(!stat(jname, &sb) && sb.st_size == 0);
	core_free(&e);
	put_journal(j, n);
	CHECK(!core_open(&e, path) && !core_modified(e.buf) && !strstr(e.msg, "recovered"));
	CHECK(!core_write(&e, e.buf, 0));
	core_free(&e);
	puts("  the journal from before a :w, back after a power loss: nothing recovered, :w works");
}

/* A save whose directory would not sync says so, and why; the text is still
   unsaved, and the journal has it should the power go; the next save is one */
static void unsynced(void)
{
	Editor e;
	put(path, "one\n");
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "x", 1));
	no_dirsync = 1;
	CHECK(core_write(&e, e.buf, 0) == -1 && core_modified(e.buf));
	CHECK(!strncmp(e.msg, "E667: ", 6) && strstr(e.msg, "directory of") && strstr(e.msg, strerror(EIO)));
	no_dirsync = 0;
	crash(&e);
	put(path, "one\n");   /* as the disk may have it after a power loss */
	CHECK(!core_open(&e, path) && text_has(e.buf->text, 0, "xone\n", 5) && core_modified(e.buf));
	CHECK(!core_write(&e, e.buf, 1) && !core_modified(e.buf));
	core_free(&e);
	puts("  a save whose directory would not sync: E667, still unsaved, recovered");
}

/* The first character typed into an empty file: every whole-record prefix
   of the journal that holds the character recovers it (a kill between two
   writes of one command; review of PR 16, 7). */
static void firstchar(void)
{
	static char j[1 << 16];
	Editor e;
	put(path, "");
	CHECK(!core_open(&e, path));
	keys_feed(&e, 'i', 0);
	keys_feed(&e, 'h', 0);
	keys_feed(&e, KEY_ESC, 0);
	size_t n = slurp(jname, j, sizeof j);
	core_free(&e);
	int with = 0;
	for (size_t k = 1; k <= n; k++) {
		Journal *jj;
		Text *t;
		unsigned st;
		FileId id;
		char b[8];
		put_journal(j, k);
		int got = journal_open(path, &jj, &t, &st, &id) == 1 && text_read(t, 0, b, sizeof b) == 2 && b[0] == 'h';
		if (got) text_free(t);
		else if (jj && t) text_free(t);
		journal_close(jj);
		if (!got) continue;
		with++;
		put_journal(j, k);
		CHECK(!core_open(&e, path) && core_modified(e.buf) && text_len(e.buf->text) == 2);
		core_free(&e);
	}
	CHECK(with > 0);
	puts("  the first character typed into an empty file: recovered from every journal prefix that holds it");
}

/* a change between the load and the watch: W11 all the same (review of
   PR 16, 9) */
static void before_watch(void)
{
	Editor e;
	put(path, "early\n");
	late = 1;
	CHECK(!core_open(&e, path) && !late);
	keys_feed(&e, 'x', 0);
	CHECK(strstr(e.msg, "W11"));
	core_free(&e);
	puts("  an outside change between the load and the watch: W11 at the first edit");
}

/* another editor has each journal locked at the next taken tries to have it,
   not at a look */
static int taken;
int flock(int fd, int op)
{
	if (taken && op & LOCK_EX && taken--) { errno = EWOULDBLOCK; return -1; }
	return (int)syscall(SYS_flock, fd, op);
}

/* a dies of a crash: its lock goes, its journal stays, under number 1 */
static void dies(Editor *a, const char *st)
{
	char one[700], two[700];
	snprintf(one, sizeof one, "%s/homeros/journal/1", st);
	snprintf(two, sizeof two, "%s/homeros/journal/2", st);
	CHECK(a->buf->journal && !link(one, two));
	core_free(a);
	CHECK(access(one, F_OK) && !rename(two, one));
}

/* which buffers get a number's journal, and what is in it */
static void numbered(const char *st)
{
	Editor e;
	CHECK(!core_open(&e, NULL));
	e.buf->nofile = 1;   /* a tool's: no text of the person's */
	keys_feed(&e, 'i', 0);
	keys_feed(&e, 'x', 0);
	CHECK(text_len(e.buf->text) == 2 && !e.buf->journal);
	core_free(&e);
	/* a file another editor journals: not as a text without a name */
	put(path, "held\n");
	taken = 1000;
	CHECK(!core_open(&e, path) && strstr(e.msg, "another editor"));
	taken = 0;
	keys_feed(&e, 'x', 0);
	CHECK(text_len(e.buf->text) == 4 && !e.buf->journal);
	core_free(&e);
	/* a buffer filled anew: what is typed after stands on the new text */
	CHECK(!core_open(&e, NULL));
	keys_feed(&e, 'i', 0);
	keys_feed(&e, 'x', 0);
	keys_feed(&e, KEY_ESC, 0);
	core_buf_fill(&e, e.buf, "filled\n", 7, 0);
	keys_feed(&e, 'x', 0);
	dies(&e, st);
	CHECK(!core_open(&e, NULL));
	core_left(&e, 1);
	CHECK(text_len(e.buf->text) == 6 && text_has(e.buf->text, 0, "illed\n", 6));
	core_free(&e);
	puts("  a tool's buffer and a file whose journal is held get no number; a filled buffer is journalled from its new text");
}

static void nameless(const char *st)
{
	Editor a, e;
	CHECK(!setenv("XDG_STATE_HOME", "/dev/null", 1) && !core_open(&e, NULL));
	keys_feed(&e, 'i', 0);
	keys_feed(&e, 'x', 0);
	CHECK(!strncmp(e.msg, "E303: ", 6));
	core_msg(&e, "%s", "");
	keys_feed(&e, 'y', 0);
	CHECK(!*e.msg);
	core_free(&e);
	CHECK(!setenv("XDG_STATE_HOME", st, 1) && !core_open(&a, NULL));
	keys_feed(&a, 'i', 0);
	keys_feed(&a, 'x', 0);
	dies(&a, st);
	CHECK(!core_open(&e, NULL));
	core_left(&e, 0);
	CHECK(strstr(e.msg, "a crash left unsaved text: 1"));
	taken = 1000;
	core_left(&e, 1);
	CHECK(!strncmp(e.msg, "E303: ", 6) && !e.buf->journal && !e.bufs->next);
	taken = 3;   /* and only looks at it: gone in a moment */
	core_left(&e, 1);
	CHECK(!strncmp(e.msg, "1 recovered", 11) && e.buf->journal && core_modified(e.buf) && text_len(e.buf->text) == 2 && !e.bufs->next);
	core_free(&e);
	CHECK(!journal_left(NULL, NULL));
	puts("  a text without a name comes back; one that cannot be opened is not counted; no journal to be had is said once");
}


static void show(const char *what, Editor *e)
{
	char b[200], f[200];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1); b[n] = 0;
	size_t m = slurp(path, f, sizeof f - 1); f[m] = 0;
	for (char *c = b; *c; c++) if (*c == '\n') *c = '$';
	for (char *c = f; *c; c++) if (*c == '\n') *c = '$';
	printf("%-34s buf=[%s] file=[%s] modified=%d changed=%d msg=%s\n", what, b, f, core_modified(e->buf), e->buf->changed, e->msg);
}
static void pump(Editor *e) { struct pollfd p = { e->buf->watch, POLLIN, 0 }; usleep(150000); if (poll(&p, 1, 0) > 0) core_watch(e, e->buf->watch); }
static void probes(void)
{
	Editor e;
	/* P1: E667, more edits, then a kill (no power loss) */
	put(path, "one\n");
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "x", 1));
	no_dirsync = 1;
	int r = core_write(&e, e.buf, 0);
	printf("P1 write r=%d\n", r); show("P1 after E667", &e);
	no_dirsync = 0;
	pump(&e); show("P1 after the watch", &e);
	CHECK(!core_edit(&e, 0, 0, "y", 1));
	show("P1 after one more edit", &e);
	crash(&e);
	CHECK(!core_open(&e, path)); show("P1 reopened after kill", &e);
	r = core_write(&e, e.buf, 0); printf("P1 plain :w r=%d\n", r); show("P1 after plain :w", &e);
	r = core_write(&e, e.buf, 1); printf("P1 :w! r=%d\n", r); show("P1 after :w!", &e);
	core_free(&e);
	/* P5: E667, then undo */
	put(path, "one\n");
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "x", 1));
	no_dirsync = 1;
	core_write(&e, e.buf, 0);
	no_dirsync = 0;
	core_undo(&e, 0);
	show("P5 E667 then u", &e);
	pump(&e); show("P5 after the watch", &e);
	r = core_close(&e, 0); printf("P5 :q r=%d msg=%s\n", r, e.msg);
	core_free(&e);
	/* P6: E667 then a second plain :w with the disk well */
	put(path, "one\n");
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "x", 1));
	no_dirsync = 1; core_write(&e, e.buf, 0); no_dirsync = 0;
	r = core_write(&e, e.buf, 0); printf("P6 second :w r=%d\n", r); show("P6", &e);
	core_free(&e);
	/* P7: outside change seen (changed=1), :w! with a failing sync, then plain :w */
	put(path, "one\n");
	CHECK(!core_open(&e, path) && !core_edit(&e, 0, 0, "x", 1));
	usleep(20000); put(path, "other\n"); pump(&e); show("P7 outside write", &e);
	no_dirsync = 1; r = core_write(&e, e.buf, 1); no_dirsync = 0;
	printf("P7 :w! r=%d\n", r); show("P7 after :w! E667", &e);
	CHECK(!core_edit(&e, 0, 0, "z", 1)); show("P7 next edit", &e);
	r = core_write(&e, e.buf, 0); printf("P7 plain :w r=%d\n", r); show("P7 after plain :w", &e);
	core_free(&e);
}
int main(void)
{
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f", dir);
	char st[300];
	snprintf(st, sizeof st, "%s/state", dir);
	CHECK(!setenv("XDG_STATE_HOME", st, 1));
	snprintf(jname, sizeof jname, "%s/homeros/journal/%s", st, path);
	for (char *c = jname + strlen(st) + 17; *c; c++) if (*c == '/') *c = '%';
	probes(); if (getenv("RV_ALL")) { sessions(); empty_pair(); outside(); after_save(); unsynced(); firstchar(); before_watch(); nameless(st); numbered(st); }
	char cmd[300];
	snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
	CHECK(!system(cmd));
	puts("test_file_core: crashed sessions recovered through the core, outside changes warned and refused");
	return 0;
}
