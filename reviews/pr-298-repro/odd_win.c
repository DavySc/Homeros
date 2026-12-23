/* Review of PR 298, Windows: file_text and file_load against the bytes
   written (not against each other: both read through the C runtime's read(),
   so a handle left in text mode would cut both at a Ctrl-Z and drop CRs).
   zig cc -target x86_64-windows-gnu -std=c17 -D_FILE_OFFSET_BITS=64 -Iinclude -O1 -g -o /tmp/odd_win.exe \
     reviews/pr-298-repro/odd_win.c src/file/*.c src/loop/*.c src/str/*.c src/text/*.c -lshell32 && wine /tmp/odd_win.exe */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "file.h"

static unsigned long long s = 1;
static unsigned rnd(unsigned n) { s = s * 6364136223846793005ull + 1442695040888963407ull; return (unsigned)(s >> 33) % n; }
enum { BLOCK = 1 << 16, MAX = 4 * BLOCK + 64 };
static char a[MAX], c[MAX], got[MAX + 1];

int main(void)
{
	int fails = 0, ndos = 0, N = 400;
	const char *path = "pr298-odd.bin";
	for (int i = 0; i < N; i++) {
		size_t len = rnd(8) ? rnd(4) * BLOCK + (rnd(3) ? rnd(40) : BLOCK - 20 + rnd(40)) : rnd(6), n, m;
		int kind = (int)rnd(4);
		for (size_t p = 0; p < len; p++)
			a[p] = kind == 0 ? "x\r\n\x1a\0\xff\xc3y"[rnd(8)] : rnd(12) ? "abcdefgh\x1a\xe2\x82\xac"[rnd(12)] : kind == 3 && !rnd(3) ? '\r' : '\n';
		if (kind >= 2) for (size_t p = 1; p < len; p++) if (a[p] == '\n' && a[p - 1] != '\r' && a[p - 1] != '\n') a[p - 1] = '\r'; else if (a[p] == '\n') a[p] = 'n';
		if (kind >= 2 && len && a[0] == '\n') a[0] = 'n';
		if (kind == 3 && len > 2 && !rnd(2)) { a[len - 1] = '\n'; a[len - 2] = 'y'; }
		FILE *f = fopen(path, "wb");
		if (!f || fwrite(a, 1, len, f) != len) return 2;
		fclose(f);
		memcpy(c, a, len); n = len;
		int want = file_eol(c, &n), g;
		ndos += want;
		char *d;
		FileId x, y;
		if (file_load(path, &d, &m, &x) || m != len || memcmp(d, a, len)) { printf("FAIL file_load file %d len %zu got %zu\n", i, len, m); fails++; }
		free(d);
		Text *t = file_text(path, &g, &m, &y);
		if (!t || m != len || g != want || text_len(t) != n || text_read(t, 0, got, n + 1) != n || memcmp(got, c, n)) { printf("FAIL file_text file %d len %zu kind %d: size %zu dos %d (want %d) text %zu (want %zu)\n", i, len, kind, m, g, want, t ? text_len(t) : 0, n); fails++; }
		if (x.size != y.size || x.ino != y.ino || x.mtime_ns != y.mtime_ns) { printf("FAIL id file %d\n", i); fails++; }
		text_free(t);
	}
	remove(path);
	/* a missing file and a directory */
	int g; size_t m; FileId y;
	Text *t = file_text("pr298-none.bin", &g, &m, &y);
	if (!t || text_len(t) || y.exists || g != 1) { puts("FAIL missing"); fails++; }
	text_free(t);
	t = file_text(".", &g, &m, &y);
	if (t) { puts("FAIL directory read"); fails++; }
	printf("odd_win: %d files (%d dos), %d failures\n", N, ndos, fails);
	return fails != 0;
}
