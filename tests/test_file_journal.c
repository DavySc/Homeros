/* The crash journal against a model: the buffer as a plain array, edited at
   random, saved now and then.
   1. Killed at a random moment (SIGKILL, 300 sessions): the next open gives
      back exactly the text, flags and file identity of the last edit that
      returned, or of the one being written; nothing after a save but no
      edit.
   2. Cut at every byte of its tail, a second base in it: the whole records
      come back, the torn one is dropped, and an edit appended after it is
      found again.
   3. A changed byte in any record, or garbage after the end: that record and
      everything after it are dropped, nothing before.
   4. A second editor on the same file (also by a symlink) is kept out while
      the first lives, and recovers once it is killed.
   5. A clean close leaves nothing; a new file and a name shared by two paths
      ('%' in a path) are handled.
   7. What a crash leaves is listed, but for what an editor holds, with a text
      without a name (its journal has a number, never one that holds a text)
      and a file whose folder is gone since.
   6. Durable within a second: journal_due counts down from 1000 ms, and
      journal_sync calls fdatasync, and fsyncs the directory once. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "file.h"
#include "str.h"

static int datasyncs, fsyncs;
static int nosync;   /* the disk refuses */
int fdatasync(int fd) { datasyncs++; if (nosync) { errno = EIO; return -1; } return (int)syscall(SYS_fdatasync, fd); }
static size_t most = (size_t)-1;   /* what a read gives at most: Linux 2 GiB, large() less */
ssize_t read(int fd, void *b, size_t n) { return syscall(SYS_read, fd, b, n < most ? n : most); }
static size_t cut;   /* where the next write stops short, 0 it does not; those after it work */
ssize_t writev(int fd, const struct iovec *v, int k)
{
	size_t n = cut;
	cut = 0;
	return n ? syscall(SYS_write, fd, v->iov_base, n < v->iov_len ? n : v->iov_len) : syscall(SYS_writev, fd, v, k);
}
static int nocut;   /* ftruncate fails */
static int cutlook;   /* a journal opened only to look at was cut (Linux refuses, Windows would not) */
int ftruncate(int fd, off_t n)
{
	cutlook |= (fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDONLY;
	return nocut ? -1 : (int)syscall(SYS_ftruncate, fd, n);
}
static int wrote = -1;   /* writes until the disk is full, -1 never: each takes 1 byte, a signal in between */
ssize_t write(int fd, const void *b, size_t n)
{
	static int sig;
	if (wrote < 0) return syscall(SYS_write, fd, b, n);
	if (!wrote) { errno = ENOSPC; return -1; }
	if ((sig = !sig)) { errno = EINTR; return -1; }
	return wrote--, syscall(SYS_write, fd, b, 1);
}
int fsync(int fd) { fsyncs++; return (int)syscall(SYS_fsync, fd); }

static char dir[] = "/tmp/homeros-journal-XXXXXX", path[256], jname[700];

static int others;   /* before our next lock: -1 its editor closes, removing the name; else that errno */
int flock(int fd, int op)
{
	int o = others;
	if (o && op & LOCK_EX) {
		others = 0;
		if (o < 0) CHECK(!unlink(jname));
		else { errno = o; return -1; }
	}
	return (int)syscall(SYS_flock, fd, op);
}

/* the model */
enum { CAP = 1 << 16 };
typedef struct { char b[CAP]; size_t n; unsigned state; FileId id; } Model;

static int equal(const Text *t, const Model *m)
{
	static char b[CAP];
	return t && text_len(t) == m->n && text_read(t, 0, b, CAP) == m->n && !memcmp(b, m->b, m->n);
}

static int same_id(const FileId *a, const FileId *b)
{
	return a->exists == b->exists && a->dev == b->dev && a->ino == b->ino && a->size == b->size && a->mtime_ns == b->mtime_ns;
}

/* one random step on both the journal and the model; 1 if it was a save */
static int step(Journal *j, Text **t, Model *m, int saves)
{
	if (saves && rnd(20) == 0) {
		journal_saved(j);
		m->id = (FileId){ 1, rnd(9), rnd(1000), m->n, (long long)rnd(1u << 30) };
		return 1;
	}
	CHECK(!journal_base(j, *t, m->state, &m->id));
	size_t pos = rnd((unsigned)m->n + 1), ndel = rnd((unsigned)(m->n - pos) + 1) % 8, nins = rnd(6);
	char ins[8];
	for (size_t i = 0; i < nins; i++) ins[i] = "ab\n\xc3\xa9\0x"[rnd(7)];
	if (m->n - ndel + nins >= CAP) ndel = m->n - pos, nins = 0;
	CHECK(!text_delete(*t, pos, ndel) && !text_insert(*t, pos, ins, nins));
	memmove(m->b + pos + nins, m->b + pos + ndel, m->n - pos - ndel);
	memcpy(m->b + pos, ins, nins);
	m->n = m->n - ndel + nins;
	m->state = rnd(4);
	CHECK(!journal_edit(j, pos, ndel, ins, nins, m->state));
	return 0;
}

static void start(Model *m, const char *s)
{
	memset(m, 0, sizeof *m);
	m->n = strlen(s);
	memcpy(m->b, s, m->n);
	m->id = (FileId){ 1, 3, 77, m->n, 123456789 };
}

/* the model after k steps from seed; 1 if nothing is left to recover
   (no step yet, or the last one was a save) */
static int simulate(unsigned long long seed, unsigned k, Model *m)
{
	char other[300];
	Journal *j;
	Text *t = text_new("first line\n", 11), *x;
	unsigned st;
	FileId id;
	unsigned long long keep = rng;
	int saved = 1;
	rng = seed;
	start(m, "first line\n");
	snprintf(other, sizeof other, "%s/replay", dir);   /* its own journal */
	CHECK(journal_open(other, &j, &x, &st, &id) == 0);
	for (unsigned i = 0; i < k; i++) saved = step(j, &t, m, 1);
	journal_close(j);
	text_free(t);
	rng = keep;
	return saved;
}

static void killed(void)
{
	int nothing = 0, mid = 0;
	for (int s = 0; s < 300; s++) {
		unsigned long long seed = rng ^ (unsigned long long)s * 0x9E3779B97F4A7C15ULL;
		int fds[2];
		CHECK(!pipe(fds));
		fflush(stdout);
		pid_t p = fork();
		if (!p) {
			Model m;
			Journal *j;
			Text *t = text_new("first line\n", 11), *x;
			unsigned st;
			FileId id;
			rng = seed;
			start(&m, "first line\n");
			CHECK(journal_open(path, &j, &x, &st, &id) == 0);
			for (unsigned k = 1;; k++) {
				step(j, &t, &m, 1);
				CHECK(write(fds[1], &k, sizeof k) == sizeof k);
			}
		}
		close(fds[1]);
		unsigned k = 0, got;
		for (int stop = 1 + (int)rnd(300); stop-- && read(fds[0], &got, sizeof got) == sizeof got;) k = got;
		kill(p, SIGKILL);
		CHECK(waitpid(p, NULL, 0) == p);
		while (read(fds[0], &got, sizeof got) == sizeof got) k = got;   /* acks still in the pipe */
		close(fds[0]);
		/* step k returned; step k + 1 may have been written, not acknowledged */
		static Model m, next;
		int done = simulate(seed, k, &m), more = simulate(seed, k + 1, &next);
		Journal *j;
		Text *t;
		unsigned st;
		FileId id;
		int r = journal_open(path, &j, &t, &st, &id);
		CHECK(r >= 0);
		if (r == 0) { CHECK(done || more); nothing++; }
		/* after a save, killed between the next edit's base and its record:
		   the base alone, which is the saved text */
		else if (equal(t, &m) && st == m.state && same_id(&id, &m.id)) {}
		else { CHECK(!more && equal(t, &next) && st == next.state && same_id(&id, &next.id)); mid++; }
		text_free(t);
		journal_close(j);
	}
	printf("  killed 300 times: each recovered the last edit that returned (%d the one being written, %d had nothing left after a save)\n", mid, nothing);
}

/* a session in a child that then dies: base, then n records, a new base
   behind the first half (after a refused sync); snap[i] is the model after
   i records and end[i] the journal's size then */
enum { NREC = 12 };
static Model snap[NREC + 1];
static off_t end[NREC + 1];
static void session(void)
{
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		Journal *j;
		Text *t = text_new("base line\n", 10), *x;
		unsigned st;
		FileId id;
		struct stat sb;
		CHECK(journal_open(path, &j, &x, &st, &id) == 0);
		CHECK(!journal_base(j, t, snap[0].state, &snap[0].id));
		CHECK(!stat(jname, &sb));
		end[0] = sb.st_size;
		for (int i = 1; i <= NREC; i++) {
			snap[i] = snap[i - 1];
			if (i == NREC / 2) {
				CHECK(!journal_sync(j) && !journal_edit(j, 0, 0, "x", 1, 0));
				nosync = 1;
				CHECK(journal_sync(j) == -1);
				nosync = 0;
			}
			step(j, &t, &snap[i], 0);
			CHECK(!stat(jname, &sb));
			end[i] = sb.st_size;
		}
		FILE *f = fopen("session", "wb");   /* hand the snapshots to the parent */
		CHECK(f && fwrite(snap, sizeof snap, 1, f) == 1 && fwrite(end, sizeof end, 1, f) == 1);
		fclose(f);
		_exit(0);
	}
	int w;
	CHECK(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
	FILE *f = fopen("session", "rb");
	CHECK(f && fread(snap, sizeof snap, 1, f) == 1 && fread(end, sizeof end, 1, f) == 1);
	fclose(f);
	unlink("session");
}

static char *slurp(size_t *n)
{
	static char b[1 << 16];
	int fd = open(jname, O_RDONLY);
	CHECK(fd >= 0);
	ssize_t r = read(fd, b, sizeof b);
	CHECK(r > 0);
	close(fd);
	*n = (size_t)r;
	return b;
}

static void put(const char *b, size_t n)
{
	int fd = open(jname, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	CHECK(fd >= 0 && write(fd, b, n) == (ssize_t)n);
	close(fd);
}

/* which records are whole in the first n bytes */
static int whole(size_t n)
{
	int i = -1;
	while (i < NREC && (size_t)end[i + 1] <= n) i++;
	return i;   /* -1: not even the base */
}

/* the journal as it is now must recover snap[i] (i < 0: nothing); then an
   edit appended by a process that dies must come back too */
static void recovers(int i)
{
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	if (i < 0) {   /* no edit to append, so no child, whose _exit loses its coverage counts */
		CHECK(journal_open(path, &j, &t, &st, &id) == 0 && !t);
		journal_close(j);
		return;
	}
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		CHECK(journal_open(path, &j, &t, &st, &id) == 1);
		CHECK(equal(t, &snap[i]) && st == snap[i].state && same_id(&id, &snap[i].id));
		CHECK(!journal_base(j, t, 9, &id) && !journal_edit(j, 0, 0, "Z", 1, 5));
		_exit(0);
	}
	int w;
	CHECK(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
	Model m = snap[i];
	memmove(m.b + 1, m.b, m.n++);
	m.b[0] = 'Z';
	m.state = 5;
	CHECK(journal_open(path, &j, &t, &st, &id) == 1 && equal(t, &m) && st == 5 && same_id(&id, &m.id));
	text_free(t);
	journal_close(j);
}

/* old: the same journal as a build from before "homeros\2" wrote it, the
   base summed a byte at a time */
static void torn(int old)
{
	start(&snap[0], "base line\n");
	snap[0].state = 1;
	session();
	size_t n;
	char *b = slurp(&n), copy[1 << 16];
	CHECK(n == (size_t)end[NREC]);
	memcpy(copy, b, n);
	if (old) {
		copy[7] = 1;
		uint32_t s = str_hash(STR_HASH0, copy, (size_t)end[0] - 4);
		memcpy(copy + end[0] - 4, &s, 4);
	}
	/* 2: every cut from just before the base's end to the end */
	for (size_t cut = (size_t)end[0] - 1; cut <= n; cut++) { put(copy, cut); recovers(whole(cut)); }
	/* 3: one changed byte anywhere drops its record and all after it */
	for (size_t at = 0; at < n; at++) {
		copy[at] ^= 0x20;
		put(copy, n);
		if (at == 7 || (at > 7 && whole(at - 7) >= 0 && (size_t)end[whole(at - 7)] == at - 7 && !memcmp(copy + at - 7, "homeros", 7))) {   /* a newer build's now: refused */
			Journal *j;
			Text *t;
			unsigned st;
			FileId id;
			CHECK(journal_open(path, &j, &t, &st, &id) == -1 && errno == EEXIST);
		} else recovers(whole(at));
		copy[at] ^= 0x20;
	}
	/* and garbage after the end changes nothing */
	for (int g = 0; g < 50; g++) {
		size_t k = 1 + rnd(40);
		for (size_t i = 0; i < k; i++) copy[n + i] = (char)rnd(256);
		put(copy, n + k);
		recovers(NREC);
	}
	printf("  %s: cut at each of %zu bytes and changed at each of %zu: whole records kept, the rest dropped, appends found again\n",
	       old ? "an older build's journal" : "ours", n - (size_t)end[0] + 2, n);
}

/* a "homeros\2" journal byte for byte, its sum worked out apart from
   journal.c: a change to the sum would leave every journal on disk unread */
static void known(void)
{
	static const char P[] = "/homeros-known", T[] = "The base's text, longer than two blocks of 32 bytes, so that a rest is left.\n";
	const uint64_t pl = sizeof P - 1, f[] = { 1, 2, 3, sizeof T - 1, 5 }, n = sizeof T - 1;
	const uint32_t state = 1, sum = 0x713baa17;
	const struct { const void *p; size_t n; } v[] = { { "homeros\2", 8 }, { &pl, 8 }, { P, pl }, { f, sizeof f }, { &state, 4 }, { &n, 8 }, { T, n }, { &sum, 4 } };
	char b[256], was[sizeof jname];
	size_t len = 0;
	for (size_t i = 0; i < sizeof v / sizeof *v; i++) memcpy(b + len, v[i].p, v[i].n), len += v[i].n;
	strcpy(was, jname);
	strcpy(strrchr(jname, '/') + 1, "%homeros-known");
	put(b, len);
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	CHECK(journal_open(P, &j, &t, &st, &id) == 1 && st == 1 && same_id(&id, &(FileId){ 1, 2, 3, n, 5 }));
	CHECK(text_len(t) == n && text_has(t, 0, T, n));
	text_free(t);
	journal_close(j);
	strcpy(jname, was);
	puts("  a journal written down byte for byte is recovered");
}

/* a base of several blocks, its last one of any length; a changed byte in
   any of its words is found */
static void large(void)
{
	enum { BLOCK = 1 << 16, N = 60 };
	static char a[3 * BLOCK + 64], b[sizeof a], f[sizeof a + 1024];
	for (int i = 0; i < N; i++) {
		size_t n = rnd(4) * BLOCK + rnd(64), fn;
		for (size_t k = 0; k < n; k++) a[k] = (char)rnd(256);
		fflush(stdout);
		pid_t p = fork();
		Journal *j;
		Text *t;
		unsigned st;
		FileId id = { 1, 2, 3, n, 5 };
		if (!p) {
			CHECK(journal_open(path, &j, &t, &st, &id) == 0 && (t = text_new(a, n)));
			cut = (size_t)i % 8;
			_exit(journal_base(j, t, 7, &(FileId){ 1, 2, 3, n, 5 }) != 0);
		}
		int w, fd;
		CHECK(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
		CHECK((fd = open(jname, O_RDONLY)) >= 0 && (fn = (size_t)read(fd, f, sizeof f)) > n);
		close(fd);
		most = BLOCK;
		if (n && i % 2) {
			f[fn - 5 - rnd((unsigned)n)] ^= (char)(1 << rnd(8));
			put(f, fn);
			CHECK(journal_open(path, &j, &t, &st, &id) == 0 && !t);
		} else {
			CHECK(journal_open(path, &j, &t, &st, &id) == 1 && st == 7 && id.size == n);
			CHECK(text_len(t) == n && text_read(t, 0, b, n) == n && !memcmp(a, b, n));
		}
		text_free(t);
		journal_close(j);
		most = (size_t)-1;
	}
	printf("  %d bases of 0 to 3 blocks and a rest: recovered, also when its first write stopped short, or refused with one bit changed\n", N);
}

static void locks(void)
{
	char link[300];
	int fds[2];
	snprintf(link, sizeof link, "%s/link", dir);
	CHECK(!symlink(path, link) && !pipe(fds));
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		Journal *j;
		Text *t = text_new("x\n", 2), *x;
		unsigned st;
		FileId id = { 0 };
		CHECK(journal_open(link, &j, &x, &st, &id) == 0);
		CHECK(!journal_base(j, t, 0, &id) && !journal_edit(j, 0, 0, "y", 1, 0));
		char c = 1;
		CHECK(write(fds[1], &c, 1) == 1);
		pause();
	}
	char c;
	CHECK(read(fds[0], &c, 1) == 1);
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	errno = 0;
	CHECK(journal_open(path, &j, &t, &st, &id) == -1 && errno == EWOULDBLOCK);
	kill(p, SIGKILL);
	CHECK(waitpid(p, NULL, 0) == p);
	CHECK(journal_open(path, &j, &t, &st, &id) == 1 && text_len(t) == 3);
	text_free(t);
	/* 5: a clean close leaves nothing */
	journal_close(j);
	CHECK(access(jname, F_OK) == -1 && errno == ENOENT);
	CHECK(journal_open(path, &j, &t, &st, &id) == 0 && !t);
	journal_close(j);
	close(fds[0]); close(fds[1]);
	unlink(link);
	puts("  a second editor (by a symlink too) kept out while the first lives, recovers once it is killed");
}

static void names(void)
{
	char a[300], b[300], sub[300];
	Journal *j;
	Text *t, *x = text_new("", 0);
	unsigned st;
	FileId id = { 0 };
	/* a new file */
	snprintf(a, sizeof a, "%s/new.txt", dir);
	CHECK(journal_open(a, &j, &t, &st, &id) == 0);
	CHECK(!journal_base(j, x, 0, &id) && !journal_edit(j, 0, 0, "n", 1, 0));
	fflush(stdout);
	/* two paths, one journal name: the second leaves the first's alone */
	snprintf(a, sizeof a, "%s/a%%b", dir);
	snprintf(sub, sizeof sub, "%s/a", dir);
	snprintf(b, sizeof b, "%s/a/b", dir);
	CHECK(!mkdir(sub, 0700));
	pid_t p = fork();
	if (!p) {
		Journal *k;
		CHECK(journal_open(a, &k, &t, &st, &id) == 0);
		CHECK(!journal_base(k, x, 0, &id) && !journal_edit(k, 0, 0, "a", 1, 0));
		_exit(0);
	}
	CHECK(waitpid(p, NULL, 0) == p);
	Journal *k;
	errno = 0;
	CHECK(journal_open(b, &k, &t, &st, &id) == -1 && errno == EEXIST);
	CHECK(journal_open(a, &k, &t, &st, &id) == 1 && text_len(t) == 1);
	text_free(t);
	journal_close(k);
	journal_close(j);
	text_free(x);
	puts("  a new file journals; two paths sharing a journal name do not mix");
}

static char listed[8][256];
static int nlisted;
static void list(void *ctx, const char *p, int n)
{
	(void)ctx;
	CHECK(nlisted < 8 && !p == (n > 0));
	if (p) snprintf(listed[nlisted++], sizeof *listed, "%s", p);
	else snprintf(listed[nlisted++], sizeof *listed, "#%d", n);
}
static int lists(const char *p)
{
	for (int i = 0; i < nlisted; i++) if (!strcmp(listed[i], p)) return 1;
	return 0;
}

static void crashed(void)
{
	char sub[300], file[310], was[sizeof jname];
	Journal *j, *k;
	Text *t, *x = text_new("x", 1);
	unsigned st;
	FileId id = { 0 };
	snprintf(sub, sizeof sub, "%s/gone", dir);
	snprintf(file, sizeof file, "%s/f", sub);
	CHECK(!mkdir(sub, 0700));
	CHECK(!journal_left(JOURNAL_TEXT, list, NULL) && !nlisted);
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		for (int i = 0; i < 4; i++) {   /* two without a name, a file, one without a base */
			CHECK((i == 2 ? journal_open(file, &j, &t, &st, &id) : journal_nameless(JOURNAL_TEXT, 0, &j, &t, &st, &id)) == 0);
			CHECK(i == 3 || (!journal_base(j, x, 0, &id) && !journal_edit(j, 0, 0, "ab", (size_t)i, 0)));
		}
		_exit(0);
	}
	int w;
	CHECK(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
	CHECK(!rmdir(sub));
	strcpy(was, jname);
	strcpy(strrchr(jname, '/') + 1, "3");
	CHECK(!access(jname, F_OK));
	CHECK(journal_left(JOURNAL_TEXT, list, NULL) == 3 && !cutlook && nlisted == 3 && lists("#1") && lists("#2") && lists(file));
	CHECK(access(jname, F_OK) && journal_left(JOURNAL_TEXT, NULL, NULL) == 3);
	/* a new one takes no crash's number */
	CHECK(!journal_nameless(JOURNAL_TEXT, 0, &j, &t, &st, &id) && !t && !access(jname, F_OK));
	CHECK(journal_nameless(JOURNAL_TEXT, 2, &k, &t, &st, &id) == 1 && text_len(t) == 2);
	text_free(t);
	nlisted = 0;
	CHECK(journal_left(JOURNAL_TEXT, list, NULL) == 2 && !lists("#2"));
	journal_close(k);
	journal_close(j);
	CHECK(journal_open(file, &j, &t, &st, &id) == 1 && text_len(t) == 3);
	text_free(t);
	journal_close(j);
	CHECK(journal_nameless(JOURNAL_TEXT, 1, &j, &t, &st, &id) == 1 && text_len(t) == 1);
	text_free(t);
	journal_close(j);
	CHECK(!journal_left(JOURNAL_TEXT, NULL, NULL));
	/* one an editor holds is passed over */
	CHECK(!journal_nameless(JOURNAL_TEXT, 0, &j, &t, &st, &id) && !journal_nameless(JOURNAL_TEXT, 0, &k, &t, &st, &id));
	journal_close(j);
	journal_close(k);
	/* a path no file can have, its sum right: left alone */
	static char b[8 + 8 + PATH_MAX + 32 + 8 + 4 + 8 + 4] = "homeros\2";
	const uint64_t pl = PATH_MAX, h[4] = { 0 };
	memcpy(b + 8, &pl, 8);
	uint32_t s = str_hash(str_hash(STR_HASH0, b, sizeof b - 4), h, sizeof h);
	memcpy(b + sizeof b - 4, &s, 4);
	put(b, sizeof b);
	CHECK(!journal_left(JOURNAL_TEXT, NULL, NULL) && !unlink(jname));
	/* a newer build's is not ours to remove, or to write in */
	strcpy(strrchr(jname, '/') + 1, "1");
	put("homeros\3 and a text", 20);
	struct stat sb;
	CHECK(!journal_left(JOURNAL_TEXT, NULL, NULL) && !stat(jname, &sb) && sb.st_size == 20);
	CHECK(!journal_nameless(JOURNAL_TEXT, 0, &j, &t, &st, &id) && !stat(jname, &sb) && sb.st_size == 20);
	journal_close(j);
	CHECK(!unlink(jname));
	/* no state directory: an error, not a number higher */
	static char longer[2 * PATH_MAX], home[PATH_MAX];
	snprintf(home, sizeof home, "%s", getenv("XDG_STATE_HOME"));
	CHECK(!setenv("XDG_STATE_HOME", "/dev/null", 1) && journal_nameless(JOURNAL_TEXT, 0, &j, &t, &st, &id) == -1 && errno == ENOTDIR);
	memset(longer, 'x', sizeof longer - 1);
	CHECK(!setenv("XDG_STATE_HOME", longer, 1) && journal_nameless(JOURNAL_TEXT, 0, &j, &t, &st, &id) == -1 && errno == ENAMETOOLONG);
	CHECK(!journal_left(JOURNAL_TEXT, NULL, NULL) && !setenv("XDG_STATE_HOME", home, 1));
	CHECK(journal_open("no/such/folder", &j, &t, &st, &id) == -1 && errno == ENOENT);
	strcpy(jname, was);
	text_free(x);
	puts("  what a crash left is listed and opened: without a name, in a folder that is gone; what holds no text goes");
}

/* what another editor does between our open of a journal and our lock */
static void between(void)
{
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	/* it closes: the name is made again, or its journal would be nobody's */
	others = -1;
	CHECK(journal_open(path, &j, &t, &st, &id) == 0 && !access(jname, F_OK));
	journal_close(j);
	/* no locks here (a network share): said at once, not waited for */
	others = ENOLCK;
	CHECK(journal_open(path, &j, &t, &st, &id) == -1 && errno == ENOLCK);
	/* a start finds one without a text, which an editor then opens */
	CHECK(!access(jname, F_OK));
	others = EWOULDBLOCK;
	CHECK(!journal_left(JOURNAL_TEXT, NULL, NULL) && !others && !access(jname, F_OK));
	CHECK(!journal_left(JOURNAL_TEXT, NULL, NULL) && access(jname, F_OK));
	puts("  a journal removed, locked or not to be locked between our open and our lock");
}

/* another editor's start looks at what a crash left again and again: who
   opens the file meanwhile gets its journal every time */
static void looked_at(void)
{
	static char a[1 << 20];
	enum { N = 200 };
	Journal *j;
	Text *t, *x = text_new(a, sizeof a);
	unsigned st;
	FileId id = { 0 };
	int w;
	fflush(stdout);
	pid_t p = fork(), look;
	if (!p) _exit(journal_open(path, &j, &t, &st, &id) || journal_base(j, x, 0, &id));
	CHECK(waitpid(p, &w, 0) == p && !w);
	pid_t me = getpid();
	if (!(look = fork())) {
		while (getppid() == me) journal_left(JOURNAL_TEXT, NULL, NULL);
		_exit(0);
	}
	for (int i = 0; i < N; i++) {
		if (!(p = fork())) _exit(journal_open(path, &j, &t, &st, &id) != 1);
		CHECK(waitpid(p, &w, 0) == p && !w);
	}
	kill(look, SIGKILL);
	CHECK(waitpid(look, NULL, 0) == look && journal_open(path, &j, &t, &st, &id) == 1);
	text_free(t);
	text_free(x);
	journal_close(j);
	printf("  %d opens of a file while another editor looks at its journal: none refused\n", N);
}

static void durable(void)
{
	Journal *j;
	Text *t = text_new("d\n", 2), *x;
	unsigned st;
	FileId id = { 0 };
	CHECK(journal_open(path, &j, &x, &st, &id) == 0);
	CHECK(journal_due(j) == -1);
	CHECK(!journal_base(j, t, 0, &id) && !journal_edit(j, 0, 0, "e", 1, 0));
	struct stat sb;   /* unsaved text: for its owner only */
	CHECK(!stat(jname, &sb) && (sb.st_mode & 0777) == 0600);
	char jd[700];
	snprintf(jd, sizeof jd, "%s", jname);
	*strrchr(jd, '/') = 0;
	CHECK(!stat(jd, &sb) && (sb.st_mode & 0777) == 0700);
	int d = journal_due(j);
	CHECK(d > 900 && d <= 1000);
	usleep(200000);
	d = journal_due(j);
	CHECK(d > 700 && d <= 800);   /* counted from the first unsynced record, not the last */
	CHECK(!journal_edit(j, 0, 0, "f", 1, 0) && journal_due(j) <= d);
	datasyncs = fsyncs = 0;
	journal_sync(j);
	CHECK(datasyncs == 1 && fsyncs == 1 && journal_due(j) == -1);
	CHECK(!journal_edit(j, 0, 0, "g", 1, 0));
	journal_sync(j);
	CHECK(datasyncs == 2 && fsyncs == 1);   /* the directory once */
	journal_sync(j);
	CHECK(datasyncs == 2);                  /* nothing pending, nothing done */
	/* after a failed append (a full disk; here a size limit) the next change
	   writes a new base, as the core calls it (a change journalled
	   after the hole would replay onto the wrong text: review of PR 16) */
	CHECK(!text_insert(t, 0, "gfe", 3));
	/* a sync the disk refuses is no sync: said, and what it may have lost is
	   cut off for the next change's base, what an earlier one covered kept */
	char m[8] = { 0 };
	CHECK(!stat(jname, &sb) && !journal_edit(j, 0, 0, "i", 1, 0) && !text_insert(t, 0, "i", 1));
	nosync = 1;
	CHECK(journal_sync(j) == -1 && journal_due(j) == -1 && journal_edit(j, 0, 0, "x", 1, 0) == -1);
	nosync = 0;
	int jf = open(jname, O_RDONLY);
	CHECK(!journal_base(j, t, 0, &id) && pread(jf, m, 7, sb.st_size) == 7 && !strcmp(m, "homeros") && !close(jf));
	CHECK(!journal_sync(j));
	/* after a save nothing of before it counts */
	journal_saved(j);
	CHECK(!journal_base(j, t, 0, &id));
	nosync = 1;
	CHECK(journal_sync(j) == -1);
	nosync = 0;
	jf = open(jname, O_RDONLY);
	CHECK(!journal_base(j, t, 0, &id) && pread(jf, m, 7, 0) == 7 && !strcmp(m, "homeros") && !close(jf));
	struct rlimit rl, low;
	CHECK(!getrlimit(RLIMIT_FSIZE, &rl) && !stat(jname, &sb));
	low = (struct rlimit){ (rlim_t)sb.st_size + 40, rl.rlim_max };
	signal(SIGXFSZ, SIG_IGN);
	CHECK(!setrlimit(RLIMIT_FSIZE, &low));
	char big[100] = { 0 };
	CHECK(journal_edit(j, 0, 0, big, sizeof big, 0) == -1);
	/* nor has the new base room: what was there stays, all a crash now could
	   give back (it was cut off first: Journal.tla) */
	struct stat full;
	CHECK(journal_base(j, t, 0, &id) == -1 && !stat(jname, &full) && full.st_size == sb.st_size);
	CHECK(!setrlimit(RLIMIT_FSIZE, &rl));
	/* nor after a refused sync: a later one covers the old text only, and
	   the next change tries a base again (Journal.tla) */
	CHECK(!journal_sync(j) && !journal_base(j, t, 0, &id));
	nosync = 1;
	CHECK(journal_sync(j) == -1);
	nosync = 0;
	CHECK(!setrlimit(RLIMIT_FSIZE, &low) && journal_base(j, t, 0, &id) == -1 && !journal_sync(j));
	CHECK(!stat(jname, &full) && full.st_size == sb.st_size && journal_edit(j, 0, 0, "x", 1, 0) == -1);
	CHECK(!setrlimit(RLIMIT_FSIZE, &rl));
	/* a torn piece that cannot be cut off hides what follows it: nothing does */
	nocut = 1;
	CHECK(!stat(jname, &sb) && journal_base(j, t, 0, &id) == -1 && !stat(jname, &full) && full.st_size == sb.st_size);
	nocut = 0;
	CHECK(!text_insert(t, 0, big, sizeof big));
	CHECK(journal_edit(j, 0, 0, "h", 1, 7) == -1);   /* not before the new base */
	CHECK(!journal_base(j, t, 0, &id) && !journal_edit(j, 0, 0, "h", 1, 7) && !text_insert(t, 0, "h", 1));
	/* a crash: keep the bytes, not the clean close's removal */
	int fd = open(jname, O_RDONLY);
	char copy[4096];
	ssize_t n = read(fd, copy, sizeof copy);
	close(fd);
	journal_close(j);
	fd = open(jname, O_WRONLY | O_CREAT, 0600);
	CHECK(n > 0 && write(fd, copy, (size_t)n) == n);
	close(fd);
	char a[256], b[256];
	CHECK(journal_open(path, &j, &x, &st, &id) == 1 && st == 7 && text_len(x) == text_len(t)
	      && text_read(x, 0, a, sizeof a) == text_read(t, 0, b, sizeof b) && !memcmp(a, b, text_len(t)));
	text_free(x);
	/* a whole record that does not apply (only a bug writes one) ends the
	   journal like a torn tail, rather than keeping it from opening */
	CHECK(!journal_edit(j, 999, 0, "x", 1, 3));
	fd = open(jname, O_RDONLY);
	n = read(fd, copy, sizeof copy);
	close(fd);
	journal_close(j);
	fd = open(jname, O_WRONLY | O_CREAT, 0600);
	CHECK(n > 0 && write(fd, copy, (size_t)n) == n);
	close(fd);
	CHECK(journal_open(path, &j, &x, &st, &id) == 1 && st == 7 && text_len(x) == text_len(t));
	/* a refused sync keeps what was recovered */
	CHECK(!stat(jname, &sb) && !journal_edit(j, 0, 0, "x", 1, 3));
	nosync = 1;
	CHECK(journal_sync(j) == -1);
	nosync = 0;
	jf = open(jname, O_RDONLY);
	CHECK(!journal_base(j, x, 0, &id) && pread(jf, m, 7, sb.st_size) == 7 && !strcmp(m, "homeros") && !close(jf));
	text_free(x);
	journal_close(j);
	/* a torn tail that cannot be cut off when recovered: the next change
	   needs a base, not a record behind it that no replay reaches */
	put(copy, (size_t)n);
	nocut = nosync = 1;
	CHECK(journal_open(path, &j, &x, &st, &id) == 1 && journal_edit(j, 0, 0, "x", 1, 3) == -1);
	nocut = 0;
	CHECK(!journal_base(j, x, 0, &id) && !journal_edit(j, 0, 0, "x", 1, 3) && !stat(jname, &sb));
	/* nor could it be synced: nothing here is known to be on the disk */
	CHECK(journal_sync(j) == -1 && !journal_base(j, x, 0, &id) && !stat(jname, &full) && full.st_size < sb.st_size - 100);
	nosync = 0;
	text_free(x);
	journal_close(j);
	text_free(t);
	puts("  durable within a second: due counts down from the first unsynced record; sync is fdatasync, the directory once; owner only; a failed append followed by a new base; a record that does not apply ends the journal");
}

/* what is kept for a file (file_keep), whatever the system says */
static void keeps(void)
{
	static char longer[2 * PATH_MAX], home[PATH_MAX];
	char *p;
	size_t n;
	CHECK(!file_kept("undo", path, &p, &n) && !p && !n);
	CHECK(!file_keep("undo", path, "a longer one", 12));
	wrote = 9;   /* the longer one is gone from the first byte on */
	CHECK(!file_keep("undo", path, "short", 5) && wrote == 4);
	wrote = -1;
	CHECK(!file_kept("undo", path, &p, &n) && n == 5 && !memcmp(p, "short", 5));
	free(p);
	wrote = 2;
	CHECK(file_keep("undo", path, "full", 4) == -1 && errno == ENOSPC);
	wrote = -1;
	nocut = 1;
	CHECK(file_keep("undo", path, "x", 1) == -1);
	nocut = 0;
	CHECK(file_keep("undo", "no/such/folder", "x", 1) == -1 && file_kept("undo", "no/such/folder", &p, &n) == -1 && !p);
	snprintf(home, sizeof home, "%s", getenv("XDG_STATE_HOME"));
	memset(longer, 'x', sizeof longer - 1);
	CHECK(!setenv("XDG_STATE_HOME", longer, 1) && file_keep("undo", path, "x", 1) == -1 && file_kept("undo", path, &p, &n) == -1 && !p);
	CHECK(!setenv("XDG_STATE_HOME", home, 1));
	puts("  kept beside a file: written whole through short writes and signals; a full disk, no cut, no folder and a name too long said");
}

int main(void)
{
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);
	char st[300];
	snprintf(st, sizeof st, "%s/state", dir);
	CHECK(!mkdir(st, 0700) && !setenv("XDG_STATE_HOME", st, 1));
	snprintf(jname, sizeof jname, "%s/homeros/journal/%s", st, path);
	for (char *c = jname + strlen(st) + 17; *c; c++) if (*c == '/') *c = '%';
	int fd = open(path, O_WRONLY | O_CREAT, 0644);
	close(fd);

	CHECK(!chdir(dir));
	killed();
	torn(0);
	torn(1);
	known();
	large();
	locks();
	names();
	crashed();
	looked_at();
	between();
	durable();
	keeps();
	puts("test_file_journal: recovered after kill -9, torn and corrupt tails dropped, one editor per file");
	return 0;
}
