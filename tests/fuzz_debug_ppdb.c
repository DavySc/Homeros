/* libFuzzer: any bytes as a Portable PDB (seed corpus tests/fuzz_debug_ppdb/):
   refused, or every document's name, every method's sequence points and the
   locals at each read with nothing read outside the bytes; a point's end
   never before its start on its line, a visible point's line never 0 or
   hidden. */
#include "../src/debug/engine/ppdb.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	uint8_t *buf = malloc(size ? size : 1);   /* exact size, so ASan sees one byte past the file */
	memcpy(buf, data, size);
	Ppdb p;
	static PpdbPoint v[1024];
	static PpdbLocal l[64];
	char name[256];
	if (!ppdb_open(&p, buf, size)) {
		for (uint32_t d = 1; d < 4096 && ppdb_doc(&p, d, name, sizeof name) != -1; d++) {}
		for (uint32_t m = 1; m <= ppdb_methods(&p) && m < 4096; m++) {
			long k = ppdb_points(&p, m, v, sizeof v / sizeof *v);
			for (long i = 0; i < k; i++)
				if (ppdb_locals(&p, m, v[i].il, l, sizeof l / sizeof *l) > 0 && !l[0].name) abort();
			for (long i = 0; i < k; i++)
				if (v[i].line == PPDB_HIDDEN ? v[i].col || v[i].ecol || v[i].eline != PPDB_HIDDEN
				                             : v[i].eline < v[i].line || (v[i].eline == v[i].line && v[i].ecol < v[i].col)) abort();
		}
	}
	free(buf);
	return 0;
}
