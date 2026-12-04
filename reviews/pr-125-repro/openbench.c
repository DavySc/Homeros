#include <stdio.h>
#include <time.h>
#include "core.h"
#include "../src/core/core_int.h"
static double ms(struct timespec a, struct timespec b) { return (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6; }
int main(int argc, char **argv)
{
	static Editor e;
	Grid g = { 0 };
	struct timespec a, b, c;
	(void)argc;
	if (grid_resize(&g, 50, 120)) return 1;
	clock_gettime(CLOCK_MONOTONIC, &a);
	if (core_open(&e, argv[1])) return 1;
	clock_gettime(CLOCK_MONOTONIC, &b);
	layout_resize(&e, 50, 120);
	core_update(&e);
	core_draw(&e, &g);
	clock_gettime(CLOCK_MONOTONIC, &c);
	printf("%.1f/%.1f", ms(a, b), ms(a, c));
	return 0;
}
