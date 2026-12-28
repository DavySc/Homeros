/* file_save under crashes and outside writers, step by step.  The test
   defines the file-system calls file_save makes (the program's own
   definitions win over libc's), so it can log their order, kill the saving
   process before any one of them, or let another program write the file
   there.  Linux; the Windows twin is pending (phase 1).
   1. Order (Save, the power-loss half TLC checks): data is fsynced
      before a name points at it, the directory after; in place, the backup
      and its name are durable before the file is touched, and it is
      removed only after.
   2. Crash before every step: the file is the old or the new text, whole;
      in place, a torn file only with the old text in the backup.
   3. An outside writer before every step (Save NoLoss): its version is
      at the path or kept, and a version at the path is never overwritten by
      the next plain save.  Writers that replace by rename, write in place,
      or overwrite with the same size.  In place, the one window Save.tla
      says no check can close is measured, not hidden.
   4. The hard-link, read-only-directory and foreign-owner fallbacks keep the
      file's links, mode and owner and leave no backup.
   5. file_watch: outside changes seen, our own saves not. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/resource.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "file.h"
#include "../src/file/state.h"

/* ---- the interposed calls ---- */
enum { MAXLOG = 512 };
typedef struct { char op; int fd; } Op;
static Op logv[MAXLOG];
static int steps, crash_at, inject_at, quiet;
static void (*inject)(void);
static int bad_read, bad_errno;   /* the read that fails, counted down */

/* ops: w write, s fsync, f fstat, t stat, l lstat, x renameat2, r rename,
   u unlink, c ftruncate, R read */
/* With TRACE=file (not in /tmp, watched here), every call goes there with what
   it is on (f the file, b the backup, t a temp, d a directory), between "("
   and the save's result; E is an outside write,
   M an outside file moved there, ! a crash: tests/follow/save.py reads it. */
static char path[256];
static void say(const char *s)
{
	static int fd = -2;
	if (fd == -2) fd = getenv("TRACE") ? open(getenv("TRACE"), O_WRONLY | O_CREAT | O_APPEND, 0644) : -1;
	if (fd >= 0) (void)!syscall(SYS_write, fd, s, strlen(s));
}
static void trace(char op, int fd, const char *on)
{
	char l[32], b[512] = "", s[4] = { op, 'd', '\n', 0 };
	if (!on) {
		snprintf(l, sizeof l, "/proc/self/fd/%d", fd);
		if (readlink(l, b, sizeof b - 1) < 0) return;
		on = b;
	}
	if (strstr(on, "/backup/")) s[1] = 'b';
	else if (strstr(on, ".homeros-")) s[1] = 't';
	else if (!strncmp(on, path, strlen(path)) && strchr(" ", on[strlen(path)])) s[1] = 'f';
	say(s);
}

