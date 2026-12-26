/* Review of PR 340: a journal with a second base behind the first (what a
   refused sync leaves since this PR), damaged at every place: cut at each
   length, and each single bit changed.  Recovery must give the text after
   the last whole record before the damage (a whole later base in place of
   all before it; a torn or damaged later base leaves what was there), and
   cut the journal there.  The PR's own test has no journal with a damaged
   later base, and the fuzzer never writes a second base.
   usage: twobase; exit 1 and a line per difference */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "file.h"
#include "text.h"

static int nosync;
int fdatasync(int fd) { if (nosync) { errno = EIO; return -1; } return (int)syscall(SYS_fdatasync, fd); }

static char dir[] = "/tmp/pr340-XXXXXX", path[256], jname[1024];
#define DIE(c) do { if (!(c)) { printf("setup failed: %s (line %d)\n", #c, __LINE__); exit(2); } } while (0)
enum { N = 5 };
static const char *model[N] = { "abc\n", "1abc\n", "21abc\n", "321abc\n", "4321abc\n" };
static char f[4096];
static size_t fn, end[N];
static int bad;

static size_t size(void) { struct stat sb; DIE(!stat(jname, &sb)); return (size_t)sb.st_size; }

/* the journal as b[0..n): what a next editor gets must be model[want], -1 nothing */
static void try(const char *b, size_t n, int want, const char *what, size_t at)
{
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	char got[64] = { 0 };
	int fd = open(jname, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	DIE(fd >= 0 && write(fd, b, n) == (ssize_t)n && !close(fd));
	int r = journal_open(path, &j, &t, &st, &id);
	if (r == 1) got[text_read(t, 0, got, sizeof got - 1)] = 0;
	size_t left = r >= 0 ? size() : 0;
	if (r != (want >= 0) || (want >= 0 && strcmp(got, model[want])) || (r >= 0 && left != (want >= 0 ? end[want] : 0))) {
		if (bad++ < 12) printf("  %s at byte %zu: recovered %s%s (journal cut to %zu), expected %s (%zu)\n", what, at, r == 1 ? "" : r ? "an ERROR" : "nothing", r == 1 ? got : "",
		                       left, want >= 0 ? model[want] : "nothing", want >= 0 ? end[want] : 0);
	}
	if (r == 1) text_free(t);
	if (r >= 0) journal_close(j);
}

int main(void)
{
	Journal *j;
	Text *t = text_new("abc\n", 4), *x;
	unsigned st;
	FileId id = { 0 };
	char state[256], pat[512];
	DIE(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);
	snprintf(state, sizeof state, "%s/state", dir);
	setenv("XDG_STATE_HOME", state, 1);
	DIE(journal_open(path, &j, &x, &st, &id) == 0);
	glob_t g;
	snprintf(pat, sizeof pat, "%s/homeros/journal/*", state);
	DIE(!glob(pat, 0, NULL, &g) && g.gl_pathc == 1);
	snprintf(jname, sizeof jname, "%s", g.gl_pathv[0]);
	globfree(&g);
	DIE(!journal_base(j, t, 0, &id)); end[0] = size();
	DIE(!journal_edit(j, 0, 0, "1", 1, 0) && !text_insert(t, 0, "1", 1)); end[1] = size();
	DIE(!journal_sync(j));
	/* a change whose sync the disk refuses: cut off, and the next change's base goes behind the first */
	DIE(!journal_edit(j, 0, 0, "2", 1, 0) && !text_insert(t, 0, "2", 1));
	nosync = 1;
	DIE(journal_sync(j) == -1);
	nosync = 0;
	DIE(!journal_base(j, t, 0, &id)); end[2] = size();
	DIE(!journal_edit(j, 0, 0, "3", 1, 0) && !text_insert(t, 0, "3", 1)); end[3] = size();
	DIE(!journal_edit(j, 0, 0, "4", 1, 0) && !text_insert(t, 0, "4", 1)); end[4] = size();
	DIE(end[2] > end[1] + 8 && end[4] < sizeof f);
	int fd = open(jname, O_RDONLY);
	DIE(fd >= 0 && (fn = (size_t)read(fd, f, sizeof f)) == end[4] && !close(fd) && !memcmp(f + end[1], "homeros", 7));
	journal_close(j);
	text_free(t);
	size_t tries = 0;
	/* killed while writing: every length */
	for (size_t n = 0; n <= fn; n++, tries++) {
		int want = -1;
		for (int k = 0; k < N; k++) if (end[k] <= n) want = k;
		try(f, n, want, "cut", n);
	}
	/* a bad disk: every bit */
	for (size_t i = 0; i < fn; i++)
		for (int bit = 0; bit < 8; bit++, tries++) {
			char b[sizeof f];
			memcpy(b, f, fn);
			b[i] ^= (char)(1 << bit);
			int want = -1;
			for (int k = 0; k < N; k++) if (end[k] <= i) want = k;
			try(b, fn, want, "bit changed", i);
		}
	printf("twobase: a journal of 2 bases and 3 changes (%zu bytes), %zu damaged copies: %d not recovered as expected\n", fn, tries, bad);
	return bad != 0;
}
