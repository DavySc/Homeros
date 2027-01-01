/* Saving: src/file/eol.c and src/file/file.c as one unit; the names (state.c) are outside it. */
#define _GNU_SOURCE
#include "file/eol.c"
#include "file/file.c"

/* The program the theorem about the machine code speaks of: it is told once what to save, saves it, and
   ends with the answer.  `told` is the world; `sys` and `err` are the system's memory and errno's. */
void told(const char **path, const Text **t, size_t *n, int *dos, FileId **id, int *force, char **kept, size_t *keptsz);
long sys;
int err;

int main(void)
{
	const char *path; const Text *t; size_t n, keptsz; int dos, force; FileId *id; char *kept;
	told(&path, &t, &n, &dos, &id, &force, &kept, &keptsz);
	return file_save(path, t, n, dos, id, force, kept, keptsz);
}
