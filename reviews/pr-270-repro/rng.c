/* prints every range of every entry that has DW_AT_ranges: "offset first opl" */
#include "../../src/debug/engine/dwarf.h"
#include <stdio.h>
#include <stdlib.h>
static void each(void *ctx, uint64_t a, uint64_t b) { printf("%llx %llx %llx\n", (unsigned long long)*(uint64_t *)ctx, (unsigned long long)a, (unsigned long long)b); }
int main(int argc, char **argv)
{
	FILE *f = fopen(argv[argc - 1], "rb");
	fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
	uint8_t *b = malloc(n);
	if (fread(b, 1, n, f) != (size_t)n) return 2;
	Dwarf d; DwUnit u; DwDie e;
	if (!dwarf_open(&d, b, n)) return 3;
	for (uint64_t at = 0; dw_unit(&d, &at, &u); dw_unit_free(&u))
		for (uint64_t e_at = u.entries; dw_die(&u, &e_at, &e); ) if (e.tag && dw_attr(&u, &e, DW_AT_ranges).cls) dw_ranges(&u, &e, each, &e.offset);
	return 0;
}
