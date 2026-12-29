/* Oracle's UROWID text: main's own loop against the PR's str_base64, and both
   against Python's base64 (through diff.py), on random bytes of every length */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "str.h"
static int old(Str *b, const uint8_t *s, size_t n)   /* src/sql/ora.c on main 57e97bf6, rowid()'s second half */
{
	static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	if (str_add(b, "*", 1)) return -1;
	unsigned v = 0, bits = 0;
	for (size_t i = 1; i < n || bits; i++) {
		if (i < n) v = v << 8 | s[i], bits += 8;
		else v <<= 6 - bits, bits = 6;
		for (; bits >= 6; bits -= 6)
			if (str_add(b, digits + (v >> (bits - 6) & 63), 1)) return -1;
	}
	return 0;
}
int main(void)
{
	srand(7);
	long cases = 0;
	for (size_t n = 1; n <= 400; n++)
		for (int r = 0; r < 50; r++) {
			uint8_t s[400];
			for (size_t i = 0; i < n; i++) s[i] = (uint8_t)(rand() >> 7);
			Str a = { 0 }, b = { 0 };
			if (old(&a, s, n) || str_add(&b, "*", 1) || str_base64(&b, s + 1, n - 1)) return 2;
			if (a.n != b.n || memcmp(a.s, b.s, a.n)) { printf("DIFF at n=%zu\n", n); return 1; }
			for (size_t i = 1; i < n; i++) printf("%02x", s[i]);
			printf(" %.*s\n", (int)b.n - 1, b.s + 1);
			str_free(&a), str_free(&b); cases++;
		}
	fprintf(stderr, "%ld cases: the old loop and str_base64 agree\n", cases);
	return 0;
}
