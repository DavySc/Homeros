/* usage: bench FILE NAME: FILE's bytes coloured as a file named NAME.
   Prints ms: open+first window's faces (query compile), parse to the end, and per key
   (insert one byte at a random place, update to the end, faces of 4 KB there): median and max of 300. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "syntax.h"
#include "text.h"
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static int cmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
int main(int argc, char **argv)
{
	if (argc < 3) return 2;
	FILE *fp = fopen(argv[1], "rb"); if (!fp) return 2;
	static char buf[1 << 22]; size_t n = fread(buf, 1, sizeof buf, fp); fclose(fp);
	static unsigned char f[8192]; size_t r1, r2;
	Text *t = text_new(buf, n);
	double t0 = now();
	Syntax *y = syntax_open(argv[2], t);
	if (!y) return 3;
	syntax_faces(y, 0, n < 4096 ? n : 4096, f);
	int r = syntax_update(y, t, NULL, &r1, &r2);
	syntax_faces(y, 0, n < 4096 ? n : 4096, f);
	double t1 = now();
	while (r == 2) r = syntax_update(y, t, NULL, &r1, &r2);
	double t2 = now();
	enum { K = 300 }; static double d[K]; unsigned long long g = 88172645463325252ull;
	for (int i = 0; i < K; i++) {
		g ^= g << 13; g ^= g >> 7; g ^= g << 17;
		size_t len = text_len(t), pos = g % len, w = len - pos < 4096 ? len - pos : 4096;
		double a = now();
		syntax_edit(y, t, pos, 0, "x", 1);
		text_insert(t, pos, "x", 1);
		syntax_faces(y, pos, pos + w, f);
		while (syntax_update(y, t, NULL, &r1, &r2) == 2) ;
		syntax_faces(y, pos, pos + w, f);
		d[i] = now() - a;
	}
	qsort(d, K, sizeof *d, cmp);
	printf("%s as %s: first %.2f  parse %.2f  key median %.3f p99 %.3f max %.3f\n", argv[1], argv[2], t1 - t0, t2 - t1, d[K / 2], d[K * 99 / 100], d[K - 1]);
	return 0;
}
