/* K on a C# name through csharp-ls: what the server answers is in the wrapper's log (LSPLOG.out);
   this presses K on WORD until the float is up and prints the float's faces per byte.
   usage: p_k FILE WORD */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void keys(Editor *e, const char *s) { for (; *s; s++) keys_input(e, (unsigned char)*s, s[1] != 0); }
int main(int argc, char **argv)
{
	static Editor e; static Grid g; static char all[1 << 16];
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(argc >= 3 && !core_open(&e, argv[1]) && e.buf->lsp && !grid_resize(&g, 24, 80));
	size_t n = text_len(e.buf->text); text_read(e.buf->text, 0, all, n);
	char *p = strstr(all, argv[2]); CHECK(p);
	size_t line = 0, col = 0;
	for (char *c = all; c < p; c++) if (*c == '\n') line++, col = 0; else col++;
	core_goto(&e, line, col);
	core_draw(&e, NULL, &g);
	double t0 = ms();
	while (ms() - t0 < 60e3 && !e.pop) { keys(&e, "K"); for (double q = ms(); ms() - q < 1000 && !e.pop; ) loop_once(20); }
	if (!e.pop) { printf("no float in 60 s, msg [%s]\n", e.msg); return 1; }
	for (int i = 0; i < 20; i++) { core_draw(&e, NULL, &g); loop_once(20); }
	core_draw(&e, NULL, &g);
	printf("float after %.0f ms: y %d x %d w %d h %d\n", ms() - t0, e.pop->y, e.pop->x, e.pop->w, e.pop->h);
	for (int r = e.pop->y; r < e.pop->y + e.pop->h && r < g.rows; r++) {
		printf("  text |"); for (int c = e.pop->x; c < e.pop->x + e.pop->w && c < g.cols; c++) { const Cell *x = &g.c[r * g.cols + c]; if (x->len) fwrite(grid_text(x), 1, x->len, stdout); } printf("|\n");
		printf("  face |"); for (int c = e.pop->x; c < e.pop->x + e.pop->w && c < g.cols; c++) { const Cell *x = &g.c[r * g.cols + c]; printf("%02d ", (int)x->face); } printf("|\n");
	}
	return 0;
}
