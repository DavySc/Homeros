/* PR 197 review: random keys with mouse keys mixed in, the screen drawn
   before each key as the editor does, under ASan/UBSan.  Seeds from
   MSEED0..MSEED1, MKEYS keys each; prints the seed first so a crash names it.
   MTRACE=1 prints each key code (K n), 2 also its parts; MREPLAY=1 reads key codes from stdin (MKEYS at most); MWRAP=1 sets wrap; MNODRAW=1 draws nothing between keys (keys queued before a frame). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "uni.h"
#include "grid.h"
#include "../src/keys/k.h"

static unsigned long long s;
static int nsets;
static int fset(const char *t, size_t n) { (void)t; (void)n; nsets++; return 1; }  /* 1: not stored, so no register mirrors it */
static unsigned long long H;
static void hb(const void *p, size_t n) { const unsigned char *c = p; while (n--) H = (H ^ *c++) * 1099511628211ULL; }
static void state(Editor *e, Grid *g, const char *tag)
{
	static char b[70000];
	H = 1469598103934665603ULL;
	size_t n = text_read(e->buf->text, 0, b, sizeof b);
	hb(b, n);
	size_t v[] = { e->win->line, e->win->col, e->win->top, e->win->left, e->win->skipcol, (size_t)e->mode, (size_t)VIsual_active, (size_t)VIsual_mode, VIsual_active ? (size_t)VIsual.lnum : 0, VIsual_active ? (size_t)VIsual.col : 0, VIsual_active ? (size_t)VIsual.coladd : 0, (size_t)e->dragging };
	hb(v, sizeof v);
	for (int i = 0; i < MARK_N; i++) { size_t m[] = { e->buf->mark[i].line, e->buf->mark[i].col, (size_t)e->buf->mark[i].set }; if (e->buf->mark[i].set) hb(m, sizeof m); }
	if (!grid_resize(g, e->rows, e->cols)) { core_draw(e, NULL, g); }
	printf("%s %016llx l%zu c%zu t%zu m%d v%d\n", tag, H, e->win->line, e->win->col, e->win->top, e->mode, VIsual_active);
}
static unsigned rnd(void) { s = s * 6364136223846793005ULL + 1442695040888963407ULL; return (unsigned)(s >> 33); }

