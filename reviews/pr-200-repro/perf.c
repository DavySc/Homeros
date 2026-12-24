#include "org.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb"); static char b[1 << 25]; size_t n = fread(b, 1, sizeof b, f); fclose(f);
	size_t pos = strtoul(argv[2], NULL, 10);
	(void)argc;
	for (const char *c = argv[3]; *c; c++) {
		double t[5]; OrgEdit e; int r = 0;
		for (int i = 0; i < 5; i++) { double a = now(); r = org_struct(b, n, pos, *c, &e); t[i] = now() - a; }
		qsort(t, 5, sizeof *t, cmpd);
		printf("%c r=%d err=%s  median %.2f ms (%.2f..%.2f)\n", *c, r, r == 0 && e.err ? e.err : "-", t[2], t[0], t[4]);
	}
	return 0;
}
