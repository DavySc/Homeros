#include "org.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc, char **argv)
{
	long calls = 0, bad = 0;
	for (int i = 1; i < argc; i++) {
		FILE *f = fopen(argv[i], "rb"); static char s[1 << 16]; size_t n = fread(s, 1, sizeof s, f); fclose(f);
		for (size_t pos = 0; pos <= n; pos++) {
			if (pos < n && ((unsigned char)s[pos] & 0xC0) == 0x80) continue;
			for (const char *c = "MTx"; *c; c++) {
				OrgEdit e; if (org_struct(s, n, pos, *c, &e)) continue;
				calls++;
				long k[256] = { 0 };
				for (size_t j = e.a; j < e.b; j++) k[(unsigned char)s[j]]++;
				for (size_t j = 0; j < e.len; j++) k[(unsigned char)e.r[j]]--;
				for (int b = 0; b < 256; b++) if (k[b] > 0 && b != 0x78 && b > ' ' && !strchr("0123456789-+*.)[]X/%:TOD", b)) { printf("LOSS %s %zu %c byte %c %ld\n", argv[i], pos, *c, b, k[b]); bad++; break; }
			}
		}
	}
	printf("%ld calls, %ld change other bytes\n", calls, bad);
	return 0;
}
