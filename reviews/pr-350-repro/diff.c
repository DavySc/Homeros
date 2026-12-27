/* diff NAME FILE SEED STEPS: random edits and windows on FILE's text; after
   each parse the bracket levels of a window (from a line's start) must equal
   those of a syntax opened fresh on the same text and asked the same window.
   Prints the first difference and exits 1. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grid.h"
#include "syntax.h"
#include "text.h"

#define LV(x) (((x) >= FACE_BRACKET_1 && (x) <= FACE_BRACKET_8) || (x) == FACE_PUNCTUATION_BRACKET || (x) == FACE_CONSTRUCTOR)
static unsigned long long rng;
static unsigned rnd(unsigned n) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (unsigned)(rng % n); }
static unsigned char f[1 << 20], g[1 << 20];
static size_t r1, r2;

static void window(Syntax *s, const Text *t, size_t top, size_t rows, unsigned char *o)
{
	size_t nl = text_lines(t), a = text_line_start(t, top), z = top + rows < nl ? text_line_start(t, top + rows) : text_len(t);
	if (a >= z) return;
	for (size_t p = a; p < z; p += 256) syntax_faces(s, p, p + 256 < z ? p + 256 : z, o + p);
}

int main(int argc, char **argv)
{
	static char b[1 << 20];
	FILE *fp = fopen(argv[2], "rb");
	size_t n = fread(b, 1, sizeof b / 2, fp);
	(void)argc;
	rng = 88172645463325252ULL + (unsigned long long)atol(argv[3]) * 7919;
	int steps = atoi(argv[4]);
	Text *t = text_new(b, n);
	Syntax *s = syntax_open(argv[1], t);
	static const char *const ins[] = { "(", ")", "[", "]", "{", "}", "x", " ", "\n", "\"", "/*", "*/", "f(a, ", "};", "'", "if (" };
	size_t top = 0;
	window(s, t, top, 50, f);
	while (syntax_update(s, t, NULL, &r1, &r2)) ;
	for (int i = 0; i < steps; i++) {
		size_t len = text_len(t), nl = text_lines(t);
		unsigned op = rnd(10);
		if (op < 5) {              /* an edit, mostly in or near the window */
			size_t a = text_line_start(t, top), p = rnd(4) ? a + rnd(3000) : rnd((unsigned)len);
			if (p > len - 1) p = len - 1;
			if (rnd(3) == 0 && len > 2000) {
				size_t d = 1 + rnd(4);
				if (p + d > len - 1) d = len - 1 - p;
				text_delete(t, p, d);
				syntax_edit(s, t, p, d, "", 0);
			} else {
				const char *x = ins[rnd(16)];
				text_insert(t, p, x, strlen(x));
				syntax_edit(s, t, p, 0, x, strlen(x));
			}
		} else if (op < 7) top = rnd((unsigned)nl);       /* a jump */
		else if (op < 9) top = top + 3 < nl ? top + 3 : top;   /* a scroll */
		else top = top > 20 ? top - 20 : 0;
		if (top >= text_lines(t)) top = text_lines(t) - 1;
		window(s, t, top, 50, f);                           /* the frame before the parse */
		if (rnd(4) == 0) continue;                          /* more keys before the parse */
		while (syntax_update(s, t, NULL, &r1, &r2)) ;
		memset(f, 0, sizeof f);
		window(s, t, top, 50, f);
		Syntax *q = syntax_open(argv[1], t);
		window(q, t, top, 50, g);
		while (syntax_update(q, t, NULL, &r1, &r2)) ;
		memset(g, 0, sizeof g);
		window(q, t, top, 50, g);
		while (syntax_update(q, t, NULL, &r1, &r2)) ;
		window(q, t, top, 50, g);
		while (syntax_update(s, t, NULL, &r1, &r2)) ;
		window(s, t, top, 50, f);
		syntax_free(q);
		size_t a = text_line_start(t, top), z = top + 50 < text_lines(t) ? text_line_start(t, top + 50) : text_len(t);
		for (size_t p = a; p < z; p++)
			if (f[p] != g[p] && LV(f[p]) && LV(g[p])) {
				printf("seed %s step %d: byte %zu (line %zu, window from line %zu): face %d, fresh %d\n", argv[3], i, p, text_line_of(t, p) + 1, top + 1, f[p], g[p]);
				static char out[1 << 20];
				text_read(t, 0, out, text_len(t));
				FILE *o = fopen("/tmp/diff-fail.txt", "wb");
				fwrite(out, 1, text_len(t), o);
				fclose(o);
				return 1;
			}
	}
	printf("seed %s: %d steps, no difference\n", argv[3], steps);
	return 0;
}
