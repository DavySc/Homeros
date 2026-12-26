/* PR 328 review, finding 1, typed keys and the mouse only: a click in the
   text, CTRL-W v within 'mousetime', a second click on the same cell, now
   the new separator between two equal windows, and a drag. */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static void mouse(int what, int row, int col) { draw(); keys_input(&e, key_mouse(what, row, col), 0); draw(); }
static void show(const char *s) { printf("%-10s held %d:", s, !!e.drag); for (Win *w = e.wins; w; w = w->next) printf(" %dx%d@%d,%d", w->h, w->w, w->y, w->x); printf("\n"); fflush(stdout); }
int main(void)
{
	char path[] = "/tmp/rv3XXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha\n", 6) == 6 && !close(fd));
	CHECK(!grid_resize(&g, 24, 81) && !core_open(&e, path));
	draw();
	show("start");
	mouse(KEY_MOUSE_LEFT, 5, 40);
	mouse(KEY_MOUSE_RELEASE, 5, 40);
	keys_input(&e, 23, 0); keys_input(&e, 'v', 0);
	draw();
	show("C-w v");
	mouse(KEY_MOUSE_LEFT, 5, 40);
	show("press");
	mouse(KEY_MOUSE_DRAG, 5, 46);
	show("drag +6");
	mouse(KEY_MOUSE_DRAG, 5, 40);
	show("drag back");
	mouse(KEY_MOUSE_RELEASE, 5, 40);
	show("release");
	unlink(path);
	return 0;
}