static void hook(char op, int fd, const char *on)
{
	if (quiet) return;
	if (steps < MAXLOG) logv[steps] = (Op){ op, fd };
	steps++;
	if (steps == crash_at) { say("!\n"); _exit(77); }
	if (steps == inject_at && inject) { quiet = 1; inject(); quiet = 0; }
	trace(op, fd, on);   /* only now it happens */
}
ssize_t write(int fd, const void *b, size_t n) { hook('w', fd, NULL); return syscall(SYS_write, fd, b, n); }
ssize_t read(int fd, void *b, size_t n) { hook('R', fd, NULL); if (bad_read && !--bad_read) { errno = bad_errno; return -1; } return syscall(SYS_read, fd, b, n); }
static int dir_errno, fstat_errno, lstat_errno;   /* what a directory's fsync, every fstat and every lstat fail with */
int fsync(int fd)
{
	struct stat st;
	hook('s', fd, NULL);
	if (dir_errno && !syscall(SYS_newfstatat, fd, "", &st, AT_EMPTY_PATH) && S_ISDIR(st.st_mode)) { errno = dir_errno; return -1; }
	return (int)syscall(SYS_fsync, fd);
}
int fstat(int fd, struct stat *st) { hook('f', fd, NULL); if (fstat_errno) { errno = fstat_errno; return -1; } return (int)syscall(SYS_newfstatat, fd, "", st, AT_EMPTY_PATH); }
int stat(const char *restrict p, struct stat *restrict st) { hook('t', -1, p); return (int)syscall(SYS_newfstatat, AT_FDCWD, p, st, 0); }
int lstat(const char *restrict p, struct stat *restrict st) { hook('l', -1, p); if (lstat_errno) { errno = lstat_errno; return -1; } return (int)syscall(SYS_newfstatat, AT_FDCWD, p, st, AT_SYMLINK_NOFOLLOW); }
static int flags_errno;   /* what a rename with flags answers: EINVAL as NFS (rename(2)), ENOSYS as an old kernel; EIO fails every rename */
int renameat2(int a, const char *p, int b, const char *q, unsigned fl) { hook('x', -1, q); if (flags_errno && fl) { errno = flags_errno; return -1; } return (int)syscall(SYS_renameat2, a, p, b, q, fl); }
int rename(const char *p, const char *q) { hook('r', -1, q); if (flags_errno == EIO) { errno = EIO; return -1; } return (int)syscall(SYS_renameat2, AT_FDCWD, p, AT_FDCWD, q, 0); }
int unlink(const char *p) { hook('u', -1, p); return (int)syscall(SYS_unlinkat, AT_FDCWD, p, 0); }
int ftruncate(int fd, off_t n) { hook('c', fd, NULL); return (int)syscall(SYS_ftruncate, fd, n); }

/* ---- helpers ---- */
static char dir[] = "/tmp/homeros-save-XXXXXX", state[300], outside[64];
static const char OLD[] = "old text\nline two\n", NEW[] = "new text, longer than the old one\n";

static void put(const char *p, const char *s)
{
	quiet++;
	int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	CHECK(fd >= 0 && write(fd, s, strlen(s)) == (ssize_t)strlen(s));
	close(fd);
	quiet--;
	if (!strcmp(p, path)) say("E\n");
}

static int is(const char *p, const char *s)
{
	char b[512];
	int fd = open(p, O_RDONLY);
	if (fd < 0) return s == NULL;
	quiet++;
	ssize_t r = read(fd, b, sizeof b);
	quiet--;
	close(fd);
	return s && r == (ssize_t)strlen(s) && !memcmp(b, s, (size_t)r);
}

static int load(FileId *id)
{
	char *d;
	size_t n;
	quiet++;
	int r = file_load(path, &d, &n, id);
	quiet--;
	say(id->exists ? "L\n" : "L0\n");
	free(d);
	return r;
}

static int save(Text *t, FileId *id, char *kept)
{
	static const char *const end[] = { ")ok\n", ")changed\n", ")kept\n", ")err\n", ")unsynced\n" };
	kept[0] = 0;
	say("(\n");
	int r = file_save(path, t, text_len(t), 0, id, 0, kept, 512);
	say(end[r]);
	return r;
}

/* outside writers; each writes a version nobody else has written */
static int nout;
static void by_rename(void)
{
	char tmp[300];
	snprintf(outside, sizeof outside, "outside %d, by rename\n", ++nout);
	snprintf(tmp, sizeof tmp, "%s/other", dir);
	put(tmp, outside);
	CHECK(!rename(tmp, path));
	say("M\n");
}
static void in_place(void)
{
	snprintf(outside, sizeof outside, "outside %d, in place\n", ++nout);
	put(path, outside);
}
static void same_size(void)
{
	/* the hardest for an identity check: same inode, same size */
	struct stat st;
	CHECK(!stat(path, &st));
	memset(outside, 'A' + (++nout % 26), (size_t)st.st_size);
	outside[st.st_size] = 0;
	int fd = open(path, O_WRONLY);
	CHECK(fd >= 0 && write(fd, outside, (size_t)st.st_size) == st.st_size);
	close(fd);
	say("E\n");
}

static int count_backups(const char *st)
{
	int k = 0;
	char cmd[400];
	snprintf(cmd, sizeof cmd, "ls %s/homeros/backup 2>/dev/null | wc -l", st);
	FILE *f = popen(cmd, "r");
	CHECK(f && fscanf(f, "%d", &k) == 1);
	pclose(f);
	return k;
}

