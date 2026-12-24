/* review of PR 206: oil_walk's list of a tree on stdout, one path a line,
   and on stderr the longest step of 2000 entries and the whole walk.
   usage: walk_cmp ROOT */
#include <stdio.h>
#include <time.h>
#include "core.h"
#include "../../Homeros/src/tools/oil.h"
static void put(const char *s, size_t n) { fwrite(s, 1, n, stdout); putchar('\n'); }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int argc, char **argv)
{
	OilWalk *w = oil_walk_open(argc > 1 ? argv[1] : ".");
	if (!w) { perror("open"); return 1; }
	double a = now(), worst = 0, s, t;
	int more, steps = 0;
	do { s = now(); more = oil_walk(w, 2000, put); t = now() - s; if (t > worst) worst = t; steps++; } while (more);
	fprintf(stderr, "%d steps, %.2f ms in all, longest step %.2f ms\n", steps, now() - a, worst);
	oil_walk_close(w);
	return 0;
}
