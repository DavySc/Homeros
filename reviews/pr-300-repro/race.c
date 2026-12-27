/* LD_PRELOAD: once the file $RACEGO exists, $RACEFILE is deleted just
   before the editor opens it: another program's delete landing between
   settle()'s file_id (stat) and buf_reload's file_load (open) */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void go(const char *path)
{
	const char *f = getenv("RACEFILE"), *g = getenv("RACEGO");
	if (f && g && !strcmp(path, f) && !access(g, F_OK)) unlink(f);
}
int open(const char *path, int fl, ...)
{
	static int (*real)(const char *, int, ...);
	if (!real) real = dlsym(RTLD_NEXT, "open");
	va_list ap; va_start(ap, fl); int m = va_arg(ap, int); va_end(ap);
	go(path);
	return real(path, fl, m);
}
int open64(const char *path, int fl, ...)
{
	va_list ap; va_start(ap, fl); int m = va_arg(ap, int); va_end(ap);
	return open(path, fl, m);
}
int __open_2(const char *path, int fl) { return open(path, fl, 0); }
int __open64_2(const char *path, int fl) { return open(path, fl, 0); }
