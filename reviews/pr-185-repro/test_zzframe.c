/* Review of PR 185: a frame of a .v file whose first 400 lines are a
   comment, against the same text named .sv (no content rule).  -O2. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "check.h"
#include "core.h"
#include "grid.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e6 + t.tv_nsec / 1e3; }
static double frames(const char *path)
{
	Editor e;
	Grid g = { 0 };
	FILE *f = fopen(path, "w");
	CHECK(f);
	for (int i = 0; i < 400; i++) fputs("// licence text licence text licence text\n", f);
	fputs("module m (input a);\nendmodule\n", f);
	CHECK(!fclose(f) && !core_open(&e, path) && !grid_resize(&g, 40, 120));
	for (int i = 0; i < 20; i++) core_draw(&e, NULL, &g);
	double t0 = now();
	for (int i = 0; i < 500; i++) core_draw(&e, NULL, &g);
	double us = (now() - t0) / 500;
	core_free(&e);
	grid_free(&g);
	remove(path);
	return us;
}
int main(int argc, char **argv)
{
	char a[600], b[600];
	snprintf(a, sizeof a, "%s/f.v", argc > 1 ? argv[1] : "/tmp");
	snprintf(b, sizeof b, "%s/f.sv", argc > 1 ? argv[1] : "/tmp");
	for (int i = 0; i < 5; i++) {
		double v = frames(a), s = frames(b);
		printf("frame of f.v %.0f us, of f.sv %.0f us\n", v, s);
	}
	return 0;
}
