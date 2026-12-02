/* asks for argv[2..] as a frame does until settled (no change for QUIET ms after the last core_changed) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "core.h"
#include "image.h"
#include "loop.h"
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}
int main(int argc, char **argv)
{
	const char *dir = argv[1], *head = getenv("HEAD") ? getenv("HEAD") : "";
	int n = argc - 2, quiet = getenv("QUIET") ? atoi(getenv("QUIET")) : 1500;
	if (getenv("STALE")) { char f[4096]; snprintf(f, sizeof f, "mkdir -p %s; echo stale > %s/ltximg-%ld-%s.svg", dir, dir, (long)getpid(), getenv("STALE")); if (system(f)) return 2; }
	double t0 = now(), last = t0; int changes = 0, got = 0;
	const char *s[512] = {0};
	for (;;) {
		got = 0;
		for (int i = 0; i < n; i++) { const char *x = image_latex(argv[i + 2], strlen(argv[i + 2]), head, 0xcdd6f4, dir); if (x && !s[i]) { s[i] = strdup(x); } got += s[i] != NULL; }
		if (got == n || now() - last > quiet) break;
		core_changed = 0; loop_once(50);
		if (core_changed) { changes++; last = now(); }
	}
	printf("%d of %d drawn, %d batches done, %.0f ms to the last change\n", got, n, changes, last - t0);
	for (int i = 0; i < n; i++) printf("  %-50.50s %s\n", argv[i + 2], s[i] ? strrchr(s[i], '/') + 1 : "-");
	char c[4096]; snprintf(c, sizeof c, "ls %s | grep -v '^ltximg-[0-9a-f]\\{16\\}\\.svg$' | sed 's/^/  left: /'", dir); if (system(c)) return 2;
	return 0;
}
