/* How often does an editor that opens a file lose its journal to another
   editor's start?  (PR 352's known limit, a hypothesis there.)
   Each round a child leaves a journal with a text of SIZE bytes as a crash
   would (it exits holding it); then this process opens that file's journal as
   buf_load does and closes it.  Meanwhile another process does what every
   start now does, journal_left, without pause.  Counts the opens refused with
   EWOULDBLOCK: each is an editor that says E303 and edits that file without a
   journal until it is opened again.
   usage: race ROUNDS SIZE   (XDG_STATE_HOME set to a scratch folder) */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "file.h"

int main(int argc, char **argv)
{
	if (argc < 3) return 2;
	int n = atoi(argv[1]), busy = 0, other = 0, got = 0;
	size_t size = (size_t)atol(argv[2]);
	char file[4096], *body = malloc(size + 1);
	memset(body, 'a', size);
	snprintf(file, sizeof file, "%s/f.txt", getenv("XDG_STATE_HOME"));
	Text *x = text_new(body, size);
	Journal *j;
	Text *t;
	unsigned st;
	FileId id = { 0 };
	pid_t b = fork();
	if (!b) for (;;) journal_left(NULL, NULL);
	for (int i = 0; i < n; i++) {
		pid_t c = fork();
		if (!c) {
			while (journal_open(file, &j, &t, &st, &id) < 0) usleep(100);   /* the crashed editor itself gets in */
			_exit(journal_base(j, x, 0, &id) ? 1 : 0);
		}
		int w;
		if (waitpid(c, &w, 0) != c || w) return 3;
		int r = journal_open(file, &j, &t, &st, &id);
		if (r < 0) { if (errno == EWOULDBLOCK) busy++; else other++; continue; }
		got += r;
		text_free(t);
		journal_close(j);
	}
	kill(b, SIGKILL);
	printf("%d opens of a file with %zu bytes left: %d recovered, %d refused (E303), %d other\n", n, size, got, busy, other);
	return 0;
}
