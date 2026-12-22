/* libFuzzer: any bytes as an ELF file through the DWARF converter (src/debug/engine/dwconv.c over dwarf.c), then
   the reader over what it wrote: the converter never reads outside the file, and what it writes always opens.
   Seeds (tests/fuzz_debug_dwarf/): small programs built without the C library by gcc (DWARF 4 and 5) and clang. */
#include "../src/debug/engine/conv.h"
#include "../src/debug/engine/rdi.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	uint8_t *buf = malloc(size ? size : 1);   /* exact size, so ASan sees one byte past the file */
	memcpy(buf, data, size);
	uint64_t n = 0;
	uint8_t *rdi = rdi_from_dwarf(buf, size, &n);
	Rdi r;
	if (rdi && !rdi_open(&r, rdi, n)) abort();
	free(rdi), free(buf);
	return 0;
}
