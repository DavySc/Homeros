/* A Markdown fence's C# code: the face of each byte, for the fence names cs, csharp, c_sharp, c-sharp and C#.
   Neovim's side: fence.lua */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "syntax.h"
#include "text.h"
int main(void)
{
	static const char *const names[] = { "cs", "csharp", "c_sharp", "c-sharp", "cpp" };
	for (size_t k = 0; k < sizeof names / sizeof *names; k++) {
		char s[256];
		snprintf(s, sizeof s, "# t\n\n```%s\nclass A { int x = 1; }\n```\n", names[k]);
		unsigned char f[sizeof s];
		size_t r1, r2, n = strlen(s);
		Text *t = text_new(s, n);
		Syntax *y = syntax_open("a.md", t);
		if (!y) { puts("no syntax"); return 1; }
		syntax_faces(y, 0, n, f);
		while (syntax_update(y, t, NULL, &r1, &r2) == 2) ;
		syntax_faces(y, 0, n, f);
		const char *c = strstr(s, "class");
		printf("%-8s: ", names[k]);
		for (size_t i = (size_t)(c - s); s[i] != '\n'; i++) printf("%c%02d ", s[i], f[i]);
		putchar('\n');
		syntax_free(y); text_free(t);
	}
	return 0;
}
