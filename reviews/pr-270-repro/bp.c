/* bp EXE FILE-SUFFIX LINE: a breakpoint on the line through the engine; prints its places and every event */
#include "../../src/debug/engine/engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv)
{
	Engine e;
	uint32_t thread;
	if (argc < 4 || !engine_open(&e, argv[1], 0, &thread)) return puts("no start"), 1;
	const EngineModule *m = &e.modules[0];
	uint64_t at[64], n = 0;
	for (uint32_t fi = 1; fi < m->rdi.s[RDI_SOURCE_FILES].n; fi += 1) {
		char path[1024];
		uint64_t len = rdi_path(&m->rdi, rdi_at(&m->rdi, RDI_SOURCE_FILES, RdiSourceFile, fi)->path_node, path, sizeof path - 1);
		path[len < sizeof path ? len : 0] = 0;
		if (len < strlen(argv[2]) || strcmp(path + len - strlen(argv[2]), argv[2])) continue;
		RdiSpan p = rdi_voffs_from_line(&m->rdi, fi, (uint32_t)atoi(argv[3]));
		for (uint64_t k = 0; k < p.n && n < 64; k += 1) at[n++] = m->image.base + ((const uint64_t *)p.p)[k];
	}
	printf("image base %llx size %llx; places:", (unsigned long long)m->image.base, (unsigned long long)m->image.size);
	for (uint64_t k = 0; k < n; k += 1) printf(" base+%llx", (unsigned long long)(at[k] - m->image.base));
	puts("");
	for (int i = 0; i < 10; i += 1) {
		TargetEvent ev = engine_run(&e, ENGINE_RUN, 0, at, (uint32_t)n);
		printf("event kind %d code %llu at base+%llx line %u\n", ev.kind, (unsigned long long)ev.code, (unsigned long long)(ev.addr - m->image.base), rdi_row(&m->rdi, ev.addr - m->image.base).line.line);
		if (ev.kind != TARGET_TRAP) break;
	}
	engine_close(&e);
	return 0;
}
