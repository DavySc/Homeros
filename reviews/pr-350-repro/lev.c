/* lev PATH-AS-NAME FILE: one char per byte, 1-8 a bracket level, space else; newlines kept */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grid.h"
#include "syntax.h"
#include "text.h"
int main(int argc, char **argv)
{
	static char b[1 << 24];
	static unsigned char f[1 << 24];
	FILE *fp = fopen(argv[2], "rb");
	size_t n = fread(b, 1, sizeof b, fp), r1, r2;
	(void)argc;
	Text *t = text_new(b, n);
	Syntax *s = syntax_open(argv[1], t);
	if (!s) return 2;
	size_t w = 4096;
	for (size_t a = 0; a < n; a += w) syntax_faces(s, a, a + w < n ? a + w : n, f + a);
	while (syntax_update(s, t, NULL, &r1, &r2) == 2) ;
	while (syntax_update(s, t, NULL, &r1, &r2)) ;
	for (size_t a = 0; a < n; a += w) {
		syntax_faces(s, a, a + w < n ? a + w : n, f + a);
		while (syntax_update(s, t, NULL, &r1, &r2)) ;
		syntax_faces(s, a, a + w < n ? a + w : n, f + a);
	}
	for (size_t i = 0; i < n; i++)
		if ((b[i] & 0xc0) != 0x80) putchar(b[i] == '\n' ? '\n' : f[i] >= FACE_BRACKET_1 && f[i] <= FACE_BRACKET_8 ? '1' + f[i] - FACE_BRACKET_1 : ' ');
	return 0;
}
