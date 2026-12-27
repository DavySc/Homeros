/* What an open costs when another editor really holds the file's journal:
   journal_open now tries for 20 ms before it says so.
   usage: held ROUNDS   (XDG_STATE_HOME set to a scratch folder) */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "file.h"

static double ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

static int cmp(const void *a, const void *b) { return *(const double *)a > *(const double *)b ? 1 : -1; }

int main(int argc, char **argv)
{
	int n = argc > 1 ? atoi(argv[1]) : 20, p[2];
	char file[4096], c;
	double d[1000];
	Journal *j;
	Text *t;
	unsigned st;
	FileId id = { 0 };
	snprintf(file, sizeof file, "%s/f.txt", getenv("XDG_STATE_HOME"));
	if (n > 1000 || pipe(p)) return 2;
	pid_t holder = fork();
	if (!holder) {
		if (journal_open(file, &j, &t, &st, &id)) _exit(1);
		if (write(p[1], "x", 1) != 1) _exit(1);
		pause();
	}
	if (read(p[0], &c, 1) != 1) return 3;
	for (int i = 0; i < n; i++) {
		double a = ms();
		if (journal_open(file, &j, &t, &st, &id) != -1 || errno != EWOULDBLOCK) return 4;
		d[i] = ms() - a;
	}
	kill(holder, SIGKILL);
	waitpid(holder, NULL, 0);
	qsort(d, (size_t)n, sizeof *d, cmp);
	printf("%d refused opens of a held file: median %.2f ms, range %.2f to %.2f\n", n, d[n / 2], d[0], d[n - 1]);
	return 0;
}
