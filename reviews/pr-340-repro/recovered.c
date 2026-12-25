/* Review of PR 340, finding 1.  A journal that a crash left and this editor
   recovered counts as not durable at all (journal_open leaves durable 0), so
   a refused sync cuts ALL of it off before the next base; when that base
   finds no room (or the editor is killed before it is whole) nothing is
   left, less than before the sync failed.  Without the restart the same
   steps keep the synced text (the control, and the PR's own test).
   usage: recovered [same]; prints what a third editor recovers */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include "file.h"
#include "text.h"

static int nosync;
int fdatasync(int fd) { if (nosync) { errno = EIO; return -1; } return (int)syscall(SYS_fdatasync, fd); }

static char dir[] = "/tmp/pr340-XXXXXX", path[256];
#define DIE(c) do { if (!(c)) { printf("setup failed: %s (line %d)\n", #c, __LINE__); _exit(2); } } while (0)

/* a change, the disk refuses its sync; the next change's base finds no room; killed */
static void refused(Journal *j, Text *t, FileId *id)
{
	DIE(!journal_base(j, t, 0, id) && !journal_edit(j, 0, 0, "B", 1, 0) && !text_insert(t, 0, "B", 1));
	nosync = 1;
	DIE(journal_sync(j) == -1);
	nosync = 0;
	struct rlimit low = { 20, RLIM_INFINITY };
	DIE(!setrlimit(RLIMIT_FSIZE, &low));
	DIE(journal_base(j, t, 0, id) == -1);
	_exit(0);
}

static void child(int restart, int second)
{
	Journal *j;
	Text *t, *x;
	unsigned st;
	FileId id = { 0 };
	if (!second) {
		/* the first editor: a base, a change, a sync that works */
		t = text_new("my unsaved work\n", 16);
		DIE(journal_open(path, &j, &x, &st, &id) == 0);
		DIE(!journal_base(j, t, 0, &id) && !journal_edit(j, 0, 0, "A", 1, 0) && !text_insert(t, 0, "A", 1));
		DIE(!journal_sync(j));
		if (restart) _exit(0);   /* it crashes here */
	} else DIE(journal_open(path, &j, &t, &st, &id) == 1 && text_len(t) == 17);   /* the second recovers */
	refused(j, t, &id);
}

int main(int argc, char **argv)
{
	int restart = argc < 2 || strcmp(argv[1], "same"), w;
	char state[256], b[64] = { 0 };
	DIE(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);
	snprintf(state, sizeof state, "%s/state", dir);
	setenv("XDG_STATE_HOME", state, 1);
	signal(SIGXFSZ, SIG_IGN);
	for (int k = 0; k <= restart; k++) {
		pid_t p = fork();
		if (!p) child(restart, k);
		DIE(waitpid(p, &w, 0) == p && WIFEXITED(w) && !WEXITSTATUS(w));
	}
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	int r = journal_open(path, &j, &t, &st, &id);
	if (r == 1) text_read(t, 0, b, sizeof b - 1);
	printf("%s: the next editor recovers %s%s", restart ? "refused sync after a restart" : "refused sync in the first editor (control)",
	       r == 1 ? "" : "NOTHING\n", b);
	return r != 1;
}
