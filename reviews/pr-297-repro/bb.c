/* Bench driver (review of PR 297): loads FILE, feeds SETUP's bytes as keys,
   then times TIMED's bytes and one draw; prints ms and peak RSS in MB. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/resource.h>
#include "core.h"

static size_t slurp(const char *p, unsigned char *b, size_t n) { FILE *f = fopen(p, "rb"); n = f ? fread(b, 1, n, f) : 0; if (f) fclose(f); return n; }

int main(int argc, char **argv)
{
	static Editor e;
	static unsigned char a[4096], b[4096];
	if (argc != 4 || core_open(&e, argv[1])) return 2;
	size_t na = slurp(argv[2], a, sizeof a), nb = slurp(argv[3], b, sizeof b);
	Grid g = { 0 };
	if (grid_resize(&g, 50, 200)) return 2;
	for (size_t i = 0; i < na; i++) keys_feed(&e, a[i] == 0xff ? KEY_ESC : a[i], 0);
	core_draw(&e, NULL, &g);
	struct timespec t0, t1;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (size_t i = 0; i < nb; i++) keys_feed(&e, b[i] == 0xff ? KEY_ESC : b[i], 0);
	core_draw(&e, NULL, &g);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	struct rusage ru;
	getrusage(RUSAGE_SELF, &ru);
	printf("%.1f ms %ld MB cur=%zu,%zu lines=%zu msg=[%.60s]\n", (double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6, ru.ru_maxrss / 1024, e.win->line, e.win->col, core_lines(&e), e.msg);
	return 0;
}