static char want[512];   /* the text being saved */
static void wants(const Text *t) { want[text_read(t, 0, want, sizeof want - 1)] = 0; }

/* one dry run, logging the calls */
static int dry(int (*setup)(void), Text *t)
{
	FileId id;
	char kept[512];
	setup();
	CHECK(!load(&id));
	steps = 0; crash_at = inject_at = 0;
	wants(t);
	CHECK(save(t, &id, kept) == SAVE_OK && is(path, want));
	return steps;
}

static int first(char op, int fd, int from, int n)
{
	for (int i = from; i < n; i++) if (logv[i].op == op && (fd < 0 || logv[i].fd == fd)) return i;
	return -1;
}
static int last(char op, int fd, int n)   /* the last before index n */
{
	for (int i = n - 1; i >= 0; i--) if (logv[i].op == op && (fd < 0 || logv[i].fd == fd)) return i;
	return -1;
}

static char hard[300];
static int plain(void) { quiet++; unlink(hard); quiet--; put(path, OLD); return 0; }
static int linked(void) { plain(); return link(path, hard); }

/* 2: crash before step k, for every k */
static void crashes(int (*setup)(void), Text *t, int inplace)
{
	int n = dry(setup, t), kinds[2] = { 0 }, torn = 0;
	for (int k = 1; k <= n + 1; k++) {
		FileId id;
		char kept[512];
		setup();
		CHECK(!load(&id));
		fflush(stderr);
		pid_t p = fork();
		if (!p) { steps = 0; crash_at = k; inject_at = 0; _exit(save(t, &id, kept) == SAVE_OK ? 0 : 1); }
		int ws;
		CHECK(waitpid(p, &ws, 0) == p && WIFEXITED(ws));
		CHECK(WEXITSTATUS(ws) == 77 || (k == n + 1 && WEXITSTATUS(ws) == 0));
		int old = is(path, OLD), new = is(path, want);
		/* a torn file only in place, and only with the original in the backup */
		if (!old && !new) {
			char b[1024];
			CHECK(inplace);
			snprintf(b, sizeof b, "%s/homeros/backup/%s", state, path);
			for (char *c = b + strlen(state) + 16; *c; c++) if (*c == '/') *c = '%';
			CHECK(is(b, OLD));
			torn++;
		} else kinds[new]++;
		/* a crash leaves the temp or the backup behind; clear for the next run */
		char cmd[700];
		snprintf(cmd, sizeof cmd, "find %s -maxdepth 1 -name '.f.homeros-*' -delete; rm -rf %s/homeros/backup", dir, state);
		quiet++;
		CHECK(!system(cmd));
		quiet--;
	}
	CHECK(kinds[0] && kinds[1]);
	printf("  crash before each of %d steps%s: %d old, %d new, %d torn with the old text in the backup\n",
	       n + 1, inplace ? " (in place)" : "", kinds[0], kinds[1], torn);
}

/* 3: an outside writer before step k, for every k; returns the steps that lost it */
static int outsiders(int (*setup)(void), Text *t, void (*w)(void), int lost[])
{
	int n = dry(setup, t), nl = 0;
	for (int k = 1; k <= n + 1; k++) {
		FileId id;
		char kept[512];
		setup();
		CHECK(!load(&id));
		steps = 0; crash_at = 0; inject_at = k; inject = w;
		outside[0] = 0;
		int r = save(t, &id, kept);
		if (k == n + 1) { quiet = 1; w(); quiet = 0; }   /* after the save returned */
		inject_at = 0;
		CHECK(outside[0]);
		/* kept aside, or at the path and safe from the next plain save */
		int ok = r == SAVE_KEPT ? is(kept, outside) && is(path, want)
		       : is(path, outside) && r != SAVE_ERR && save(t, &id, kept) == SAVE_CHANGED && is(path, outside);
		if (!ok) lost[nl++] = k;
		if (r == SAVE_KEPT) unlink(kept);
	}
	return nl;
}

/* an outside writer before each step of file_load and file_text: either the buffer has
   its version, or the next plain save refuses (the identity is taken before
   the first read, so a write during the read is never folded into ours) */
