/* review of PR 388: a double click zooms; the button still down, the pointer moves */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"
static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static void mouse(int what, int row, int col) { draw(); keys_input(&e, key_mouse(what, row, col), 0); draw(); }
int main(void)
{
	char path[] = "/tmp/rv2XXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha beta\ngamma\ndelta\n", 23) == 23 && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));
	CHECK(!core_split(&e, 0, 0) && !core_win_goto(&e, 't', 1));
	draw();
	Win *top = e.win, *bot = e.wins->next == top ? e.wins : e.wins->next;
	int sr = top->y + top->h, h0 = top->h, h1 = bot->h;
	mouse(KEY_MOUSE_LEFT, sr, 30); mouse(KEY_MOUSE_RELEASE, sr, 30); mouse(KEY_MOUSE_LEFT, sr, 30);
	printf("after the double click: zoom %d, a line held %d\n", e.layout->zoom != 0, e.drag != NULL);
	mouse(KEY_MOUSE_DRAG, sr + 6, 30);
	mouse(KEY_MOUSE_RELEASE, sr + 6, 30);
	printf("after a drag of 6 rows: zoom %d, visual %d\n", e.layout->zoom != 0, e.ks.visual);
	if (e.layout->zoom) core_zoom(&e);
	printf("heights before %d %d, after %d %d\n", h0, h1, top->h, bot->h);
	unlink(path);
	return 0;
}
