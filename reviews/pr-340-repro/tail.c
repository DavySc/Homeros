/* Review of PR 340, note 2 (older than the PR; main does the same).
   journal_open ignores a failed cut of the torn tail, and the journal is
   opened O_APPEND, so every later record lands behind the torn piece, where
   replay never comes: journal_edit answers 0, no E297, and the change is
   not recovered.  journal_base refuses in the same spot since this PR
   (Journal.tla "nocut"); the open does not.
   usage: tail [cut]; "cut": the cut works, the control */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include "file.h"
#include "text.h"

static int nocut;
int ftruncate(int fd, off_t n) { if (nocut) { errno = EIO; return -1; } return (int)syscall(SYS_ftruncate, fd, n); }

static char dir[] = "/tmp/pr340-XXXXXX", path[256];
#define DIE(c) do { if (!(c)) { printf("setup failed: %s (line %d)\n", #c, __LINE__); _exit(2); } } while (0)

int main(int argc, char **argv)
{
	int cut = argc > 1, w;
	char state[256], pat[512], b[64] = { 0 };
	Journal *j;
	Text *t, *x;
	unsigned st;
	FileId id = { 0 };
	DIE(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);
	snprintf(state, sizeof state, "%s/state", dir);
	setenv("XDG_STATE_HOME", state, 1);
	pid_t p = fork();
	if (!p) {   /* the first editor dies with a record half written */
		t = text_new("work\n", 5);
		DIE(journal_open(path, &j, &x, &st, &id) == 0 && !journal_base(j, t, 0, &id));
		glob_t g;
		snprintf(pat, sizeof pat, "%s/homeros/journal/*", state);
		DIE(!glob(pat, 0, NULL, &g) && g.gl_pathc == 1);
		int fd = open(g.gl_pathv[0], O_WRONLY | O_APPEND);
		DIE(fd >= 0 && write(fd, "\0\0\0\0\0\0\0\0\0\0", 10) == 10);
		_exit(0);
	}
	DIE(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
	p = fork();
	if (!p) {   /* the second recovers, changes the text, syncs, is killed */
		nocut = !cut;
		DIE(journal_open(path, &j, &t, &st, &id) == 1);
		nocut = 0;
		int e = journal_base(j, t, 0, &id) || journal_edit(j, 0, 0, "NEW ", 4, 0) || journal_sync(j);
		printf("%s: the change's record and its sync answer %s; ", cut ? "torn tail cut off at open (control)" : "the cut of the torn tail fails at open", e ? "an error (E297)" : "0, nothing is said");
		fflush(stdout);
		_exit(0);
	}
	DIE(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
	int r = journal_open(path, &j, &t, &st, &id);
	if (r == 1) text_read(t, 0, b, sizeof b - 1);
	printf("the next editor recovers %s", r == 1 ? b : "NOTHING\n");
	return 0;
}
