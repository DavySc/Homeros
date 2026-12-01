/* PR 197 review: with several windows (random CTRL-W s, v, x, r, R, K, J, H, L, c),
   a click in a window's text makes that window current. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "grid.h"
#include "../src/keys/k.h"

static unsigned long long s;
static unsigned rnd(void) { s = s * 6364136223846793005ULL + 1442695040888963407ULL; return (unsigned)(s >> 33); }

int main(void)
{
	char path[] = "/tmp/homeros-wins-XXXXXX";
	int fd = mkstemp(path), bad = 0, n = 0;
	for (int i = 0; i < 200; i++) if (write(fd, "some text on a line that is long enough to click in\n", 52) < 0) return 2;
	close(fd);
	setvbuf(stdout, NULL, _IONBF, 0);
	for (long seed = 1; seed <= 200; seed++) {
		static Editor e;
		Grid g = { 0 };
		s = (unsigned long long)seed * 2654435761ULL + 99;
		normal_reset(); ops_reset(); edit_reset(); motion_reset();
		if (core_open(&e, path)) return 2;
		char did[64]; int nd = 0;
		for (int i = 0, m = 1 + (int)(rnd() % 6); i < m; i++) {
			static const char w[] = "svsvxrRKJHLc";
			int c = w[rnd() % (sizeof w - 1)];
			did[nd++] = (char)c;
			keys_feed(&e, 23, 0); keys_feed(&e, c, 0);
		}
		did[nd] = 0;
		for (int i = 0; i < 20; i++) {
			int row = (int)(rnd() % (unsigned)e.rows), col = (int)(rnd() % (unsigned)e.cols);
			if (!grid_resize(&g, e.rows, e.cols)) core_draw(&e, NULL, &g);
			Win *hit = NULL;
			for (Win *w = e.wins; w; w = w->next)
				if (row >= w->y && row < w->y + w->h && col >= w->x && col < w->x + w->w) hit = w;
			if (!hit) continue;   /* a status line, a separator, the command line */
			keys_feed(&e, key_mouse(KEY_MOUSE_LEFT, row, col), 0);
			keys_feed(&e, key_mouse(KEY_MOUSE_RELEASE, row, col), 0);
			n++;
			if (e.win != hit) { bad++; if (bad <= 5) printf("seed %ld CTRL-W %s: click %d,%d is in the window at %d,%d %dx%d, current is the one at %d,%d %dx%d\n", seed, did, row, col, hit->y, hit->x, hit->h, hit->w, e.win->y, e.win->x, e.win->h, e.win->w); }
			keys_feed(&e, KEY_ESC, 0);
		}
		grid_free(&g);
		core_free(&e);
	}
	unlink(path);
	printf("test_zz_wins: %d clicks, %d entered another window than the one under the mouse\n", n, bad);
	return bad != 0;
}
