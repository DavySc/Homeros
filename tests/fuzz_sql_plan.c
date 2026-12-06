/* libFuzzer: any bytes through package 22's showplan reader (plan.h), which
   reads the server's XML: no read outside the bytes, no leak, and the same
   lines from the same bytes. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../src/sql/plan.h"

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	char *x = malloc(n ? n : 1);   /* its own block: a read past n is ASan's */
	Str a = { 0 }, b = { 0 };
	if (!x) return 0;
	memcpy(x, d, n);
	int ra = plan_ms(x, n, &a), rb = plan_ms(x, n, &b);
	if (ra != rb || a.n != b.n || (a.n && memcmp(a.s, b.s, a.n))) abort();
	free(x), str_free(&a), str_free(&b);
	return 0;
}