int main(void)
{
	static const int keys[] = {
		'h', 'j', 'k', 'l', '0', '^', '$', 'w', 'b', 'e', 'W', 'B', 'E', 'g', 'G', 'f', 'F', 't', 'T', ';', ',',
		'|', '_', '+', '-', '(', ')', '{', '}', '[', ']', 'x', 'X', 'd', 'D', 'c', 'C', 's', 'S', 'y', 'Y',
		'p', 'P', 'J', 'u', '~', 'r', 'R', 'i', 'I', 'a', 'A', 'o', 'O', 'v', 'V', '.', '<', '>', '"',
		'\'', '`', 'm', 'z', 'H', 'M', 'L', 'n', 'p', '1', '2', '3', '_', '-', ' ', '(', '"', '\'', '<',
		KEY_ESC, KEY_ESC, KEY_ENTER, KEY_BS, KEY_TAB, KEY_CTRL_R, 22, 24, 15, 23, 20, 4, 21, 5, 25,
		KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_DEL, 0xE9, 0x3BB, 0x10D0, 0x10400, 0x2200, 0x1D4DD, 0x1E9E,
		'q', 's', 'v', 'c', 'o',
	};
	char path[64] = "/tmp/homeros-mfz-XXXXXX.txt";
	int fd = mkstemps(path, 4);
	FILE *f = fdopen(fd, "w");
	for (int i = 0; i < 70; i++) {
		if (i % 7 == 3) fputs("\n", f);
		else if (i % 7 == 5) { for (int j = 0; j < 30; j++) fprintf(f, "long%d (\xce\xbb) \t\xe4\xb8\xad ", j); fputs("\n", f); }
		else fprintf(f, "%sab (\xce\xbb" "d) \xe1\x83\x90\xf0\x90\x90\x80 \"x y\" {i%d} \xe4\xb8\xad\xe6\x96\x87 end\n", i % 3 ? "\t" : "  ", i);
	}
	fclose(f);
	long s0 = atol(getenv("MSEED0") ? getenv("MSEED0") : "1"), s1 = atol(getenv("MSEED1") ? getenv("MSEED1") : "50");
	int nk = atoi(getenv("MKEYS") ? getenv("MKEYS") : "400"), tr = getenv("MTRACE") ? atoi(getenv("MTRACE")) : 0;
	int wrap = getenv("MWRAP") != NULL;
	setvbuf(stdout, NULL, _IONBF, 0);
	for (long seed = s0; seed <= s1; seed++) {
		static Editor e;
		Grid g = { 0 };
		printf("seed %ld\n", seed);
		s = (unsigned long long)seed * 2654435761ULL + 12345;
		normal_reset(); ops_reset(); edit_reset(); motion_reset();
		if (core_open(&e, path)) abort();
		if (!getenv("MNOCLIP")) e.clip_set = fset;
		if (wrap) e.win->wrap = 1;
		int prev = 0;
		for (int i = 0; i < nk && text_len(e.buf->text) < 60000; i++) {
			int k;
			unsigned r = rnd() % 100;
			if (getenv("MREPLAY")) { if (scanf("%d", &k) != 1) break; }
			else if (r < 35) {
				static const int what[] = { KEY_MOUSE_LEFT, KEY_MOUSE_LEFT, KEY_MOUSE_DRAG, KEY_MOUSE_DRAG, KEY_MOUSE_RELEASE, KEY_WHEEL_UP, KEY_WHEEL_DOWN };
				int row = rnd() % 4 ? (int)(rnd() % (unsigned)(e.rows + 2)) : (int)(rnd() % 3 ? 0 : 4095);
				int col = rnd() % 4 ? (int)(rnd() % (unsigned)(e.cols + 2)) : (int)(rnd() % 3 ? 0 : 4095);
				int w = what[rnd() % 7];
				if (rnd() % 3 == 0 && prev >= KEY_MOUSE) row = mouse_row(prev), col = mouse_col(prev);
				k = key_mouse(w, row, col);
			} else k = keys[rnd() % (sizeof keys / sizeof *keys)];
			if (!getenv("MREPLAY")) {
			if (k >= '0' && k <= '9' && prev >= '0' && prev <= '9') continue;
			if (k == 'q' && rnd() % 4) continue;
			}
			prev = k;
			if (tr) printf("K %d\n", k);
			if (tr > 1) { if (k >= KEY_MOUSE) printf("  key_mouse(%d,%d,%d) mode %d\n", mouse_what(k) - KEY_MOUSE_LEFT, mouse_row(k), mouse_col(k), e.mode); else printf("  %d\n", k); }
			if (!getenv("MNODRAW") && !grid_resize(&g, e.rows, e.cols)) core_draw(&e, NULL, &g);
			keys_feed(&e, k, 0);
			size_t len, nl = core_lines(&e);
			const unsigned char *t = core_line(&e, e.win->line, &len);
			if (tr > 1) printf("    -> line %zu col %zu len %zu mode %d visual %d top %zu lines %zu\n", e.win->line, e.win->col, len, e.mode, VIsual_active, e.win->top, nl);
			if (!nl || e.win->line >= nl || e.win->col > len) { printf("cursor off the text\n"); abort(); }
			size_t p = 0;
			while (p < e.win->col) p += uni_len(t, len, p);
			if (p != e.win->col) { printf("cursor inside a character\n"); abort(); }
			state(&e, &g, "k");
		}
		for (int i = 0; i < 4; i++) keys_feed(&e, KEY_ESC, 0);
		if (reg_recording) keys_feed(&e, 'q', 0);
		if (e.mode != MODE_NORMAL || VIsual_active || e.ks.pending) { printf("not back in Normal mode\n"); abort(); }
		{ static const char *tail[] = { "gv", "\033.", "u", "\"0p", "\"1p", "\"-p", "\"\"p", "\"ap", "gi\033", "`[", "`]", "`<", "`>", "\022", "\017" };
		  for (size_t i = 0; i < sizeof tail / sizeof *tail; i++) { for (const char *c = tail[i]; *c; c++) keys_feed(&e, *c == 27 ? KEY_ESC : (unsigned char)*c, 0); state(&e, &g, tail[i][0] == 27 ? "dot" : tail[i][0] < 32 ? "ctl" : tail[i]); } }
		for (int i = 0; i < 4; i++) keys_feed(&e, KEY_ESC, 0);
		grid_free(&g);
		core_free(&e);
	}
	unlink(path);
	printf("test_zz_clipfx: done, %d sets\n", nsets);
	return 0;
}
