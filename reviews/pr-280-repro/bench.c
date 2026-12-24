/* Review of PR 280: the cost of a frame in three cases, in user CPU time.
   usage: bench FILE CASE N   CASE: page (every line differs from the last
   frame), line (the cursor moves a line), same (nothing changes) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include "core.h"
#include "grid.h"
#include "syntax.h"

int main(int argc, char **argv)
{
	static Editor e;
	static Grid g;
	size_t r1, r2;
	if (argc < 4 || core_open(&e, argv[1]) || grid_resize(&g, 50, 160)) return 2;
	int n = atoi(argv[3]);
	if (e.buf->syn) while (syntax_update(e.buf->syn, e.buf->text, NULL, &r1, &r2)) {}
	for (int i = 0; i < 20; i++) core_scroll_page(&e, 1, 1), core_update(&e), core_draw(&e, NULL, &g);
	struct rusage a, b;
	getrusage(RUSAGE_SELF, &a);
	for (int i = 0; i < n; i++) {
		if (*argv[2] == 'p') core_scroll_page(&e, i & 1 ? -1 : 1, 1);
		if (*argv[2] == 'l') e.win->line += i & 1 ? -1 : 1;
		if (e.buf->syn) while (syntax_update(e.buf->syn, e.buf->text, NULL, &r1, &r2)) {}
		core_update(&e);
		core_draw(&e, NULL, &g);
	}
	getrusage(RUSAGE_SELF, &b);
	double us = (double)(b.ru_utime.tv_sec - a.ru_utime.tv_sec) * 1e6 + (double)(b.ru_utime.tv_usec - a.ru_utime.tv_usec);
	printf("%.1f\n", us / n);
	return 0;
}
