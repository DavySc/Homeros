#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "text.h"
#include "str.h"
#include "sqlfmt.h"
#include "../src/sql/flow.h"
int main(int c, char **v)
{
	char b[4096];
	size_t n = fread(b, 1, sizeof b, stdin);
	Text *t = text_new(b, n);
	Str q = {0}, s = {0};
	if (c > 2) { size_t z = (size_t)atoi(v[2]); printf("flow [0,%zu) = %ld\n", z, flow(t, 0, z, 0, "", &q, &s)); return 0; }
	size_t (*u)[2], k = sqlfmt_units(v[1], t, &u);
	for (size_t i = 0; i < k; i++) {
		size_t a = u[i][0], z = u[i][1];
		printf("unit [%zu,%zu) ", a, z); fflush(stdout);
		printf("flow = %ld\n", flow(t, a, z, 0, "", &q, &s));
	}
	return 0;
}