static void loads(void)
{
	void (*writers[])(void) = { in_place, same_size };
	int n = 0;
	for (int i = 0; i < 4; i++)
		for (int k = 1;; k++) {
			FileId id;
			char *d = NULL, b[512], kept[512];
			size_t len;
			int dos;
			Text *t = NULL;
			plain();
			steps = 0; inject_at = k; inject = writers[i % 2]; outside[0] = 0;
			CHECK(i < 2 ? !file_load(path, &d, &len, &id) : (t = file_text(path, &dos, &len, &id)) != NULL);
			inject_at = 0;
			if (t) CHECK(len < sizeof b && text_read(t, 0, b, len) == len);
			int has = len == strlen(outside) && !memcmp(t ? b : d, outside, len);
			free(d);
			text_free(t);
			if (!outside[0]) break;   /* past the last step */
			t = text_new(NEW, strlen(NEW));
			CHECK(has || save(t, &id, kept) == SAVE_CHANGED);
			text_free(t);
			n++;
		}
	printf("  outside writer before each of %d load steps: in the buffer or refused at save\n", n);
}

/* a file deleted since the load is made again, but one that appears before
   any step of the save stays */
static void appears(void) { strcpy(outside, "theirs\n"), put(path, outside); }
static void deleted(void)
{
	Text *t = text_new(NEW, strlen(NEW));
	int n = 0;
	for (;; n++) {
		FileId id;
		char kept[512];
		plain();
		CHECK(!load(&id) && !unlink(path));
		steps = 0, inject_at = n + 1, inject = appears, outside[0] = 0;
		int r = save(t, &id, kept);
		inject_at = 0;
		if (!outside[0]) { CHECK(r == SAVE_OK && is(path, NEW)); break; }   /* past the last step */
		CHECK(is(path, outside));
	}
	text_free(t);
	printf("  a deleted file made again; one that appears before each of %d steps stays\n", n);
}

/* file_load, then file_text: a read cut short by a signal goes on, a failed
   one is an error and no empty or half file, and so is what is no file */
static void bad_loads(void)
{
	char *d, b[64], under[300];
	size_t n;
	FileId id;
	int dos;
	Text *t = NULL;
	snprintf(under, sizeof under, "%s/x", path);
	for (int i = 0; i < 2; i++) {
		for (int k = 1; k <= 2; k++) {
			plain();
			bad_read = k, bad_errno = EINTR;
			CHECK(i ? (t = file_text(path, &dos, &n, &id)) != NULL : !file_load(path, &d, &n, &id));
			CHECK(!bad_read && n == strlen(OLD) && id.exists);
			if (i) { CHECK(text_len(t) == n && text_read(t, 0, b, n) == n && !memcmp(b, OLD, n)); text_free(t); }
			else { CHECK(!memcmp(d, OLD, n)); free(d); }
			bad_read = k, bad_errno = EIO;
			CHECK(i ? !file_text(path, &dos, &n, &id) : file_load(path, &d, &n, &id) == -1 && !d);
			CHECK(!bad_read && !id.exists);
		}
		snprintf(b, sizeof b, "%s/none", dir);
		CHECK(i ? (t = file_text(b, &dos, &n, &id)) != NULL : !file_load(b, &d, &n, &id) && !d);
		CHECK(!n && !id.exists);
		if (i) { CHECK(!text_len(t)); text_free(t); }
		const char *no[] = { dir, under };   /* a directory; a name under a file: ENOTDIR */
		for (int k = 0; k < 2; k++) {
			CHECK(i ? !file_text(no[k], &dos, &n, &id) : file_load(no[k], &d, &n, &id) == -1 && !d);
			CHECK(!id.exists && errno == (k ? ENOTDIR : EINVAL));
		}
	}
	puts("  a load goes on after EINTR; a missing file is empty; a failed read, a directory and a name under a file are errors");
}

