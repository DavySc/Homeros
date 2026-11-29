/* faces of a raw string with a language delimiter, per byte; and how long the first open + parse of a file takes */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syntax.h"
#include "text.h"
int main(int argc, char **argv)
{
	static const char s[] = "const char *l = R\"lua(local x = 1)lua\";\nconst char *p = R\"(local x = 1)\";\n";
	unsigned char f[sizeof s];
	size_t r1, r2;
	const char *name = argc > 1 ? argv[1] : "a.cc";
	Text *t = text_new(s, strlen(s));
	Syntax *y = syntax_open(name, t);
	if (!y) { puts("no syntax"); return 1; }
	syntax_faces(y, 0, strlen(s), f);
	while (syntax_update(y, t, NULL, &r1, &r2) == 2) ;
	syntax_faces(y, 0, strlen(s), f);
	for (size_t i = 0; s[i]; i++) { if (s[i] == '\n') putchar('\n'); else printf("%c%02d ", s[i], f[i]); }
	syntax_free(y); text_free(t);
	return 0;
}
