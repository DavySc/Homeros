/* loads FILE into an exact-size block and converts it; prints the RDI's size */
#include "../../src/debug/engine/conv.h"
#include "../../src/debug/engine/rdi.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	if (!f || argc < 2) return 2;
	fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
	uint8_t *b = malloc(n ? n : 1);
	if (fread(b, 1, n, f) != (size_t)n) return 2;
	uint64_t m = 0;
	uint8_t *r = rdi_from_dwarf(b, n, &m);
	Rdi x;
	printf("rdi %s, %llu bytes, opens %d\n", r ? "made" : "none", (unsigned long long)m, r ? rdi_open(&x, r, m) : -1);
	free(r), free(b);
	return 0;
}
