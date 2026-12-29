/* LD_PRELOAD: readdir gives a folder's entries in the reverse of the file
   system's order, so a test that leans on that order shows it.
   gcc -shared -fPIC -o rev.so rev.c -ldl */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <stdlib.h>

static DIR *of;
static struct dirent *e;
static int n;

struct dirent *readdir(DIR *d)
{
	static struct dirent *(*real)(DIR *);
	if (!real) real = (struct dirent *(*)(DIR *))dlsym(RTLD_NEXT, "readdir");
	if (d != of) {
		struct dirent *x;
		of = d; n = 0;
		while ((x = real(d))) {
			e = realloc(e, (size_t)(n + 1) * sizeof *e);
			e[n++] = *x;
		}
	}
	if (n) return &e[--n];
	of = NULL;
	return NULL;
}
