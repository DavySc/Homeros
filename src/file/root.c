/* The project root, both systems. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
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

/* at a line's start t, the bytes after word w and its spaces, else NULL */
static const char *word(const char *t, const char *e, const char *w)
{
	size_t k = strlen(w);
	if (!t || (size_t)(e - t) < k || memcmp(t, w, k)) return NULL;
	for (t += k; t < e && *t == ' '; t++) ;
	return t;
}

int file_cargo(const char *file, char *root, char *ed)
{
	static const char *const cargo[] = { "Cargo.toml", NULL }, *const json[] = { "rust-project.json", NULL };
	char d[PATH_MAX], p[PATH_MAX + 16], *t;
	size_t n;
	FileId id;
	int near = 1, want = 1;   /* the nearest Cargo.toml, the edition, still to come */
	strcpy(ed, "2021");
	if (file_root(file, cargo, d)) file_root(file, json, root);
	else do {
		if (near) strcpy(root, d), near = 0;
		snprintf(p, sizeof p, "%s/Cargo.toml", d);
		if (file_load(p, &t, &n, &id)) continue;
		int pass = 0;   /* this one inherits its edition */
		for (const char *l = t, *e = t + n, *z; l < e; l = z + 1) {
			if (!(z = memchr(l, '\n', (size_t)(e - l)))) z = e;
			if (word(l, z, "[workspace]")) strcpy(root, d);
			const char *q = word(l, z, "edition"), *v = word(q, z, "=");
			if (!want || pass || !q) continue;
			if (word(word(word(q, z, ".workspace"), z, "="), z, "true")
			    || word(word(word(word(word(v, z, "{"), z, "workspace"), z, "="), z, "true"), z, "}")) pass = 1;
			else if (v && v < z && *v == '"') {
				size_t k = 1;
				while (v + k < z && k < 8 && v[k] >= '0' && v[k] <= '9') k++;
				if (k > 1 && k < 8 && v + k < z && v[k] == '"') memcpy(ed, v + 1, k - 1), ed[k - 1] = 0, want = 0;
			}
		}
		free(t);
	} while (!file_root(d, cargo, d));
	snprintf(p, sizeof p, "%s/flake.nix", root);
	return !getenv("IN_NIX_SHELL") && !file_id(p, &id) && id.exists;
}
