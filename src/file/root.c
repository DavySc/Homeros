/* The project root, both systems. */
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include "file.h"

/* the last separator in s: '/', on Windows '\\' too */
static char *last_sep(char *s)
{
	char *r = NULL;
	for (; *s; s++)
#ifdef _WIN32
		if (*s == '\\') r = s; else
#endif
		if (*s == '/') r = s;
	return r;
}

int file_root(const char *file, const char *const *marks, char *out)
{
	char d[PATH_MAX], p[PATH_MAX + 64];
	FileId id;
	snprintf(d, sizeof d, "%s", file);
	*out = 0;
	for (char *s; (s = last_sep(d)) && s != d; ) {
		*s = 0;
		if (!*out) strcpy(out, d);
		for (const char *const *m = marks; *m; m++)
			if (snprintf(p, sizeof p, "%s/%s", d, *m) < (int)sizeof p && !file_id(p, &id) && id.exists) {
				strcpy(out, d);
				return 0;
			}
	}
	return -1;
}
