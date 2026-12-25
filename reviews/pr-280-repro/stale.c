/* Review of PR 280, finding 1: V over an empty line, $, then CTRL-V.  Prints
   the background face of the cell after the number column (4 wide here) on the empty line after each frame
   (FACE_VISUAL while V shows it; 0 once the block, with $, leaves the
   empty middle line alone).  Built without the sanitizers, so without the
   full-draw check: what the editor shows. */
#include <stdio.h>
#include <string.h>
#include "core.h"
#include "grid.h"
#include "grid.h"

int main(int argc, char **argv)
{
	static Editor e;
	static Grid g;
	if (argc < 2 || core_open(&e, argv[1]) || grid_resize(&g, 12, 40)) return 2;
	const int k[] = { 'V', 'j', 'j', '$', 22 };
	for (size_t i = 0; i < sizeof k / sizeof *k; i++) {
		keys_feed(&e, k[i], 0);
		core_update(&e);
		core_draw(&e, NULL, &g);
		printf("%d ", g.c[1 * g.cols + 4].bg);
	}
	printf("(FACE_VISUAL is %d)\n", FACE_VISUAL);
	return 0;
}
