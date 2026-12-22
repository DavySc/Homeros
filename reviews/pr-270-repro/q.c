/* q EXE [FILE-SUFFIX MAXLINE]: the procedures of EXE's RDI, and per line of the file its places */
#include "../../src/debug/engine/conv.h"
#include "../../src/debug/engine/rdi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
	uint8_t *b = malloc(n);
	if (fread(b, 1, n, f) != (size_t)n) return 2;
	uint64_t m = 0;
	uint8_t *bytes = rdi_from_dwarf(b, n, &m);
	Rdi r;
	if (!bytes || !rdi_open(&r, bytes, m)) return puts("no rdi"), 1;
	for (uint32_t i = 1; i < r.s[RDI_PROCEDURES].n; i += 1) {
		const RdiSymbol *y = rdi_at(&r, RDI_PROCEDURES, RdiSymbol, i);
		const RdiScope *s = rdi_at(&r, RDI_SCOPES, RdiScope, y->root_scope);
		RdiSpan nm = rdi_str(&r, y->name), ln = rdi_str(&r, y->link_name);
		if (argc < 5) {
			printf("proc %u '%.*s' link '%.*s'", i, (int)nm.n, (const char *)nm.p, (int)ln.n, (const char *)ln.p);
			for (uint32_t k = s->voff_first; k < s->voff_opl; k += 2) printf(" [%llx, %llx)", (unsigned long long)*rdi_at(&r, RDI_SCOPE_VOFFS, uint64_t, k), (unsigned long long)*rdi_at(&r, RDI_SCOPE_VOFFS, uint64_t, k + 1));
			puts("");
		}
	}
	for (uint32_t fi = 1; argc > 3 && fi < r.s[RDI_SOURCE_FILES].n; fi += 1) {
		char path[1024];
		uint64_t len = rdi_path(&r, rdi_at(&r, RDI_SOURCE_FILES, RdiSourceFile, fi)->path_node, path, sizeof path - 1);
		path[len < sizeof path ? len : 0] = 0;
		if (len < strlen(argv[2]) || strcmp(path + len - strlen(argv[2]), argv[2])) continue;
		printf("file %u %s\n", fi, path);
		for (int line = 1; line <= atoi(argv[3]); line += 1) {
			RdiSpan p = rdi_voffs_from_line(&r, fi, (uint32_t)line);
			if (!p.n) continue;
			printf("  line %d:", line);
			for (uint64_t k = 0; k < p.n; k += 1) printf(" %llx", (unsigned long long)((const uint64_t *)p.p)[k]);
			puts("");
		}
	}
	return 0;
}
