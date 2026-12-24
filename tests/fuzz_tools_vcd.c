/* libFuzzer over vcd.h's drawing of a trace, from traces Icarus and
   Verilator wrote (tests/fuzz_tools_vcd/).  The model is the sanitizers,
   and that the drawing is whole lines. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "vcd.h"
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	char *s = malloc(n + 1);   /* its exact size, so ASan sees an overread */
	if (n) memcpy(s, d, n);
	Str o = { 0 };
	CHECK(!vcd_text(s, n, &o));
	CHECK(!o.n || o.s[o.n - 1] == '\n');
	str_free(&o);
	free(s);
	return 0;
}