static void order(void)
{
	Text *t = text_new(NEW, strlen(NEW));
	/* the swap: last write to the temp, its fsync, the swap, the directory */
	int n = dry(plain, t), tf = logv[first('w', -1, 0, n)].fd;
	int ws = last('w', tf, n), sy = first('s', tf, ws, n), x = first('x', -1, 0, n);
	CHECK(sy > ws && x > sy && first('s', -1, x, n) > x);
	/* in place: backup written and fsynced, then the file, its fsync, then the backup goes */
	n = dry(linked, t);
	int tgt = logv[first('f', -1, 0, n)].fd, bk = logv[first('w', -1, 0, n)].fd;
	CHECK(bk != tgt);
	int bs = first('s', bk, last('w', bk, n), n), w1 = first('w', tgt, 0, n);
	int ts = first('s', tgt, last('c', tgt, n), n), u = last('u', -1, n);
	CHECK(bs > last('w', bk, n) && w1 > bs && ts > w1 && u > ts);
	/* and the backup's name: its directory fsynced before the file is touched */
	int ds = 0;
	for (int i = bs + 1; i < w1; i++) ds |= logv[i].op == 's';
	CHECK(ds);
	text_free(t);
	puts("  order: data durable before a name points at it; backup and its name durable before, removed after");
}

