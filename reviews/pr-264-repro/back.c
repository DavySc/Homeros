/* the PR's back-decode (src/debug/debug.c disassembly()), on a file of code bytes: for each offset on stdin, the starts of the up to 8 instructions before it */
#include <Zydis/Zydis.h>
#include <stdio.h>
#include <stdlib.h>
enum { CODE_BEFORE = 128 };
int main(int argc, char **argv)
{
	FILE *fp = fopen(argv[1], "rb"); (void)argc;
	fseek(fp, 0, SEEK_END); long size = ftell(fp); rewind(fp);
	unsigned char *all = malloc((size_t)size);
	if (fread(all, 1, (size_t)size, fp) != (size_t)size) return 1;
	ZydisDecoder d; ZydisDecodedInstruction in;
	ZydisDecoderInit(&d, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
	long pc;
	while (scanf("%ld", &pc) == 1) {
		if (pc < CODE_BEFORE || pc + 128 > size) { printf("%ld skip\n", pc); continue; }
		const unsigned char *b = all + pc - CODE_BEFORE; uint32_t cn = 256;
		uint32_t from = CODE_BEFORE, a, n = 0;
		for (uint32_t s0 = 0; s0 < CODE_BEFORE && from == CODE_BEFORE; s0 += 1) {
			for (a = s0, n = 0; a < CODE_BEFORE && ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&d, NULL, b + a, cn - a, &in)); a += in.length) n += 1;
			if (a == CODE_BEFORE) from = s0;
		}
		n = from < CODE_BEFORE ? n : 0;
		for (a = from; n > 8 && ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&d, NULL, b + a, cn - a, &in)); a += in.length) n -= 1;
		printf("%ld", pc);
		for (; a < CODE_BEFORE && ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&d, NULL, b + a, cn - a, &in)); a += in.length) printf(" %ld", pc - CODE_BEFORE + a);
		printf("\n");
	}
	return 0;
}
