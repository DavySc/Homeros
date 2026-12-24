/* libFuzzer on split() and db2_query's net: any text, as a NUL-terminated Str holds it */
#include "../Homeros/src/sql/db2.c"
int LLVMFuzzerTestOneInput(const uint8_t *p, size_t n)
{
	char *t = malloc(n + 1);
	memcpy(t, p, n), t[n] = 0;
	size_t l = strlen(t), a, e, last = 0, k = 0;
	char *u = malloc(l + 1);   /* exactly l + 1 bytes, so a read past the NUL is seen */
	memcpy(u, t, l + 1);
	Db2 d = {0};
	d.sql.s = u, d.sql.n = l;
	while (split(&d, &a, &e)) {
		if (a < last || e < a || e > l || d.next > l || (k && d.next <= last)) __builtin_trap();   /* pieces in order, inside the text, always forward */
		last = d.next, k++;
		if (k > l + 1) __builtin_trap();
	}
	free(u), free(t);
	return 0;
}
