/* image_line (image.h): which image a line of a note shows below it.  The
   core asks for every line it counts rows of, many times a frame, so the
   answer is cached by a hash of the line's bytes and the box: an edit
   makes a new key and needs no hook, and a frame stats no file after the
   first.  An image file changed on disk with its line unchanged keeps the
   old picture until the line changes or the file is reopened, as Org's
   inline images (org-redisplay-inline-images). */
#include <string.h>
#include "image.h"
#include "image_int.h"
#include "syntax.h"


enum { LINE = 4096, CACHE = 1024 };
static struct { unsigned long long key; int n; unsigned char gen; unsigned ends; } cache[CACHE];

static int ends_with(const char *s, size_t n, const char *x)
{
	size_t k = strlen(x);
	if (n < k) return 0;
	for (size_t i = 0; i < k; i++)
		if ((s[n - k + i] | 0x20) != x[i]) return 0;
	return 1;
}

static int image_ext(const char *s, size_t n)
{
	return ends_with(s, n, ".png") || ends_with(s, n, ".jpg") || ends_with(s, n, ".jpeg");
}

/* the first of a, b in s[0, n): its start, *len its length; NULL if none */
static const char *find(const char *s, size_t n, const char *a, size_t *len)
{
	size_t k = strlen(a);
	for (size_t i = 0; i + k <= n; i++)
		if (!memcmp(s + i, a, k)) { *len = k; return s + i; }
	return NULL;
}

/* The link target in line b[0, n).  Markdown: ![alt](target).  Org
   (org-display-inline-images, its default: links without a description):
   [[file:x.png]] or [[./x.png]]. */
static const char *target(const char *b, size_t n, int org, size_t *len)
{
	const char *p, *q;
	size_t k;
	if (!org) {
		if (!(p = find(b, n, "![", &k)) || !(q = find(p, (size_t)(b + n - p), "](", &k))) return NULL;
		p = q + 2;
		for (q = p; q < b + n && *q != ')' && *q != ' '; q++) {}
		*len = (size_t)(q - p);
		return q < b + n && *len && image_ext(p, *len) ? p : NULL;
	}
	if ((p = find(b, n, "[[", &k))) {
		p += 2;
		if ((size_t)(b + n - p) > 5 && !memcmp(p, "file:", 5)) p += 5;
		else if (*p != '/' && *p != '.') p = NULL;
		if (p && (q = find(p, (size_t)(b + n - p), "]]", &k)) && image_ext(p, (size_t)(q - p))) {
			*len = (size_t)(q - p);
			return p;
		}
	}
	return NULL;
}

/* Org's display fragment ($$, \[ or an environment, as org-latex-preview
   finds it: syntax_latex) that ends on line l, its bytes [*a, *z): looked
   for from l back to its first line, at most BACK lines; inline math stays
   text, since the image goes below the line, not in place of the fragment
   as Org's overlay does */
static int org_tex(const Text *t, struct Syntax *s, size_t l, size_t *a, size_t *z)
{
	enum { BACK = 200 };
	OrgTex x[16];
	size_t e = text_line_start(t, l), f = text_line_start(t, l + 1);
	for (size_t k = l + 1; k-- > 0 && l - k < BACK;) {
		size_t m = syntax_latex(s, k, x, 16);
		for (size_t i = 0; i < m; i++)
			if (x[i].display && x[i].z > e && x[i].z <= f) { *a = x[i].a; *z = x[i].z; return 1; }
	}
	return 0;
}

/* the #+LATEX_HEADER values, each ending in a newline, into h (image_latex's head) */
static void org_head(const Text *t, struct Syntax *s, char *h, size_t cap)
{
	OrgTex x[32];
	size_t m = syntax_latex_header(s, x, 32), n = 0;
	for (size_t i = 0; i < m && n + (x[i].z - x[i].a) + 2 <= cap; i++) {
		n += text_read(t, x[i].a, h + n, x[i].z - x[i].a);
		h[n++] = '\n';
	}
	h[n] = 0;
}

int image_line(const Text *t, struct Syntax *s, const char *path, size_t l, int cols, int rows, int cw, int ch, uint32_t fg, uint32_t bg)
{
	if (!path || cw <= 0) return 0;
	char b[LINE];
	unsigned long long key = 14695981039346656037ULL;
	size_t a = text_line_start(t, l), n = text_line_start(t, l + 1) - a, len;
	n = text_read(t, a, b, n < LINE ? n : LINE);
	/* every link and display fragment's end has a '[', a ']', a '$' or a
	   "\end{": most lines end here, before the filetype and the scans
	   (measured: 264 calls a frame) */
	if (!memchr(b, '[', n) && !memchr(b, ']', n) && !memchr(b, '$', n) && !find(b, n, "\\end{", &len)) return 0;
	const char *ft = syntax_filetype(path, t);
	int org = ft && !strcmp(ft, "org");
	if (!ft || (!org && strcmp(ft, "markdown"))) return 0;
	size_t ta, tz;
	const char *p = target(b, n, org, &len);
	int tex = !p && org && org_tex(t, s, l, &ta, &tz);
	char head[LINE];
	if (tex) {   /* the key is the fragment's text and the headers, not the line's */
		n = text_read(t, ta, b, tz - ta < LINE ? tz - ta : LINE);
		p = b, len = n;
		org_head(t, s, head, sizeof head);
		key = image_fnv(key, head, strlen(head));
	}
	SyntaxMd md;
	if (!p || (!org && syntax_md(s, t, l, &md) && md.code)) return 0;
	/* the line (the fragment), the file's directory and the box */
	key = image_fnv(key, b, n);
	const char *slash = strrchr(path, '/');
#ifdef _WIN32
	const char *bs = strrchr(path, '\\');
	if (bs > slash) slash = bs;
#endif
	size_t dl = slash ? (size_t)(slash - path) : 0;
	key = image_fnv(key, path, dl);
	int box[] = { cols, rows, cw, ch, (int)fg, (int)bg };
	key = image_fnv(key, box, sizeof box);
	key += !key;
	unsigned i = (unsigned)(key % CACHE);
	/* a hit; a miss of a LaTeX fragment is tried again once a job ends */
	if (cache[i].key == key && (cache[i].n ? image_gen(cache[i].n) == cache[i].gen : cache[i].ends == image_latex_ends))
		return cache[i].n;
	char f[LINE + 600];
	const char *img = f;
	size_t dn = slash ? dl : 1;   /* no directory: "." */
	if (dn + 8 + len >= sizeof f) return 0;
	memcpy(f, slash ? path : ".", dn);
	f[dn] = '/';
	if (tex) {
		memcpy(f + dn + 1, "ltximg", 7);   /* org-preview-latex-image-directory */
		img = image_latex(p, len, head, fg, f);
	} else if (*p == '/') {
		memcpy(f, p, len);
		f[len] = 0;
	} else {
		memcpy(f + dn + 1, p, len);
		f[dn + 1 + len] = 0;
	}
	int m = img ? image_load(img, cols, rows, cw, ch, bg) : 0;
	cache[i].key = key;
	cache[i].n = m;
	cache[i].gen = image_gen(m);
	cache[i].ends = image_latex_ends;
	return m;
}
