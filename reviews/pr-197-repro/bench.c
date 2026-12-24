/* PR 197 review: the cost of Insert mode's core_update() per key (insert_check()).
   Types N characters (a line break every 60) through keys_feed, as typed keys
   (pending 0), and prints the CPU time. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "core.h"
#include "src/keys/k.h"
int main(int argc, char **argv)
{
	static Editor e;
	char path[] = "/tmp/homeros-bench-XXXXXX";
	int fd = mkstemp(path), n = argc > 1 ? atoi(argv[1]) : 300000;
	close(fd);
	if (core_open(&e, path)) return 2;
	struct timespec a, b;
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a);
	keys_feed(&e, 'i', 0);
	for (int i = 0; i < n; i++) keys_feed(&e, i % 60 == 59 ? KEY_ENTER : 'a' + i % 26, 0);
	keys_feed(&e, KEY_ESC, 0);
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b);
	printf("%.1f\n", (double)(b.tv_sec - a.tv_sec) * 1e3 + (double)(b.tv_nsec - a.tv_nsec) / 1e6);
	unlink(path);
	return 0;
}
