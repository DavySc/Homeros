/* libFuzzer: any bytes as a Linux program's image in memory, through the unwinder (src/debug/engine/unwind.c): its
   .eh_frame made into a table, then four steps up from a place and a stack the first 16 bytes give (offsets into
   the image, which is the stack too). Nothing is read outside the image. Seeds (tests/fuzz_debug_unwind/): the C
   program of test_debug_unwind_linux.c built by gcc and clang at -O2, its segments laid where they are mapped. */
#include "../src/debug/engine/unwind.h"
#include <stdlib.h>
#include <string.h>

#define BASE 0x10000000ull
static const uint8_t *image;
static size_t image_n;

static bool fake_read(Target *t, uint64_t addr, void *bytes, uint32_t n)
{
	(void)t;
	if (addr < BASE || addr - BASE > image_n || n > image_n - (addr - BASE)) return false;
	memcpy(bytes, image + (addr - BASE), n);
	return true;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 16) return 0;
	uint8_t *buf = malloc(size - 16 ? size - 16 : 1);   /* exact size, so ASan sees one byte past the image */
	memcpy(buf, data + 16, size - 16);
	image = buf, image_n = size - 16;
	UnwindModule m;
	if (unwind_module(fake_read, NULL, BASE, &m)) {
		TargetRegs r = {0};
		memcpy(&r.rip, data, 8), memcpy(&r.gp[4], data + 8, 8);
		r.rip += BASE, r.gp[4] += BASE;
		for (int i = 0; i < 4 && unwind_step(fake_read, NULL, &m, &r, i > 0); i += 1) continue;
		free(m.table);
	}
	free(buf);
	return 0;
}
