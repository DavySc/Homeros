/* Reading a file whole: src/file/load.c; opening it (file.c) is outside. */
#define _GNU_SOURCE   /* PATH_MAX */
#include "file/load.c"

/* The program the theorem about the machine code speaks of: it is told what to load, loads it, and says
   what it got.  `told` and `given` are the world; `sys` and `err` are the system's memory and errno's. */
void told(const char **path);
void given(int r, const char *data, size_t n, const FileId *id);
long sys;
int err;

int main(void)
{
	const char *path; char *data; size_t n; FileId id;
	told(&path);
	int r = file_load(path, &data, &n, &id);
	given(r, data, n, &id);
	return 0;
}
