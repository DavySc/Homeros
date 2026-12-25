/* LD_PRELOAD: poll fails with ENOMEM once the file $FAILPOLL exists */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <unistd.h>
int poll(struct pollfd *f, nfds_t n, int t)
{
	static int (*real)(struct pollfd *, nfds_t, int);
	if (!real) real = dlsym(RTLD_NEXT, "poll");
	const char *p = getenv("FAILPOLL");
	if (p && !access(p, F_OK)) { errno = ENOMEM; return -1; }
	return real(f, n, t);
}
int __poll_chk(struct pollfd *f, nfds_t n, int t, size_t len) { (void)len; return poll(f, n, t); }
