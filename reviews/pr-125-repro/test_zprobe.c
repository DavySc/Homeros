/* review probe: open FILE, rows cols, then key strings; prints the screen after each */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "core.h"
#include "fold.h"
#include "keys.h"
#include "../src/core/core_int.h"
static void show(Editor *e, Grid *g, const char *what)
{
	core_update(e);
	core_draw(e, g);
	printf("== %s: top %zu cursor %zu,%zu fold %s\n", what, e->win->top, e->win->line, e->win->col, e->win->fold ? "yes" : "no");
	for (int r = 0; r < g->rows; r++) {
		for (int c = 0; c < g->cols; c++) { const Cell *x = &g->c[r * g->cols + c]; if (x->len) fwrite(grid_text(x), 1, x->len, stdout); }
		putchar('\n');
	}
}
int main(int argc, char **argv)
{
	static Editor e; Grid g = { 0 };
	if (argc < 4) return 0;
	int rows = atoi(argv[2]), cols = atoi(argv[3]);
	if (core_open(&e, argv[1]) || grid_resize(&g, rows, cols)) return 1;
	layout_resize(&e, rows, cols);
	show(&e, &g, "open");
	for (int i = 4; i < argc; i++) {
		if (argv[i][0] == '@') { printf("core_fold close %d -> %d\n", atoi(argv[i] + 1), core_fold(&e, FOLD_CLOSE, (size_t)atoi(argv[i] + 1), 1)); show(&e, &g, argv[i]); continue; }
		if (argv[i][0] == '%') { printf("core_edit_file -> %d\n", core_edit_file(&e, argv[i] + 1, 0)); show(&e, &g, argv[i]); continue; }
		for (const char *k = argv[i]; *k; k++) keys_feed(&e, *k == '$' ? 27 : *k == '~' ? '\r' : (unsigned char)*k, 0);
		show(&e, &g, argv[i]);
	}
	core_free(&e);
	return 0;
}
