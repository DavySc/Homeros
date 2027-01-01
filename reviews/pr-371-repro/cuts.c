/* Review of PR 371: a crash journal whose writes stop short.
   A child writes a base of 70,000 bytes (head, two blocks, sum: four writev
   calls) and two edits (one writev each), then dies without closing.  One of
   those six calls is stopped after k bytes (k = 1..130, across pieces), or
   every call gives at most k bytes.  The parent opens the journal and asks
   for the text with both edits.  Prints how many journals gave it back. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "file.h"
#include "text.h"

static int call, at = -1, all;   /* the call to stop, or every one */
static size_t k;
ssize_t writev(int fd, const struct iovec *v, int n)
{
	if (!all && call++ != at) return syscall(SYS_writev, fd, v, n);
	struct iovec c[8];
	size_t left = k;
	int m = 0;
	for (; m < n && m < 8 && left; m++) {
		c[m] = v[m];
		if (c[m].iov_len > left) c[m].iov_len = left;
		left -= c[m].iov_len;
	}
	return syscall(SYS_writev, fd, c, m);
}

enum { N = 70000 };
static char a[N + 8], b[N + 8];

static int one(const char *path)
{
	Journal *j;
	Text *t;
	unsigned st;
	FileId id = { 1, 2, 3, N, 5 };
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		if (journal_open(path, &j, &t, &st, &id) != 0 || !(t = text_new(a, N))) _exit(2);
		if (journal_base(j, t, 7, &id)) _exit(3);
		if (text_insert(t, 5, "XYZ", 3) || journal_edit(j, 5, 0, "XYZ", 3, 1)) _exit(4);
		if (text_delete(t, 100, 2) || journal_edit(j, 100, 2, "", 0, 2)) _exit(5);
		_exit(0);
	}
	int w, save_at = at, save_all = all;
	waitpid(p, &w, 0);
	at = -1; all = 0;
	int r = journal_open(path, &j, &t, &st, &id);
	int ok = WIFEXITED(w) && !WEXITSTATUS(w) && r == 1 && st == 2 && text_len(t) == N + 1
	         && text_read(t, 0, b, N + 8) == N + 1 && !memcmp(b, a, 5) && !memcmp(b + 5, "XYZ", 3)
	         && !memcmp(b + 8, a + 5, 92) && !memcmp(b + 100, a + 99, N - 99);
	if (t) text_free(t);
	journal_close(j);
	at = save_at; all = save_all;
	return ok;
}

int main(void)
{
	char dir[] = "/tmp/pr371-XXXXXX", path[64];
	if (!mkdtemp(dir)) return 1;
	setenv("XDG_STATE_HOME", dir, 1);
	snprintf(path, sizeof path, "%s/f.txt", dir);
	srand(1);
	for (int i = 0; i < N; i++) a[i] = (char)rand();
	at = -1;
	printf("no short write: %d of 1\n", one(path));
	static const char *what[] = { "base head", "base block 1", "base block 2", "base sum", "edit 1", "edit 2" };
	int bad = 0;
	for (at = 0; at < 6; at++) {
		int good = 0, tried = 0;
		for (k = 1; k <= 130; k++) { call = 0; tried++; good += one(path); }
		printf("%-12s stopped after 1..130 bytes: %d of %d recovered\n", what[at], good, tried);
		bad += tried - good;
	}
	all = 1;
	int good = 0, tried = 0;
	for (k = 1; k <= 40; k += 3) { tried++; good += one(path); }
	printf("every write gives at most 1,4,..40 bytes: %d of %d recovered\n", good, tried);
	return bad + tried - good != 0;
}
