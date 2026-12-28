/* review probe for PR 365: a line taller than the window, the cursor past its end, cut back by Backspaces in one frame */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "../src/core/core_int.h"
static Editor e; static Grid g; static char file[64];
static void frame(void) { core_update(&e); core_draw(&e, NULL, &g); }
int main(void)
{
	char t[4096];
	int bad = 0, n = 0;
	static const int offs[] = { 0, 1, 2, -1, -2 };
	for (int rows = 4; rows <= 7; rows++) for (int k = 0; k <= 4; k++) for (int d = 0; d < 5; d++) for (int j = 1; j <= rows + k; j++) for (int o = 0; o < 5; o++) for (int below = 0; below < 2; below++) {
		strcpy(file, "/tmp/rev365XXXXXX.txt");
		int fd = mkstemps(file, 4);
		CHECK(fd >= 0 && !close(fd));
		CHECK(!core_open(&e, file) && !grid_resize(&g, rows, 20));
		layout_resize(&e, rows, 20);
		core_set_wrap(&e, 1);
		frame();
		int h = e.win->h, w1 = e.win->w - win_numw(e.win), len = w1 * (h + k) + offs[d], now = j * w1 + offs[o];
		if (now >= len || now < 2) { core_free(&e); grid_free(&g); unlink(file); continue; }
		for (int i = 0; i < len; i++) t[i] = i < now - 1 ? (char)('a' + i % 26) : i == now - 1 ? ' ' : 'z';   /* CTRL-W cuts the z's */
		strcpy(t + len, below ? "\nsecond\n" : "\n");
		CHECK(!core_edit(&e, 0, 0, t, strlen(t)));
		frame();
		keys_feed(&e, 'A', 0); frame(); frame();
		size_t s0 = e.win->skipcol;
		keys_feed(&e, 23, 0);
		CHECK(e.win->col == (size_t)now);
		int crow = now / w1;              /* the cursor's row in the line, unskipped */
		int want_skip = crow - (h - 1) > 0 ? crow - (h - 1) : 0;
		int ok = 1; size_t s1 = 0; int r1 = 0;
		for (int f = 0; f < 3; f++) {
			frame();
			if (!f) { s1 = e.win->skipcol; r1 = g.crow; }
			int skip = (int)(e.win->skipcol / (size_t)w1);
			if (g.crow != e.win->y + crow - skip || g.ccol != win_numw(e.win) + now % w1 || e.win->skipcol != s1 || g.crow != r1) ok = 0;
		}
		n++;
		if (!ok || (int)(s1 / (size_t)w1) != want_skip) {
			bad++;
			if (bad <= 30) printf("%s h=%d before=%d after=%d below=%d: skipped %zu rows before, %zu after (least %d); cursor row %d drawn at %d, col %d\n", ok ? "MORE SKIPPED" : "WRONG", h, len, now, below, s0 / (size_t)w1, s1 / (size_t)w1, want_skip, crow, g.crow - e.win->y, g.ccol);
		}
		keys_feed(&e, KEY_ESC, 0); frame();
		core_free(&e); grid_free(&g); unlink(file);
	}
	printf("test_rev365: %d states, %d odd\n", n, bad);
	return 0;
}
