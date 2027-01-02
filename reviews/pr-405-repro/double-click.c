/* review of PR 405, second pass: a double click on a window's name against one beside the name; a lost release */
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
int main(void)
{
	char path[] = "/tmp/rv6XXXXXX", text[400] = "";
	for (int i = 0; i < 60; i++) strcat(text, "line\n");
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, text, strlen(text)) == (ssize_t)strlen(text) && !close(fd));
	CHECK(!grid_resize(&g, 50, 180) && !core_open(&e, path));
	for (int on = 0; on < 2; on++) {
		CHECK(!core_only(&e) && !core_split(&e, 0, 0));
		core_win_goto(&e, 't', 0);
		core_goto(&e, 3, 0);
		draw();
		Win *up = e.wins;
		int r = up->y + up->h, c = on ? up->name + 1 : 100;
		printf("%s: attr there %d, ", on ? "on the name" : "beside the name", g.c[r * 180 + c].attr == ATTR_NAME);
		mouse(KEY_MOUSE_LEFT, r, c); mouse(KEY_MOUSE_RELEASE, r, c);
		mouse(KEY_MOUSE_LEFT, r, c);
		printf("after the second press: zoom=%d held=%d line=%zu; ", e.layout->zoom != 0, e.carry != NULL, e.win->line);
		mouse(KEY_MOUSE_RELEASE, r, c);
		printf("after its release: zoom=%d current=%s line=%zu col=%zu visual=%d held=%d\n", e.layout->zoom != 0, e.win == up ? "upper" : "lower", e.win->line, e.win->col, e.ks.visual, e.carry != NULL);
		if (e.layout->zoom) core_zoom(&e);
		keys_input(&e, KEY_ESC, 0);
	}
	/* a press on a name, no release, a press and drag in the other window's text */
	CHECK(!core_only(&e) && !core_split(&e, 1, 0));
	draw();
	Win *a = e.wins;
	mouse(KEY_MOUSE_LEFT, 48, a->name + 1);
	printf("lost release: held=%d; ", e.carry == a);
	mouse(KEY_MOUSE_LEFT, 1, 100); mouse(KEY_MOUSE_DRAG, 1, 103); mouse(KEY_MOUSE_DRAG, 2, 103); mouse(KEY_MOUSE_RELEASE, 2, 103);
	printf("after a drag in text: first window %s, w=%d, visual=%d held=%d\n", e.wins == a ? "as before" : "moved", a->w, e.ks.visual, e.carry != NULL);
	return 0;
}
