/* PR 210 second pass: the wait's timeout after EINTR can go negative (poll then waits
   for ever).  LD_PRELOAD shim: the first poll is cut by a "signal"; the clock then
   reads 0.5 ms before the deadline at the loop's `loop_now() < end` and 2 ms after it
   when the timeout is worked out, as a process descheduled for 2.5 ms between the two.
   Build and run: forever.sh TREE */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <time.h>

static long long last, base;
static int polls, after;

int clock_gettime(clockid_t id, struct timespec *t)
{
	static int (*real)(clockid_t, struct timespec *);
	if (!real) real = (int (*)(clockid_t, struct timespec *))dlsym(RTLD_NEXT, "clock_gettime");
	int r = real(id, t);
	if (id != CLOCK_MONOTONIC) return r;
	if (polls == 1 && after < 2) {
		long long v = base + 1000000000LL + (after++ ? 2000000 : -500000);
		t->tv_sec = v / 1000000000, t->tv_nsec = v % 1000000000;
	}
	last = t->tv_sec * 1000000000LL + t->tv_nsec;
	return r;
}

int poll(struct pollfd *p, nfds_t n, int ms)
{
	(void)p, (void)n;
	fprintf(stderr, "poll #%d: timeout %d ms%s\n", ++polls, ms, ms < 0 ? "  <- negative: poll(2) waits for ever" : "");
	if (polls == 1) { base = last; errno = EINTR; return -1; }
	return 0;
}
