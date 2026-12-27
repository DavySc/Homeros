/* Review of PR 291: how long unwind_module takes on a program, and how much it keeps */
#include "../Homeros/src/debug/engine/unwind.h"
#include <stdio.h>
#include <time.h>
int main(int argc, char **argv)
{
	TargetEvent e;
	UnwindModule m;
	Target *t = target_open(argv[argc - 1], 0, &e);
	if (!t) return 1;
	struct timespec a, b;
	clock_gettime(CLOCK_MONOTONIC, &a);
	bool ok = unwind_module(target_read, t, e.addr, &m);
	clock_gettime(CLOCK_MONOTONIC, &b);
	printf("%s: read %d, %u FDEs, .eh_frame copy %llu bytes, table %llu bytes, %.1f ms\n", argv[argc - 1], ok, m.count, (unsigned long long)m.eh_n, 12ull * (m.eh_n / 16), ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e6);
	target_close(t);
	return 0;
}
