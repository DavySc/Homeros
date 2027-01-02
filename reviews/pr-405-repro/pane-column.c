/* review of PR 405: a window docked above or below the tool pane at the side, then something that takes room at the side */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "../src/core/core_int.h"
static Editor e;
static Grid g;
static void draw(void) { core_draw(&e, NULL, &g); }
static ToolPane left = { .how = 'H', .usual = 40 }, below = { .how = 'j' };
static int show(const char *what)
{
	int bad = 0;
	draw();
	printf("%s\n", what);
	for (Win *w = e.wins; w; w = w->next) {
		printf("    %s y=%d x=%d h=%d w=%d pane=%s\n", w == e.win ? ">" : " ", w->y, w->x, w->h, w->w, w->pane == &left ? "left" : w->pane ? "below" : "-");
		bad |= w->w < 1 || w->h < 1;
	}
	if (bad) printf("    ^^^ A WINDOW WITH NO ROOM\n");
	return bad;
}
int main(int argc, char **argv)
{
	int build = argc > 1 ? atoi(argv[1]) : 0, then = argc > 2 ? atoi(argv[2]) : 0;
	char path[] = "/tmp/rv5XXXXXX";
	int fd = mkstemp(path), nr = 0, nr2 = 0, nr3 = 0;
	CHECK(fd >= 0 && write(fd, "alpha beta\ngamma\ndelta\n", 23) == 23 && !close(fd));
	CHECK(!grid_resize(&g, 40, 120) && !core_open(&e, path));
	draw();
	CHECK(!core_pane(&e, &nr, &left, 0));           /* the explorer at the left, the cursor stays in the text */
	Win *ex = e.wins, *text = e.win;
	if (build == 0) {
		/* a results pane below the text, dragged by its name to the top of the explorer */
		CHECK(!core_pane(&e, &nr2, &below, 1));
		show("explorer, text, results below the text");
		e.carry = e.win;
		core_carry(&e, 2, 10);
		printf("  dock %c onto the explorer: %d\n", e.dock, e.onto == ex);
		core_drop(&e);
	} else if (build == 1) {
		/* a plain window (a vertical split of the text) dragged to the bottom of the explorer */
		CHECK(!core_split(&e, 1, 0));
		draw();
		e.carry = e.win;
		core_carry(&e, 36, 10);
		printf("  dock %c onto the explorer: %d\n", e.dock, e.onto == ex);
		core_drop(&e);
	} else if (build == 6 || build == 7) {
		/* no drop: a results pane opened from the explorer itself; 7: then CTRL-W x or R in it, so it is above */
		core_win_goto(&e, 't', 0);
		CHECK(!core_pane(&e, &nr2, &below, 1));
		if (build == 7) core_win_move(&e, 'R', 1);
	} else if (build == 3) {
		/* no drop, no explorer yet: the results pane sent to the left by CTRL-W H, then the explorer opens */
		core_win_goto(&e, 't', 0); core_close(&e, 0);
		CHECK(!core_pane(&e, &nr2, &below, 1));
		show("text, results below");
		core_win_move(&e, 'H', 0);
		show("CTRL-W H in the results");
		nr = 0;
	} else if (build == 4) {
		/* the results dragged to the top of the explorer, the explorer closed (F8 in it) and opened again (F8) */
		CHECK(!core_pane(&e, &nr2, &below, 1));
		e.carry = e.win;
		core_carry(&e, 2, 10);
		core_drop(&e);
		show("results dropped on the explorer's top");
		core_win_goto(&e, 'j', 1);
		printf("  in the explorer: %d\n", e.win == ex);
		core_close(&e, 0);
		show("explorer closed");
		nr = 0;
	} else if (build == 5) {
		/* no explorer: the results dragged to the left side of the text, then the explorer opens */
		core_win_goto(&e, 't', 0); core_close(&e, 0);
		CHECK(!core_pane(&e, &nr2, &below, 1));
		e.carry = e.win;
		core_carry(&e, 8, 3);
		printf("  dock %c\n", e.dock);
		core_drop(&e);
		show("results dropped on the text's left");
		nr = 0;
	} else {
		/* no drop: the explorer split by CTRL-W s */
		core_win_goto(&e, 't', 0);
		CHECK(!core_split(&e, 0, 0));
	}
	show("after it");
	core_win_goto(&e, 'w', 0);
	for (Win *w = e.wins; w; w = w->next) if (w == text) { long n = 1; for (Win *x = e.wins; x != w; x = x->next) n++; core_win_goto(&e, 'w', n); }
	int bad = 0;
	switch (then) {
	case 0: CHECK(!core_pane(&e, build >= 3 && build <= 5 ? &nr : &nr3, &left, 1)); bad = show("a second pane at the left opens"); break;
	case 1: core_win_move(&e, 'H', 0); bad = show("CTRL-W H in the text"); break;
	case 2: core_win_move(&e, 'L', 0); bad = show("CTRL-W L in the text"); break;
	case 3: CHECK(!grid_resize(&g, 40, 70)); bad = show("the frame 70 wide"); CHECK(!grid_resize(&g, 40, 120)); bad |= show("and 120 again"); break;
	case 4: core_split(&e, 1, 0); core_split(&e, 1, 0); core_split(&e, 1, 0); bad = show("three vertical splits of the text"); break;
	case 5: core_equal(&e); bad = show("CTRL-W ="); break;
	case 6: core_resize(&e, 1, 200, 1); bad = show("CTRL-W | in the text"); break;
	case 7: core_win_goto(&e, 't', 0); core_close(&e, 0); bad = show("the top left window closed"); break;
	}
	return bad;
}
