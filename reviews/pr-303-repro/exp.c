/* Review of PR 303: what the line memo's draw and the check's full draw
   show when 'redrawtime' runs out, with the clock stepped by counted
   readings (no machine load needed).  exp J1 [J2]: the clock jumps 3 s at
   its J1-th reading of the frame under test (and again at the J2-th);
   then a frame follows with no key and no jump.  Prints which of the
   window's rows have a lit match, and the clock readings of each frame. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
#include "core.h"
#include "keys.h"
#include "../src/core/core_int.h"

static Editor e;
static Grid g;
static int j1, j2, reads;
static long long ahead;
int clock_gettime(clockid_t c, struct timespec *ts)
{
	long r = syscall(SYS_clock_gettime, c, ts);
	reads++;
	if (reads == j1 || reads == j2) ahead += 3;
	ts->tv_sec += ahead;
	return (int)r;
}

static void frame(const char *what)
{
	reads = 0;
	core_update(&e);
	core_draw(&e, NULL, &g);
	printf("%-28s clock read %3d times, rows lit:", what, reads);
	for (int r = 0; r < 5; r++) {
		int lit = 0;
		for (int c = 0; c < 20; c++) lit |= g.c[(e.win->y + r) * g.cols + e.win->x + win_numw(e.win) + c].bg == FACE_SEARCH;
		printf(" %d", lit);
	}
	printf("\n");
	fflush(stdout);
}

int main(int argc, char **argv)
{
	char file[] = "/tmp/pr303XXXXXX.txt";
	const char *text = argc > 3 ? argv[3] : "aaaaaaaaaaaaaaab\naaaaaaaaaaaaaaab\naaaaaaaaaaaaaaab\nb\nx\n";
	int fd = mkstemps(file, 4);
	if (fd < 0 || write(fd, text, strlen(text)) < 0 || close(fd)) return 2;
	if (core_open(&e, file) || grid_resize(&g, 10, 40)) return 2;
	layout_resize(&e, 10, 40);
	for (const char *s = "G/\\(a*\\)*c\\|b\n"; *s; s++) keys_feed(&e, *s == '\n' ? KEY_ENTER : (unsigned char)*s, s[1] != 0);
	frame("search set:");
	j1 = argc > 1 ? atoi(argv[1]) : 0, j2 = argc > 2 ? atoi(argv[2]) : 0;
	frame("frame with the jump:");
	j1 = j2 = 0;
	frame("next frame, nothing changed:");
	frame("and another:");
	unlink(file);
	return 0;
}
