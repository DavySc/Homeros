/* an outside writer between file_save's stat and its exchange: before the
   first renameat2(RENAME_EXCHANGE) the target is written over (longer), so
   the save answers SAVE_KEPT */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
int renameat2(int a, const char *from, int b, const char *to, unsigned flags)
{
	static int (*real)(int, const char *, int, const char *, unsigned);
	if (!real) real = dlsym(RTLD_NEXT, "renameat2");
	if (flags == 2 /* RENAME_EXCHANGE */) {
		FILE *f = fopen(to, "a");
		if (f) { fputs("9 /another/editor\n", f); fclose(f); }
	}
	return real(a, from, b, to, flags);
}