static void fallbacks(void)
{
	Text *t = text_new(NEW, strlen(NEW));
	FileId id;
	char kept[512], *l = hard;
	struct stat st, sl;
	/* hard link: both names see the new text */
	linked();
	CHECK(!load(&id) && save(t, &id, kept) == SAVE_OK);
	CHECK(is(path, NEW) && is(l, NEW) && !stat(path, &st) && !stat(l, &sl) && st.st_ino == sl.st_ino && st.st_nlink == 2);
	CHECK(count_backups(state) == 0);
	/* the backups two crashes left stay as they are */
	char bk[2][1024];
	for (int i = 0; i < 2; i++) {
		int at = snprintf(bk[i], sizeof bk[i], "%s/homeros/backup/", state);
		snprintf(bk[i] + at, sizeof bk[i] - (size_t)at, i ? "%s.1" : "%s", path);
		for (char *c = bk[i] + at; *c; c++) if (*c == '/') *c = '%';
		put(bk[i], OLD);
	}
	CHECK(save(t, &id, kept) == SAVE_OK && is(bk[0], OLD) && is(bk[1], OLD) && count_backups(state) == 2);
	CHECK(!unlink(bk[0]) && !unlink(bk[1]));
	/* shorter text: cut to size */
	Text *s = text_new("x\n", 2);
	CHECK(save(s, &id, kept) == SAVE_OK && is(path, "x\n") && is(l, "x\n"));
	text_free(s);
	/* no backup name (here an unusable state directory): refused, :w! writes */
	CHECK(!setenv("XDG_STATE_HOME", "/dev/null/state", 1));
	CHECK(!load(&id) && save(t, &id, kept) == SAVE_ERR && is(path, "x\n"));
	CHECK(file_save(path, t, strlen(NEW), 0, &id, 1, kept, sizeof kept) == SAVE_OK && is(path, NEW) && is(l, NEW));
	CHECK(!setenv("XDG_STATE_HOME", state, 1));
	/* rename's flags unknown: a file and a new one are saved all the same,
	   and the new one is refused if another program made it first */
	for (int k = 0; k < 2; k++) {
		flags_errno = k ? ENOSYS : EINVAL;
		plain();
		CHECK(!load(&id) && save(t, &id, kept) == SAVE_OK && is(path, NEW));
		CHECK(!unlink(path) && !load(&id) && save(t, &id, kept) == SAVE_OK && is(path, NEW));
		put(l, OLD);
		CHECK(file_move(l, path) == -1 && errno == EEXIST && is(path, NEW) && !unlink(l));
	}
	/* the kernel's no is the answer, though the name is free by now */
	flags_errno = EEXIST;
	put(l, OLD);
	CHECK(!unlink(path) && file_move(l, path) == -1 && access(path, F_OK) && !unlink(l));
	/* any other error is one: the file stays as it was, or is not made */
	flags_errno = EIO;
	plain();
	CHECK(!load(&id) && save(t, &id, kept) == SAVE_ERR && is(path, OLD));
	CHECK(!unlink(path) && !load(&id) && save(t, &id, kept) == SAVE_ERR && access(path, F_OK));
	CHECK(file_save(path, t, strlen(NEW), 0, &id, 1, kept, sizeof kept) == SAVE_ERR && access(path, F_OK));
	flags_errno = 0;
	plain();
	/* a symlink whose target does not exist yet: the target is created (Neovim) */
	char lk[300], tg[300];
	snprintf(lk, sizeof lk, "%s/link", dir);
	snprintf(tg, sizeof tg, "%s/target", dir);
	unlink(lk); unlink(tg);
	CHECK(!symlink("target", lk));
	FileId none = { 0 };
	CHECK(file_save(lk, t, strlen(NEW), 0, &none, 0, kept, sizeof kept) == SAVE_OK && is(tg, NEW));
	CHECK(!lstat(lk, &sl) && S_ISLNK(sl.st_mode));
	CHECK(!unlink(lk) && !unlink(tg));
	/* read-only directory and a file owned by someone else (root), saved by
	   an unprivileged user, since root may do both: as root, the child
	   becomes nobody; otherwise it is us, and sudo gives the file to root
	   (CI's runner is not root; with neither, the check fails, not skips) */
	char st2[300], cmd[400];
	snprintf(st2, sizeof st2, "%s/state2", dir);
	put(path, OLD);
	CHECK(!chmod(path, 0666) && !mkdir(st2, 0700));
	int root = geteuid() == 0;
	snprintf(cmd, sizeof cmd, "%schown 0:0 %s", root ? "" : "sudo -n ", path);
	CHECK(!system(cmd));
	if (root) CHECK(!chown(dir, 65534, 65534) && !chown(st2, 65534, 65534));
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		CHECK(!root || (!setgid(65534) && !setuid(65534)));
		CHECK(!setenv("XDG_STATE_HOME", st2, 1));
		CHECK(!load(&id) && save(t, &id, kept) == SAVE_OK && is(path, NEW));
		CHECK(!stat(path, &st) && st.st_uid == 0 && (st.st_mode & 0777) == 0666);   /* owner kept */
		/* a directory we may write in but not read cannot be synced */
		snprintf(cmd, sizeof cmd, "%s/new", dir);
		CHECK(!chmod(dir, 0300) && file_save(cmd, t, strlen(NEW), 0, &none, 0, kept, sizeof kept) == SAVE_OK && !unlink(cmd));
		CHECK(!chmod(dir, 0555));
		Text *s2 = text_new(OLD, strlen(OLD));
		CHECK(!load(&id) && save(s2, &id, kept) == SAVE_OK && is(path, OLD));    /* read-only directory */
		CHECK(count_backups(st2) == 0);
		CHECK(!chmod(dir, 0700));
		text_free(s2);
		text_free(t);
		exit(0);   /* not _exit: make mcdc counts this child's lines (gcov writes at exit) */
	}
	int w;
	CHECK(waitpid(p, &w, 0) == p && WIFEXITED(w) && WEXITSTATUS(w) == 0);
	CHECK(!root || !chown(dir, 0, 0));
	quiet++;
	CHECK(!unlink(path));   /* root's file: the tests after this want ours */
	quiet--;
	text_free(t);
	puts("  fallbacks: hard link kept (and written by :w! where no backup can be made), dangling symlink's target created, read-only directory, foreign owner kept, no backup left");
}

/* a write that fails part way (a full disk, here a file-size limit): nothing
   replaced, the file as it was, nothing left behind */
static void errors(void)
{
	Text *t = text_new(NEW, strlen(NEW));
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		FileId id;
		char kept[512];
		struct rlimit rl = { strlen(OLD) + 4, strlen(OLD) + 4 };
		signal(SIGXFSZ, SIG_IGN);
		CHECK(!setrlimit(RLIMIT_FSIZE, &rl));
		plain();
		CHECK(!load(&id) && save(t, &id, kept) == SAVE_ERR && is(path, OLD));   /* the temp */
		linked();
		CHECK(!load(&id) && save(t, &id, kept) == SAVE_ERR && is(path, OLD) && !kept[0]);   /* in place */
		CHECK(count_backups(state) == 0);
		_exit(0);
	}
	int w;
	CHECK(waitpid(p, &w, 0) == p && WIFEXITED(w) && WEXITSTATUS(w) == 0);
	char cmd[400];
	snprintf(cmd, sizeof cmd, "test $(ls -A %s | grep -c homeros-) = 0", dir);
	CHECK(!system(cmd));
	plain();
	text_free(t);
	puts("  a write failing part way: nothing replaced, the original put back in place, nothing left behind");
}

