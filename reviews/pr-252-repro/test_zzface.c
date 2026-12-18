/* review of PR 252: the cost of a Run file's faces callback per call */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <time.h>
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "text.h"
static Editor e;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
int main(int argc, char **argv)
{
	char dir[] = "/tmp/zzfaceXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	const char *name = argc > 1 ? argv[1] : "ok.rkt";
	FILE *f = fopen(name, "w");
	CHECK(f && fputs(strstr(name, ".rkt") ? "#lang racket\n(define x 5)\n" : "a←1+2\n", f) >= 0 && !fclose(f));
	CHECK(!core_open(&e, name));
	keys_input(&e, KEY_F5, 0);
	for (int i = 0; i < 300; i++) loop_once(10);
	Buf *b = e.buf;
	CHECK(b->faces);
	unsigned char fc[8];
	double t0 = now();
	for (int i = 0; i < 2000000; i++) b->faces(b, 0, 6, fc);
	printf("%s: %.1f ns a call\n", name, (now() - t0) / 2e6 * 1e9);
	return 0;
}
