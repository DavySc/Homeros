#include <stdio.h>
#include "head.h"
static void cells(void) { screen(); printf("   crow %d ccol %d cells:", g.crow, g.ccol); for (int c = 0; c < 22; c++) { const Cell *x = &g.c[g.crow * g.cols + c]; printf(" %d[%.*s]", c, x->len, grid_text(x)); } printf("\n"); }
static void fl(void) { const char *s = screen(); for (const char *p = s; (p = strstr(p, "│")); ) { const char *q = strchr(p, '\n'); printf("   %.*s\n", (int)(q - p), p); p = q; } }
int main(void)
{
	CHECK(mkdtemp(dir) && !chdir(dir));
	touch("a.txt", "hi\n"); touch("b.c", "bee\n"); mkdir("sub", 0700); touch("sub/in", "in\n");
	CHECK(!core_open(&e, "a.txt"));
	type(" e"); P("normal"); cells();
	type("A"); P("A"); cells();
	type("X"); P("typed X"); cells();
	type("\x1bu");
	type("i"); P("i"); cells(); type("\x1b");
	type("$"); P("$"); cells();
	type("a"); P("a"); cells(); type("\x1b");
	type("o"); P("o"); cells(); type("new"); cells(); type("\x1bu");
	type(":e!\r"); P(":e!"); dump(); printf("   lines=%zu\n", core_lines(&e));
	type("ikeep.txt\x1b:w\r"); P(":w after :e! and one new line"); fl();
	type("y"); printf("   a.txt %d b.c %d sub %d sub/in %d keep.txt %d\n", exists("a.txt"), exists("b.c"), exists("sub"), exists("sub/in"), exists("keep.txt"));
	return 0;
}
