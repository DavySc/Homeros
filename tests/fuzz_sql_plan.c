/* libFuzzer: any bytes through package 22's plan readers (plan.h), SQL
   Server's XML and PostgreSQL's JSON: no read outside the bytes, no leak,
   and the same lines from the same bytes. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sql/plan.h"

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	char *x = malloc(n ? n : 1), *y = malloc(n ? n : 1);   /* their own blocks: a read past n is ASan's */
	Str a = { 0 }, b = { 0 };
	if (!x || !y) return free(x), free(y), 0;
	memcpy(x, d, n), memcpy(y, d, n);
	int ra = plan_ms(x, n, &a), rb = plan_ms(x, n, &b);
	if (ra != rb || a.n != b.n || (a.n && memcmp(a.s, b.s, a.n))) abort();
	a.n = b.n = 0;
	ra = plan_pg(x, n, 1, "select", 6, &a), rb = plan_pg(y, n, 1, "select", 6, &b);   /* each decodes its copy in place */
	if (ra != rb || a.n != b.n || (a.n && memcmp(a.s, b.s, a.n))) abort();
	free(x), free(y), str_free(&a), str_free(&b);
	return 0;
}
