/* csharp-ls through Homeros's lsp.c and keys (after research/csharp/e2e.c).
   usage: p_cs FILE WORD [SECONDS]: opens FILE, presses gd on the first WORD until the buffer or line changes
   (the server may still be loading; the answers to the earlier presses jump again, so it waits 3 s for them
   and goes back with C-o), then adds a line with a type error and waits for a diagnostic. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void keys(Editor *e, const char *s) { for (; *s; s++) keys_input(e, (unsigned char)*s, s[1] != 0); }
int main(int argc, char **argv)
{
	static Editor e;
	static char all[1 << 16];
	setvbuf(stdout, NULL, _IONBF, 0);
	double limit = argc > 3 ? atof(argv[3]) * 1e3 : 60e3;
	CHECK(argc >= 3 && !core_open(&e, argv[1]));
	if (!e.buf->lsp) { puts("no server for this file"); return 1; }
	double t0 = ms();
	printf("server %s\n", lsp_name(e.buf->lsp, &(int){0}));
	size_t n = text_len(e.buf->text); CHECK(n < sizeof all);
	text_read(e.buf->text, 0, all, n);
	char *p = strstr(all, argv[2]); CHECK(p);
	size_t line = 0, col = 0;
	for (char *c = all; c < p; c++) if (*c == '\n') line++, col = 0; else col++;
	core_goto(&e, line, col);
	const char *start = e.buf->path;
	while (ms() - t0 < limit && e.buf->path == start && e.win->line == line) {
		keys(&e, "gd");
		for (double q = ms(); ms() - q < 1000 && e.buf->path == start && e.win->line == line; ) loop_once(20);
	}
	if (e.buf->path == start && e.win->line == line) printf("gd on %s: nothing in %.0f s, msg [%s]\n", argv[2], limit / 1e3, e.msg);
	else { printf("gd on %s after %.0f ms: %s line %zu\n", argv[2], ms() - t0, e.buf->path, e.win->line + 1); for (double q = ms(); ms() - q < 3000; ) loop_once(20); while (e.buf->path != start) keys(&e, "\x0f"); }
	core_goto(&e, line, 0);
	double t = ms();
	keys(&e, "Oint zq = \"s\";\x1b"); lsp_flush(e.buf->lsp);
	int nd = 0, found = 0;
	while (!found && ms() - t < limit / 2) {
		loop_once(10);
		const LspDiag *d = lsp_diags(e.buf->lsp, &nd);
		for (int i = 0; i < nd; i++) if (strstr(d[i].msg, "convert")) found = 1, printf("diagnostic after %.0f ms: %s\n", ms() - t, d[i].msg);
	}
	if (!found) printf("no type-error diagnostic in %.0f s (%d diagnostics)\n", limit / 2e3, nd);
	printf("at the end the buffer is %s, line %zu\n", e.buf->path, e.win->line + 1);
	return 0;
}
