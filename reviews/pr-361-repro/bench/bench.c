/* how long flow() takes on a query of many conditions: bench N REPS */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../../src/sql/flow.h"
int main(int argc, char **argv)
{
	int n = argc > 1 ? atoi(argv[1]) : 200, reps = argc > 2 ? atoi(argv[2]) : 200;
	Str s = { 0 };
	str_addz(&s, "select a.x, b.y\n  from ta a\n  join tb b on b.id = a.id\n where a.c0 = 0\n");
	for (int i = 1; i < n; i++) str_addf(&s, "   and a.c%d = %d\n", i, i);
	Text *t = text_new(s.s, s.n);
	struct timespec t0, t1;
	size_t bytes = 0;
	long steps = 0;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (int r = 0; r < reps; r++) {
		Str q = { 0 }, v = { 0 };
		steps = flow(t, 0, s.n, 0, "", &q, &v);
		bytes = q.n;
		str_free(&q), str_free(&v);
	}
	clock_gettime(CLOCK_MONOTONIC, &t1);
	printf("%ld steps, %zu bytes sent, %.3f ms a call\n", steps, bytes, ((double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6) / reps);
	return 0;
}
