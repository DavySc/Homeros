/* review of PR 299: how often does the new base sum miss a change?
   Includes journal.c itself, so it is the PR's own sum_text. */
#include "../../src/file/journal.c"
#include <time.h>
static unsigned long long rs = 88172645463325252ULL;
static unsigned long long r64(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static uint32_t newsum(const char *p, size_t n) { uint64_t h[4] = { 0 }; sum_text(h, p, n); return str_hash(STR_HASH0, h, sizeof h); }
static uint32_t oldsum(const char *p, size_t n) { return str_hash(STR_HASH0, p, n); }
int main(int c, char **v)
{
	long T = c > 1 ? atol(v[1]) : 1000000;
	enum { N = 200 };   /* 6 blocks and a rest of 8 */
	static char a[N], b[N];
	const char *name[] = { "one bit", "two bits", "one byte", "a run of zeros", "two words of a lane swapped", "top bits of two words of a lane", "random 8 bytes" };
	for (int k = 0; k < 7; k++) {
		long missn = 0, misso = 0, same = 0;
		for (long t = 0; t < T; t++) {
			for (int i = 0; i < N; i += 8) { unsigned long long x = r64(); memcpy(a + i, &x, 8); }
			memcpy(b, a, N);
			size_t p = r64() % N, q = r64() % N;
			switch (k) {
			case 0: b[p] ^= (char)(1 << r64() % 8); break;
			case 1: b[p] ^= (char)(1 << r64() % 8); b[q] ^= (char)(1 << r64() % 8); break;
			case 2: b[p] = (char)r64(); break;
			case 3: { size_t len = 1 + r64() % (N - p); memset(b + p, 0, len); break; }
			case 4: { size_t x = r64() % 6, y = r64() % 6, l = r64() % 4; memcpy(b + 32 * x + 8 * l, a + 32 * y + 8 * l, 8); memcpy(b + 32 * y + 8 * l, a + 32 * x + 8 * l, 8); break; }
			case 5: { size_t x = r64() % 6, y = r64() % 6, l = r64() % 4; b[32 * x + 8 * l + 7] ^= (char)0x80; b[32 * y + 8 * l + 7] ^= (char)0x80; break; }
			case 6: { unsigned long long x = r64(); memcpy(b + p % (N - 8), &x, 8); break; }
			}
			if (!memcmp(a, b, N)) { same++; continue; }
			missn += newsum(a, N) == newsum(b, N);
			misso += oldsum(a, N) == oldsum(b, N);
		}
		printf("%-34s %ld changed texts: new sum missed %ld, main's sum missed %ld\n", name[k], T - same, missn, misso);
	}
	/* zero lanes are a fixed point of a zero block */
	char x[64] = { 0 }, y[64] = { 0 };
	memcpy(x + 32, "thirty-two bytes of unsaved text", 32);
	memcpy(y, "thirty-two bytes of unsaved text", 32);
	printf("32 NULs then text, text then 32 NULs: new %08x %08x, main's %08x %08x\n", newsum(x, 64), newsum(y, 64), oldsum(x, 64), oldsum(y, 64));
	return 0;
}
