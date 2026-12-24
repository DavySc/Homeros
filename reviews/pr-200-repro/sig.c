#include "org.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv)
{
	static const char cmds[] = "<>KJPp}{][uhtTM*x";
	for (int i = 1; i < argc; i++) {
		FILE *f = fopen(argv[i], "rb"); static char s[1 << 16]; size_t n = fread(s, 1, sizeof s, f); fclose(f);
		for (size_t pos = 0; pos <= n; pos++) {
			if (pos < n && ((unsigned char)s[pos] & 0xC0) == 0x80) continue;
			for (const char *c = cmds; *c; c++) {
				OrgEdit e; int r = org_struct(s, n, pos, *c, &e);
				unsigned long h = 1469598103934665603UL;
				if (!r) { for (size_t k = 0; k < e.len; k++) h = (h ^ (unsigned char)e.r[k]) * 1099511628211UL; h ^= e.a * 31 + e.b * 131 + e.cur * 7919 + (e.err ? 1 : 0); }
				printf("%s %zu %c %d %lx\n", argv[i], pos, *c, r, h);
			}
		}
	}
	return 0;
}
