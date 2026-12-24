/* review of PR 206: what one wake of the watch costs the editor's thread.
   usage: bench_watch N: the cache holds N entries of a directory whose buffer is gone; an oil buffer on 200 files, hidden
   behind a file's buffer in another directory; core_watch 7 times with
   nothing changed in the oil directory (an event elsewhere), then with one
   file added each time. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include "core.h"
#include "keys.h"
#include "text.h"
#include "tools.h"
static Editor e;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
int main(int argc, char **argv)
{
	int n = argc > 1 ? atoi(argv[1]) : 1000;
	char dir[] = "/tmp/bench_watchXXXXXX", p[256];
	if (!mkdtemp(dir) || chdir(dir) || mkdir("big", 0700) || mkdir("src", 0700)) return 1;
	for (int i = 0; i < n; i++) { snprintf(p, sizeof p, "big/file%06d.o", i); FILE *f = fopen(p, "w"); if (f) fclose(f); }
	FILE *f = fopen("src/a.c", "w"); fputs("int x;\n", f); fclose(f);
	if (core_open(&e, "src/a.c")) return 3;
	snprintf(p, sizeof p, "%s/big/", dir);
	if (tools_oil(&e, p)) return 2;
	int big = e.buf->nr;
	if (mkdir("small", 0700)) return 5;
	for (int i = 0; i < 200; i++) { snprintf(p, sizeof p, "small/s%03d.c", i); FILE *g = fopen(p, "w"); if (g) fclose(g); }
	snprintf(p, sizeof p, "%s/small/", dir);
	if (tools_oil(&e, p)) return 6;
	core_buf_delete(&e, big, 1);
	Buf *oil = e.buf;
	if (core_edit_file(&e, "src/a.c", 0)) return 4;
	double t[7];
	for (int i = 0; i < 7; i++) { double a = now(); core_watch(&e, oil->watch); t[i] = now() - a; }
	qsort(t, 7, sizeof *t, cmpd);
	printf("N=%d same listing: median %.2f ms (%.2f to %.2f)\n", n, t[3], t[0], t[6]);
	for (int i = 0; i < 7; i++) {
		snprintf(p, sizeof p, "small/new%d", i); f = fopen(p, "w"); fclose(f);
		double a = now(); core_watch(&e, oil->watch); t[i] = now() - a;
	}
	qsort(t, 7, sizeof *t, cmpd);
	printf("N=%d one file added: median %.2f ms (%.2f to %.2f)\n", n, t[3], t[0], t[6]);
	snprintf(p, sizeof p, "rm -rf %s", dir);
	return system(p);
}
