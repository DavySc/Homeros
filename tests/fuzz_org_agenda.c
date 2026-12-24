/* org_agenda (src/org/agenda.c) on arbitrary text: the first byte picks
   the key, the next two the clock and a day offset, a match runs to the
   first newline for m and M, and a NUL splits two files.  The buffers are
   exactly the text, so ASan sees a read past it; the answer has one OrgAt
   per line, each inside its file.  (After the PR 203 review's fuzzer.) */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "org.h"

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	if (n < 3) return 0;
	int key = "adtmM"[d[0] % 5];
	long now = 29386530 + (long)(int8_t)d[1] * 60, day = now / 1440 + (d[2] & 128 ? (int8_t)(d[2] << 1) / 2 : 0);
	d += 3, n -= 3;
	char match[64] = "";
	if (key == 'm' || key == 'M') {
		const uint8_t *e = memchr(d, '\n', n);
		size_t mn = e ? (size_t)(e - d) : n;
		mn = mn > 63 ? 63 : mn;
		memcpy(match, d, mn);
		if (strlen(match) != mn) return 0;
		d += mn, n -= mn;
	}
	const uint8_t *z = memchr(d, 0, n);
	size_t n0 = z ? (size_t)(z - d) : n, n1 = z ? n - n0 - 1 : 0;
	char *a = malloc(n0 ? n0 : 1), *b = malloc(n1 ? n1 : 1);
	memcpy(a, d, n0);
	if (z) memcpy(b, z + 1, n1);
	OrgFile f[2] = { { "a.org", a, n0 }, { "dir/b.org", b, n1 } };
	size_t len, lines;
	const OrgAt *at;
	const char *t = org_agenda(f, z ? 2 : 1, key, match, day, now, &len, &at, &lines);
	if (t) {
		size_t nl = 0;
		for (size_t i = 0; i < len; i++) nl += t[i] == '\n';
		if (nl != lines) abort();
		for (size_t i = 0; i < lines; i++) if (at[i].file > 1 || (at[i].file >= 0 && at[i].pos > f[at[i].file].n)) abort();
	}
	free(a), free(b);
	return 0;
}