/* calls whose failure was not looked at (found by the proof of this code) */
static void failures(void)
{
	Text *t = text_new(NEW, strlen(NEW));
	FileId id;
	char kept[512], *d, *l = hard;
	size_t n;
	/* the new name may not outlive a power loss: no :w that says it is saved,
	   and the journal stays; the next save, with the disk well again, is one */
	plain();
	CHECK(!load(&id));
	dir_errno = EIO;
	CHECK(save(t, &id, kept) == SAVE_UNSYNCED && errno == EIO && is(path, NEW));
	dir_errno = 0;
	CHECK(save(t, &id, kept) == SAVE_OK);
	/* both at once: another program's version is still named */
	int at = first('x', -1, 0, dry(plain, t)) + 1;
	CHECK(at);
	plain();
	CHECK(!load(&id));
	steps = 0, inject_at = at, inject = by_rename, dir_errno = EIO;
	CHECK(save(t, &id, kept) == SAVE_UNSYNCED && errno == EIO && is(path, NEW) && is(kept, outside));
	inject_at = 0;
	unlink(kept);
	/* the backup's name: the file is not touched without it */
	linked();
	CHECK(!load(&id));
	dir_errno = EIO;
	CHECK(save(t, &id, kept) == SAVE_ERR && errno == EIO && is(path, OLD) && !kept[0] && count_backups(state) == 0);
	/* a file system that syncs no directory saves all the same */
	static const int none[] = { EINVAL, ENOTSUP, ENOSYS };
	for (int k = 0; k < 3; k++) {
		dir_errno = none[k];
		if (k) { linked(); CHECK(!load(&id)); }   /* first the save refused above, again */
		CHECK(save(t, &id, kept) == SAVE_OK && is(path, NEW));
		plain();
		CHECK(!load(&id) && save(t, &id, kept) == SAVE_OK && is(path, NEW));
	}
	dir_errno = 0;
	/* a directory that is gone did not sync */
	char gone[300];
	snprintf(gone, sizeof gone, "%s/gone/f", dir);
	CHECK(state_sync_dir(gone) == -1 && errno == ENOENT);
	snprintf(gone, sizeof gone, "%s/f", path);   /* a file where the directory was */
	CHECK(state_sync_dir(gone) == -1 && errno == ENOTDIR);
	/* no flags to rename with, and the look at the name fails: what may be
	   there stays */
	put(l, OLD);
	flags_errno = EINVAL, lstat_errno = EACCES;
	CHECK(file_move(l, path) == -1 && errno == EACCES && is(path, NEW) && is(l, OLD));
	flags_errno = lstat_errno = 0;
	/* a look at an open file that fails says so, whatever stood in memory */
	int next = dup(0);
	close(next);
	fstat_errno = EIO;
	CHECK(file_load(path, &d, &n, &id) == -1 && errno == EIO && !d && !id.exists);
	fstat_errno = 0;
	CHECK(dup(0) == next && !close(next));   /* and closes it */
	plain();
	text_free(t);
	puts("  a failed sync of a directory is a failed save, but not where there is none; a failed look at a file moves and reads nothing");
}

