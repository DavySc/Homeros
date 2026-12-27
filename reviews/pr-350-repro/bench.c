/* bench NAME FILE LINE REPS: times in ms, medians over REPS keys typed at LINE
   (a window of 60 lines from LINE - 30, asked line by line as the core asks):
   open (first parse and first window), the frame after a key before the
   parse, the parse, the frame after it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "syntax.h"
#include "text.h"

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}
static int cmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double med(double *v, int n) { qsort(v, (size_t)n, sizeof *v, cmp); return v[n / 2]; }

static unsigned char f[1 << 16];
static void window(Syntax *s, const Text *t, size_t top)
{
	size_t nl = text_lines(t);
	for (size_t l = top; l < top + 60 && l + 1 < nl; l++) {
		size_t a = text_line_start(t, l), z = text_line_start(t, l + 1);
		for (; a < z; a += 256) syntax_faces(s, a, a + 256 < z ? a + 256 : z, f);
	}
}

int main(int argc, char **argv)
{
	static char b[1 << 25];
	FILE *fp = fopen(argv[2], "rb");
	size_t n = fread(b, 1, sizeof b, fp), r1, r2;
	size_t line = (size_t)atol(argv[3]);
	int reps = atoi(argv[4]);
	(void)argc;
	double t0 = now();
	Text *t = text_new(b, n);
	Syntax *s = syntax_open(argv[1], t);
	size_t top = line > 30 ? line - 30 : 0;
	window(s, t, top);
	while (syntax_update(s, t, NULL, &r1, &r2)) ;
	window(s, t, top);
	double open = now() - t0;
	static double key[4096], parse[4096], after[4096];
	for (int i = 0; i < reps; i++) {
		size_t p = text_line_start(t, line) + (size_t)(i % 3);
		const char *ins = i % 2 ? "x" : " ";
		text_insert(t, p, ins, 1);
		double a = now();
		syntax_edit(s, t, p, 0, ins, 1);
		window(s, t, top);
		double c = now();
		while (syntax_update(s, t, NULL, &r1, &r2)) ;
		double d = now();
		window(s, t, top);
		double e = now();
		key[i] = c - a, parse[i] = d - c, after[i] = e - d;
	}
	printf("%.3f %.4f %.4f %.4f\n", open, med(key, reps), med(parse, reps), med(after, reps));
	return 0;
}
