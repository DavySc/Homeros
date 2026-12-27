/* PR 328 review: a double click on a separator whose windows are already
   equal, after the layout changed since the first click's press. */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"
static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static void mouse(int what, int row, int col) { draw(); keys_input(&e, key_mouse(what, row, col), 0); draw(); }
static void show(const char *s) { printf("%s: drag %p:", s, (void *)e.drag); for (Win *w = e.wins; w; w = w->next) printf(" %dx%d@%d,%d", w->h, w->w, w->y, w->x); printf("\n"); fflush(stdout); }
int main(int argc, char **argv)
{
	char path[] = "/tmp/rv1XXXXXX";
	int fd = mkstemp(path), how = argc > 1 ? argv[1][0] : 'a';
	CHECK(fd >= 0 && write(fd, "alpha\n", 6) == 6 && !close(fd));
	CHECK(!grid_resize(&g, 24, 80) && !core_open(&e, path));
	CHECK(!core_split(&e, 1, 0));
	if (how == 'c') CHECK(!core_win_goto(&e, 'l', 1) && !core_split(&e, 0, 0) && !core_win_goto(&e, 't', 1));
	draw();
	int c = e.wins->w;
	show("start");
	/* a double click first, so the windows are equal as win_equal() leaves them */
	mouse(KEY_MOUSE_LEFT, 5, c); mouse(KEY_MOUSE_RELEASE, 5, c); mouse(KEY_MOUSE_LEFT, 5, c); mouse(KEY_MOUSE_RELEASE, 5, c);
	c = e.wins->w;
	show("equal");
	usleep(600000);   /* past 'mousetime' */
	mouse(KEY_MOUSE_LEFT, 5, c);
	mouse(KEY_MOUSE_RELEASE, 5, c);
	show("click 1");
	if (how == 'a') { keys_input(&e, 23, 0); keys_input(&e, 's', 0); }      /* C-w s typed between the clicks */
	if (how == 'b') CHECK(!core_split(&e, 0, 0));                          /* a split from the loop (results) */
	/* the lower right window split in two side by side: no width along the line changes */
	if (how == 'c') CHECK(!core_win_goto(&e, 'b', 1) && !core_split(&e, 1, 0));
	show("split");
	mouse(KEY_MOUSE_LEFT, 5, c);
	show("press 2");
	mouse(KEY_MOUSE_DRAG, 5, c + 6);
	show("drag +6");
	mouse(KEY_MOUSE_DRAG, 5, c);
	show("drag back");
	mouse(KEY_MOUSE_RELEASE, 5, c);
	show("release");
	unlink(path);
	return 0;
}
