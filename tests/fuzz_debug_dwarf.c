/* libFuzzer: any bytes as an ELF file through the DWARF converter (src/debug/engine/dwconv.c over dwarf.c), then
   the reader over what it wrote: the converter never reads outside the file, and what it writes always opens.
   Seeds (tests/fuzz_debug_dwarf/): small programs built without the C library by gcc (DWARF 4 and 5) and clang;
   seed.c built by gcc and clang at -O1 and -O2 with DWARF 2 to 5 (its names say how), so location and range lists
   are read; v.zig by Zig's own backend (zig build-exe -fno-llvm -fsingle-threaded -OReleaseSmall -fno-strip: its
   variant records, packed fields); gcc-unnamed-fan (unnamed-fan.s), a record with 24 unnamed members of its own
   type. The sources are seeds too. */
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
