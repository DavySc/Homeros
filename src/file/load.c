/* Files read whole, both systems: into memory, or straight into a text; and
   the files kept beside a file in the state directory. */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "file.h"
#include "state.h"

size_t file_read(int fd, char *b, size_t n)
{
	long long r;
	/* Windows counts in an unsigned int */
	do r = read(fd, b, n < 1u << 30 ? n : 1u << 30); while (r < 0 && errno == EINTR);
	return (size_t)r;
}

int file_write_all(int fd, const char *b, size_t n)
{
	for (size_t i = 0; i < n;) {
		long long w = write(fd, b + i, n - i < 1u << 30 ? n - i : 1u << 30);
		if (w < 0 && errno != EINTR) return -1;
		if (w > 0) i += (size_t)w;
	}
	return 0;
}

int file_load(const char *path, char **data, size_t *n, FileId *id)
{
	*data = NULL; *n = 0;
	int fd = file_open(path, id);
	if (fd < 0) return errno == ENOENT ? 0 : -1;
	size_t cap = (size_t)id->size + 1, len = 0, k;
	char *b = malloc(cap);
	while (b && (k = file_read(fd, b + len, cap - len)) && k != (size_t)-1)   /* to EOF: the size may have changed */
		if ((len += k) == cap) { char *nb = realloc(b, cap *= 2); if (!nb) free(b); b = nb; }
	if (b && k) { free(b); b = NULL; }
	close(fd);
	if (!b) { memset(id, 0, sizeof *id); return -1; }
	*data = b; *n = len;
	return 0;
}

/* fd's bytes into the empty t, a block at a time, and *dos as file_eol()
   would say of them all (-1: no LF); again: it is unix, every byte stays.
   0 ok, -1 error, 1 a LF with no CR came after CRs were dropped. */
static int blocks(int fd, Text *t, int again, int *dos, size_t *n)
{
	char b[1 << 16];
	size_t held = 0, k;
	int end;
	*n = 0;
	*dos = again ? 0 : -1;
	do {
		if ((k = file_read(fd, b + held, sizeof b - held)) == (size_t)-1) return -1;
		*n += k;
		end = !k;
		k += held;
		/* a CR that ends the block waits for the byte after it */
		held = *dos && !end && b[k - 1] == '\r';
		k -= held;
		if (*dos && memchr(b, '\n', k)) {
			if (file_eol(b, &k)) *dos = 1;
			else if (*dos == 1) return 1;
			else *dos = 0;
		}
		if (text_insert(t, text_len(t), b, k)) return -1;
		b[0] = '\r';   /* the one held */
	} while (!end);
	return 0;
}

Text *file_text(const char *path, int *dos, size_t *n, FileId *id)
{
	Text *t = NULL;
	int fd = file_open(path, id);
	*dos = -1, *n = 0;
	if (fd < 0) t = errno == ENOENT ? text_new("", 0) : NULL;
	else {
		for (int r = 1, again = 0; r > 0; again = 1) {
			t = text_new("", 0);
			lseek(fd, 0, SEEK_SET);   /* a regular file (file_open), so it cannot fail */
			r = t ? blocks(fd, t, again, dos, n) : -1;
			if (r) text_free(t), t = NULL;
		}
		close(fd);
	}
	if (!t) memset(id, 0, sizeof *id);
	if (*dos < 0) *dos = file_eol(NULL, &(size_t){ 0 });   /* no LF: the system's own */
	return t;
}

int file_keep(const char *kind, const char *path, const char *p, size_t n)
{
	char abs[PATH_MAX], name[PATH_MAX];
	int fd = file_real(path, abs) ? -1 : state_open(kind, abs, name, sizeof name, O_WRONLY | O_CREAT);
	if (fd < 0) return -1;
	int r = ftruncate(fd, 0) || file_write_all(fd, p, n) ? -1 : 0;
	close(fd);
	return r;
}

int file_kept(const char *kind, const char *path, char **data, size_t *n)
{
	char abs[PATH_MAX], name[PATH_MAX];
	FileId id;
	*data = NULL;
	return file_real(path, abs) || state_name(kind, abs, name, sizeof name) ? -1 : file_load(name, data, n, &id);
}
