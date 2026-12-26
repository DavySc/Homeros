/* selftype EXE: converts EXE's DWARF and checks that every record's and enum's RdiUdt names the type node it
   belongs to (self_type), which view.c's zig() reads the record's name through. */
#include "../../src/debug/engine/conv.h"
#include "../../src/debug/engine/rdi.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
	if (!f) return 2;
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	rewind(f);
	uint8_t *data = malloc((size_t)size);
	if (fread(data, 1, (size_t)size, f) != (size_t)size) return 2;
	uint64_t n = 0;
	uint8_t *out = rdi_from_dwarf(data, (uint64_t)size, &n);
	Rdi r;
	if (!out || !rdi_open(&r, out, n)) return puts("selftype: no RDI"), 2;
	uint64_t types = r.s[RDI_TYPE_NODES].n, wrong = 0, records = 0;
	for (uint32_t i = 1; i < types; i += 1) {
		const RdiType *y = rdi_at(&r, RDI_TYPE_NODES, RdiType, i);
		if (y->kind < 0x2000 || y->kind > 0x2003 || !y->c) continue;
		records += 1;
		uint32_t self = rdi_at(&r, RDI_UDTS, RdiUdt, y->c)->self_type;
		if (self != i && wrong++ < 5) printf("selftype: type node %u's record says it is node %u\n", i, self);
	}
	printf("selftype: %llu of %llu records name another node as themselves\n", (unsigned long long)wrong, (unsigned long long)records);
	return wrong != 0;
}
