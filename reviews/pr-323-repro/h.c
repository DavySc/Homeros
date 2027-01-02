/* review of PR 323: what the tests do not ask of orgfx_latex, orgfx_conceal and orgfx_latex_header */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "org.h"
#include "syntax.h"
#include "text.h"
static void pr(const char *w, OrgTex *o, size_t k) { printf("%s: %zu", w, k); for (size_t i = 0; i < k; i++) printf(" [%zu %zu %d]", o[i].a, o[i].z, o[i].display); printf("\n"); }
int main(int c, char **v)
{
	int s = c > 1 ? atoi(v[1]) : 0;
	Text *t; OrgFx *x; OrgTex *o; Conceal cc[8];
	if (s == 0) {   /* never updated: nothing, no read of a text it has not got */
		t = text_new("a $x$\n\\alpha\n#+LATEX_HEADER: y\n", 31); x = orgfx_new(t); o = malloc(4 * sizeof *o);
		pr("latex before any update", o, orgfx_latex(x, 0, o, 4)); pr("header", o, orgfx_latex_header(x, o, 4));
		printf("conceal: %zu\n", orgfx_conceal(x, 1, cc, 8));
	} else if (s == 1) {   /* cap 0 on an environment's line */
		t = text_new("\\begin{x}\n\\end{x}\n", 18); x = orgfx_new(t); orgfx_update(x, NULL); o = malloc(1);
		printf("cap 0: %zu\n", orgfx_latex(x, 0, (OrgTex *)(o + 1), 0));
	} else if (s == 2) {   /* three fragments, room for two */
		t = text_new("$a$ $b$ $c$\n", 12); x = orgfx_new(t); orgfx_update(x, NULL); o = malloc(2 * sizeof *o);
		pr("cap 2", o, orgfx_latex(x, 0, o, 2));
	} else if (s == 3) {   /* two headers, room for one */
		t = text_new("#+LATEX_HEADER: a\n#+LATEX_HEADER: b\n", 36); x = orgfx_new(t); orgfx_update(x, NULL); o = malloc(sizeof *o);
		pr("hdr cap 1", o, orgfx_latex_header(x, o, 1));
	} else if (s == 4) {   /* a deletion at a line's start: the line starts at hc */
		t = text_new("a\nbx^{2}\n$c$ d\n", 15); x = orgfx_new(t); orgfx_update(x, NULL); o = malloc(4 * sizeof *o);
		orgfx_edit(x, t, 2, 1, 0); text_delete(t, 2, 1);
		size_t k = orgfx_conceal(x, 1, cc, 8);
		printf("conceal on the edited line: %zu", k); for (size_t i = 0; i < k; i++) printf(" [%zu %zu]", cc[i].a, cc[i].z); printf("\n");
		pr("latex line 2", o, orgfx_latex(x, 2, o, 4));
	} else if (s == 5) {   /* an insertion right after a fragment (z == lo) and right before one */
		t = text_new("$a$\n$b$\n", 8); x = orgfx_new(t); orgfx_update(x, NULL); o = malloc(4 * sizeof *o);
		orgfx_edit(x, t, 3, 0, 1); text_insert(t, 3, "y", 1);
		pr("line 0 after y typed at its end", o, orgfx_latex(x, 0, o, 4));
		pr("line 1", o, orgfx_latex(x, 1, o, 4));
	} else if (s == 6) {   /* a line past the text */
		t = text_new("a $x$\n", 6); x = orgfx_new(t); orgfx_update(x, NULL); o = malloc(4 * sizeof *o);
		pr("line 1 of 1", o, orgfx_latex(x, 1, o, 4)); printf("conceal: %zu\n", orgfx_conceal(x, 1, cc, 8));
	}
	return 0;
}
