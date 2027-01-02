/* the PR's composes() (src/keys/regex.c) for every code point */
#include <stdio.h>
#include "uni.h"
int main(void)
{
	for (unsigned c = 0x80; c <= 0x10ffff; c++) {
		if (c >= 0xd800 && c <= 0xdfff) continue;
		unsigned char t[5] = " ";
		if (uni_glen(t, 1 + (size_t)uni_put(t + 1, c), 0) > 1) printf("%04X\n", c);
	}
}
