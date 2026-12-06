/* Line ends, both systems: Neovim's 'fileformat' for unix and dos (the
   default 'fileformats' never gives mac). */
#include <string.h>
#include "file.h"
#include "state.h"

#ifdef _WIN32
enum { FIRST = 1 };   /* 'fileformats' "dos,unix" */
#else
enum { FIRST = 0 };   /* "unix,dos" */
#endif

/* readfile() takes dos from the first LF that follows a CR and goes back to
   unix at any LF that does not; so dos means every LF follows a CR. */
int file_eol(char *data, size_t *n)
{
	/* LF to LF with memchr, and unix at the first that has no CR, which in
	   a unix file is the first: a byte at a time this was 60 ms of a
	   100 MB file's 175 ms open (measured, callgrind and 3 runs) */
	const char *e = data + *n, *p = *n ? memchr(data, '\n', *n) : NULL;   /* an empty file's data may be NULL */
	if (!p) return FIRST;
	for (; p; p = memchr(p + 1, '\n', (size_t)(e - p - 1)))
		if (p == data || p[-1] != '\r') return 0;
	*n = file_crlf(data, *n);
	return 1;
}

/* only a CR right before a LF goes: a lone CR stays in the line, as in
   Neovim */
size_t file_crlf(char *data, size_t n)
{
	size_t j = 0;
	for (size_t i = 0; i < n; i++)
		if (!(data[i] == '\r' && i + 1 < n && data[i + 1] == '\n')) data[j++] = data[i];
	return j;
}

size_t file_text_read(const Text *t, size_t *pos, size_t n, int dos, char *b, size_t cap)
{
	size_t want = n - *pos, room = dos ? cap / 2 : cap;
	size_t k = text_read(t, *pos, b, want < room ? want : room), lf = 0;
	*pos += k;
	if (!dos) return k;
	for (size_t i = 0; i < k; i++) if (b[i] == '\n') lf++;
	/* from the end, so each byte moves once and the CRs fit in place */
	for (size_t i = k, j = k + lf; i > 0;) {
		b[--j] = b[--i];
		if (b[i] == '\n') b[--j] = '\r';
	}
	return k + lf;
}
