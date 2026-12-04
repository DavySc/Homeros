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
/* each line's answer while its text is unchanged (text_tick), as Neovim
   keeps virt_lines on the line (extmarks) and win_get_fill only looks
   them up: the cache's key, or 0 for none; scrolling reads no text */
enum { MEMO = 4096 };
static struct { const Text *t; unsigned long long tick; size_t l; unsigned long long ctx, key; } memo[MEMO];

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

/* the first a in s[0, n): its start, *len its length; NULL if none.
   memchr finds the candidates: it runs on every line scrolled past */
static const char *find(const char *s, size_t n, const char *a, size_t *len)
{
	size_t k = strlen(a);
	for (const char *p = s, *e = s + n; (p = memchr(p, a[0], (size_t)(e - p))) && (size_t)(e - p) >= k; p++)
		if (!memcmp(p, a, k)) { *len = k; return p; }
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
		if (m && k < l) return 0;   /* fragments do not nest: none earlier reaches l */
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

/* the cache's key: the line (or a fragment and the headers), the file's directory and the box */
static unsigned long long keyof(const char *b, size_t n, const char *head, const char *dir, size_t dl, const int *box, size_t nbox)
{
	unsigned long long key = image_fnv(image_fnv(14695981039346656037ULL, head, strlen(head)), b, n);
	key = image_fnv(image_fnv(key, dir, dl), box, nbox);
	return key + !key;
}

/* a hit; a miss of a LaTeX fragment is tried again once a job ends */
static int hit(unsigned i, unsigned long long key)
{
	return cache[i].key == key && (cache[i].n ? image_gen(cache[i].n) == cache[i].gen : cache[i].ends == image_latex_ends);
}

static int store(unsigned i, unsigned long long key, int m)
{
	cache[i].key = key;
	cache[i].n = m;
	cache[i].gen = image_gen(m);
	cache[i].ends = image_latex_ends;
	return m;
}

int image_line(const Text *t, struct Syntax *s, const char *path, size_t l, int cols, int rows, int cw, int ch, uint32_t fg, uint32_t bg)
{
	if (!path || cw <= 0) return 0;
	int box[] = { cols, rows, cw, ch, (int)fg, (int)bg };
	/* the last path and box and their hash, hashed again only when they change */
	static char lp[LINE];
	static int lb[6];
	static unsigned long long ctx;
	if (strlen(path) >= sizeof lp) return 0;   /* longer than any system allows */
	if (strcmp(path, lp) || memcmp(box, lb, sizeof box))
		ctx = image_fnv(image_fnv(14695981039346656037ULL, strcpy(lp, path), strlen(path)), memcpy(lb, box, sizeof box), sizeof box);
	unsigned long long tick = text_tick(t);
	unsigned mi = (unsigned)(l % MEMO);
	if (memo[mi].t == t && memo[mi].tick == tick && memo[mi].l == l && memo[mi].ctx == ctx) {
		unsigned long long k = memo[mi].key;
		if (!k) return 0;
		if (hit((unsigned)(k % CACHE), k)) return cache[k % CACHE].n;
	}
	memo[mi].t = t, memo[mi].tick = tick, memo[mi].l = l, memo[mi].ctx = ctx, memo[mi].key = 0;
	char b[LINE], head[LINE];
	head[0] = 0;   /* not = "": that clears all LINE bytes on every call */
	/* the line up to its '\n', read in a short piece first: one rope
	   descent (text_line_start) per call, not two */
	size_t a = text_line_start(t, l), n = text_read(t, a, b, 256), len, ta, tz;
	const char *nl = memchr(b, '\n', n);
	if (!nl && n == 256) nl = memchr(b, '\n', n += text_read(t, a + 256, b + 256, LINE - 256));
	if (nl) n = (size_t)(nl - b);
	/* every link and display fragment's end has a '[', a ']', a '$' or a
	   "\end{": most lines end here, before the filetype and the scans
	   (measured: 264 calls a frame) */
	if (!memchr(b, '[', n) && !memchr(b, ']', n) && !memchr(b, '$', n) && !find(b, n, "\\end{", &len)) return 0;
	const char *slash = strrchr(path, '/');
#ifdef _WIN32
	const char *bs = strrchr(path, '\\');
	if (bs > slash) slash = bs;
#endif
	size_t dl = slash ? (size_t)(slash - path) : 0;
	/* a line that ends no display fragment ("$$", "\\]", "\\end{...}")
	   answers from its own bytes: the scrolling path stops here */
	int mark = find(b, n, "$$", &len) || find(b, n, "\\]", &len) || find(b, n, "\\end{", &len);
	unsigned long long key = keyof(b, n, "", path, dl, box, sizeof box);
	unsigned i = (unsigned)(key % CACHE);
	if (!mark) memo[mi].key = key;
	else memo[mi].t = NULL;   /* a fragment's end follows the parse, which can lag the text */
	if (!mark && hit(i, key)) return cache[i].n;
	const char *ft = syntax_filetype(path, t);
	int org = ft && !strcmp(ft, "org");
	if (!ft || (!org && strcmp(ft, "markdown"))) return 0;
	const char *p = target(b, n, org, &len);
	int tex = !p && org && mark && org_tex(t, s, l, &ta, &tz);
	if (tex) {   /* keyed by the fragment's text and the headers, not the line's */
		n = text_read(t, ta, b, tz - ta < LINE ? tz - ta : LINE);
		p = b, len = n;
		org_head(t, s, head, sizeof head);
		key = keyof(b, n, head, path, dl, box, sizeof box);
		i = (unsigned)(key % CACHE);
		if (hit(i, key)) return cache[i].n;
	}
	SyntaxMd md;
	if (!p || (!org && syntax_md(s, t, l, &md) && md.code)) return mark ? 0 : store(i, key, 0);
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
	return store(i, key, img ? image_load(img, cols, rows, cw, ch, bg) : 0);
}
