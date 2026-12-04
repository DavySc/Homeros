/* review of PR 125 at b9581bb7: folds of a window in another frame after an edit */
#include <stdio.h>
#include <string.h>
#include "core.h"
#include "fold.h"
#include "keys.h"
#include "syntax.h"
#include "text.h"
#include "../src/core/core_int.h"
static void parse(Editor *e)
{
	size_t r1, r2;
	while (e->buf->syn) {
		int r = syntax_update(e->buf->syn, e->buf->text, NULL, &r1, &r2);
		if (r1 < r2) core_folds(e, e->buf, r1, r2);
		if (r != 2) break;
	}
}
static void dump(Editor *e, const char *t)
{
	printf("%s: %zu lines\n", t, core_lines(e));
	FOR_ALL_TAB_WINDOWS(e, w) {
		printf("  window %s", w == e->win ? "(current)" : "(other)  ");
		for (size_t l = 0; l < core_lines(e); l++) {
			size_t a, z;
			if (w->fold && fold_closed(w->fold, l, &a, &z)) printf(" %zu-%zu", a + 1, z + 1);
			else printf(" .");
		}
		printf("\n");
	}
}
int main(int argc, char **argv)
{
	static Editor e;
	Grid g = { 0 };
	if (argc < 2 || grid_resize(&g, 30, 80) || core_open(&e, argv[1])) return 1;
	layout_resize(&e, 30, 80);
	parse(&e);
	if (core_fold(&e, FOLD_CLOSE, 8, 1) || core_split(&e, 0, 0)) return 2;
	if (argc > 2 && core_win_to_tab(&e, 0)) return 3;   /* any 2nd argument: the split goes to its own frame */
	dump(&e, "start");
	for (const char *k = argc > 3 ? argv[3] : "ggdddddd"; *k; k++) keys_feed(&e, *k == '~' ? KEY_ESC : *k == '|' ? KEY_ENTER : (unsigned char)*k, k[1] != 0);
	parse(&e);
	dump(&e, "after ggdddddd and the parse");
	for (Tab *t = e.tabs; t; t = t->next) { core_update(&e); core_draw(&e, t, &g); }
	core_free(&e);
	return 0;
}