static void watch(void)
{
	Text *t = text_new(NEW, strlen(NEW));
	FileId id;
	char kept[512], other[300];
	put(path, OLD);
	CHECK(!load(&id));
	int fd = file_watch(path);
	CHECK(fd >= 0);
	struct pollfd pf = { fd, POLLIN, 0 };
	CHECK(file_watch_read(fd, path, &id) == 0);
	CHECK(save(t, &id, kept) == SAVE_OK);                              /* ours */
	CHECK(poll(&pf, 1, 1000) == 1 && file_watch_read(fd, path, &id) == 0);
	snprintf(other, sizeof other, "%s/unrelated", dir);
	put(other, "x");                                                  /* not ours */
	CHECK(poll(&pf, 1, 1000) == 1 && file_watch_read(fd, path, &id) == 0);
	unlink(other);
	in_place();
	CHECK(poll(&pf, 1, 1000) == 1 && file_watch_read(fd, path, &id) == 1);
	CHECK(!load(&id) && file_watch_read(fd, path, &id) == 0);
	by_rename();
	CHECK(poll(&pf, 1, 1000) == 1 && file_watch_read(fd, path, &id) == 1);
	CHECK(!load(&id));
	same_size();
	CHECK(poll(&pf, 1, 1000) == 1 && file_watch_read(fd, path, &id) == 1);
	CHECK(!load(&id));
	unlink(path);
	CHECK(poll(&pf, 1, 1000) == 1 && file_watch_read(fd, path, &id) == 1);
	CHECK(poll(&pf, 1, 0) == 0);                                      /* drained */
	CHECK(file_watch(dir) == fd);                                     /* one instance */
	snprintf(other, sizeof other, "%s/sub/", dir);                    /* a folder (oil) */
	CHECK(!mkdir(other, 0700) && file_watch(other) == fd);
	/* mkdir's own event first, so the wake below is sub's (review of PR 206) */
	CHECK(poll(&pf, 1, 1000) == 1 && file_watch_read(fd, path, &id) >= 0 && poll(&pf, 1, 0) == 0);
	strcat(other, "x");
	put(other, "x");                                                  /* inside it, not in dir */
	CHECK(poll(&pf, 1, 1000) == 1);
	unlink(other);
	CHECK(file_watch("") == fd);                                      /* "": dirname's "." */
	text_free(t);
	puts("  watch: outside rename, in-place, same-size writes and deletion seen; our save and other files not; a folder's own entries");
}

int main(void)
{
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f", dir);
	snprintf(state, sizeof state, "%s/state", dir);
	snprintf(hard, sizeof hard, "%s/hardlink", dir);
	CHECK(!mkdir(state, 0700) && !setenv("XDG_STATE_HOME", state, 1));
	Text *t = text_new(NEW, strlen(NEW));

	order();
	loads();
	deleted();
	bad_loads();
	crashes(plain, t, 0);
	crashes(linked, t, 1);
	Text *shorter = text_new("x\n", 2);   /* torn in place: new text, then the old one's tail */
	crashes(linked, shorter, 1);
	text_free(shorter);

	void (*writers[])(void) = { by_rename, in_place, same_size };
	const char *names[] = { "by rename", "in place", "same size" };
	int lost[MAXLOG];
	for (int i = 0; i < 3; i++) {
		int nl = outsiders(plain, t, writers[i], lost);
		CHECK(nl == 0);   /* Save NoLoss, for every step */
		printf("  outside writer %s before each step: never lost\n", names[i]);
	}
	/* in place: losses only inside the window from the last identity check
	   to the identity taken after the write, which no check can close
	   (Save_ok_strong fails); a rename writer is never lost */
	CHECK(outsiders(linked, t, by_rename, lost) == 0);
	int n = dry(linked, t), tgt = logv[first('f', -1, 0, n)].fd;
	int check2 = last('f', tgt, first('w', tgt, 0, n));   /* the recheck, just before the first write */
	int fin = last('f', tgt, n);                          /* the identity taken after the write */
	for (int i = 1; i < 3; i++) {
		int nl = outsiders(linked, t, writers[i], lost);
		for (int k = 0; k < nl; k++) CHECK(lost[k] - 1 > check2 && lost[k] - 1 <= fin);
		printf("  in place, outside writer %s: lost at %d of %d steps, all inside the check-to-write window\n",
		       names[i], nl, n + 1);
	}
	fallbacks();
	errors();
	failures();
	watch();
	text_free(t);
	quiet = 1;
	char cmd[300];
	snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
	CHECK(!system(cmd));
	puts("test_file_save: ordered for power loss, whole after a crash at any step, outside writers never lost");
	return 0;
}
