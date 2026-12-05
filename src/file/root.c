/* The project root and a directory's listing, both systems. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "file.h"
#include "state.h"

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

int ents_add(FileEnts *e, const char *name, int kind)
{
	if (e->n == e->cap) {
		size_t c = e->cap ? 2 * e->cap : 64;
		FileEnt *v = realloc(e->v, c * sizeof *v);
		if (!v) return -1;
		e->v = v; e->cap = c;
	}
	FileEnt *f = &e->v[e->n];
	if (!(f->name = strdup(name))) return -1;
	f->len = strlen(name); f->kind = kind;
	e->n++;
	return 0;
}

/* byte i of the entry's name, a directory's followed by '/' */
static int ch(const FileEnt *f, size_t i)
{
	return i < f->len ? (unsigned char)f->name[i] : i == f->len && f->kind ? '/' : 0;
}

static int by_name(const void *x, const void *y)
{
	for (size_t i = 0;; i++) {
		int p = ch(x, i), q = ch(y, i);
		if (p != q || !p) return p - q;
	}
}

int file_list(const char *dir, int (*fn)(void *ctx, const char *name, int kind), void *ctx)
{
	FileEnts e = { 0 };
	int r = dir_read(dir, &e);
	if (!r) qsort(e.v, e.n, sizeof *e.v, by_name);
	for (size_t i = 0; i < e.n; i++) {
		if (!r) r = fn(ctx, e.v[i].name, e.v[i].kind);
		free(e.v[i].name);
	}
	free(e.v);
	return r;
}

const char *file_home(void)
{
	const char *h = getenv("HOME");
#ifdef _WIN32
	if (!h || !*h) h = getenv("USERPROFILE");
#endif
	return h ? h : "";
}
