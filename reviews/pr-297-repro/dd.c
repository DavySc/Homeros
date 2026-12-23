/* Differential driver (review of PR 297): loads FILE, feeds the bytes of
   KEYS as keys, and after each prints the text's hash, the cursor, the
   mode, the message and a hash of every cell; -v prints the screen too. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"

static unsigned long long fnv(unsigned long long h, const void *p, size_t n)
{
	const unsigned char *s = p;
	while (n--) h = (h ^ *s++) * 1099511628211ull;
	return h;
}

int main(int argc, char **argv)
{
	static Editor e;
	static unsigned char keys[1 << 20];
	int v = argc > 5;
	if (argc < 5 || core_open(&e, argv[1])) return 2;
	FILE *f = fopen(argv[2], "rb");
	size_t n = f ? fread(keys, 1, sizeof keys, f) : 0;
	int rows = atoi(argv[3]), cols = atoi(argv[4]);
	Grid g = { 0 };
	if (grid_resize(&g, rows, cols)) return 2;
	setvbuf(stdout, NULL, _IOLBF, 0);
	for (size_t i = 0; i < n; i++) {
		if (keys[i] == 0xfe) e.win->wrap = !e.win->wrap, e.win->left = 0, e.win->skipcol = 0;
		else if (keys[i] == 0xfd) e.win->lbr = !e.win->lbr;
		else keys_feed(&e, keys[i] == 0xff ? KEY_ESC : keys[i], 0);
		grid_clear(&g);
		core_draw(&e, NULL, &g);
		unsigned long long ht = 1469598103934665603ull, hg = ht;
		static char b[65536];
		size_t len = text_len(e.buf->text);
		for (size_t p = 0, k; p < len; p += k) k = text_read(e.buf->text, p, b, sizeof b), ht = fnv(ht, b, k);
		for (int c = 0; c < g.rows * g.cols; c++) hg = fnv(hg, &g.c[c].ch, 4), hg = fnv(hg, &g.c[c].len, 1), hg = fnv(hg, &g.c[c].face, 2), hg = fnv(hg, &g.c[c].bg, 1);
		printf("%zu k=%d t=%llx n=%zu cur=%zu,%zu mode=%d g=%llx at=%d,%d msg=[%s]\n", i, keys[i], ht, len, e.win->line, e.win->col, e.mode, hg, g.crow, g.ccol, e.msg);
		if (v) for (int r = 0; r < g.rows; r++) {
			for (int c = 0; c < g.cols; c++) { Cell *z = &g.c[r * g.cols + c]; if (z->len && z->len <= 4) fwrite(z->ch, 1, z->len, stdout); else if (z->len) putchar('#'); }
			putchar('\n');
		}
	}
	grid_free(&g);
	core_free(&e);
	return 0;
}
