#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "core.h"
#include "keys.h"
#include "syntax.h"
#include "text.h"
#include "../src/core/core_int.h"
static double ms(struct timespec a, struct timespec b) { return (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6; }
static int cmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static void parse(Editor *e)
{
	size_t r1, r2;
	while (e->buf->syn) {
		int r = syntax_update(e->buf->syn, e->buf->text, NULL, &r1, &r2);
		if (r1 < r2) core_folds(e, e->buf, r1, r2);
		if (r != 2) break;
	}
}
/* argv[2]: keys of one edit ("x", "dd", "J"); time feed + update + draw, the parse outside */
int main(int argc, char **argv)
{
	static Editor e;
	static double t[400];
	Grid g = { 0 };
	struct timespec a, b;
	if (argc < 3 || grid_resize(&g, 50, 120) || core_open(&e, argv[1])) return 1;
	layout_resize(&e, 50, 120);
	parse(&e);
	e.win->line = core_lines(&e) / 2;
	core_update(&e); core_draw(&e, &g);
	for (int i = 0; i < 400; i++) {
		clock_gettime(CLOCK_MONOTONIC, &a);
		for (const char *k = argv[2]; *k; k++) keys_feed(&e, (unsigned char)*k, k[1] != 0);
		core_update(&e);
		core_draw(&e, &g);
		clock_gettime(CLOCK_MONOTONIC, &b);
		t[i] = ms(a, b);
		parse(&e);
		core_update(&e); core_draw(&e, &g);
	}
	qsort(t, 400, sizeof *t, cmp);
	printf("%.3f %.3f", t[200], t[399]);
	return 0;
}
