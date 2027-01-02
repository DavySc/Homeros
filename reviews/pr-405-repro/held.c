/* review of PR 405, finding 2: d, a click on a window's name, then a drag in text moves the window */
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"
static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static void mouse(int what, int row, int col) { draw(); keys_input(&e, key_mouse(what, row, col), 0); draw(); }
static void show(const char *what)
{
	printf("%-46s", what);
	for (Win *w = e.wins; w; w = w->next) printf(" [%s y=%d x=%d h=%d w=%d]", w == e.win ? "cur" : "   ", w->y, w->x, w->h, w->w);
	printf(" held=%d visual=%d\n", e.carry != NULL, e.ks.visual);
}
int main(void)
{
	char path[] = "/tmp/rv4XXXXXX";
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "alpha beta\ngamma\ndelta\n", 23) == 23 && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path) && !core_split(&e, 1, 0));
	draw();
	show("two windows side by side");
	keys_input(&e, 'd', 0);
	mouse(KEY_MOUSE_LEFT, 48, 3);
	mouse(KEY_MOUSE_RELEASE, 48, 3);
	show("d, then a click on the left window's name");
	printf("the name is still lit as held: %d\n", g.c[48 * 180 + 30].face == FACE_STATUS_LINE_HELD);
	mouse(KEY_MOUSE_LEFT, 1, 100);
	mouse(KEY_MOUSE_DRAG, 1, 108);
	mouse(KEY_MOUSE_DRAG, 2, 108);
	mouse(KEY_MOUSE_RELEASE, 2, 108);
	show("a drag over text in the right window");
	return 0;
}
