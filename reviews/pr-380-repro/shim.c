/* inotify_add_watch fails with ENOSPC (the watch limit) for paths holding $SHIM_FAIL;
   for paths holding $SHIM_MUTE it succeeds and never reports */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
int inotify_add_watch(int fd, const char *path, uint32_t mask)
{
	static int (*real)(int, const char *, uint32_t);
	const char *f = getenv("SHIM_FAIL");
	if (!real) real = dlsym(RTLD_NEXT, "inotify_add_watch");
	if (f && strstr(path, f)) { errno = ENOSPC; return -1; }
	/* a file system that tells of nothing (a network mount): the watch is made, on an empty directory */
	if ((f = getenv("SHIM_MUTE")) && strstr(path, f)) return real(fd, "/tmp/shim-mute", mask);
	return real(fd, path, mask);
}
