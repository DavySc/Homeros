/* Inline images (src/image/): random PNGs (written by stb_image_write)
   against a model of what a window must show, the cache's keys and reuse,
   a JPEG (tests/test_image.jpg), and the LaTeX jobs with stand-in latex
   and dvipng on PATH that log their arguments. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "image.h"
#include "syntax.h"
#include "loop.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

/* ASan's hook sees every allocation in the process (as test_font) */
int __sanitizer_install_malloc_and_free_hooks(void (*)(const volatile void *, size_t), void (*)(const volatile void *));
static unsigned long allocs;
static void on_malloc(const volatile void *p, size_t n) { (void)p; (void)n; allocs++; }
static void on_free(const volatile void *p) { (void)p; }

static char dir[] = "/tmp/imageXXXXXX", path[600];
static unsigned char rgba[64 * 64 * 4];

/* A random w x h RGBA PNG at path, alpha 0, 255 or between */
static void png(const char *p, int w, int h)
{
	for (int i = 0; i < w * h * 4; i++) rgba[i] = (unsigned char)rnd(256);
	for (int i = 3; i < w * h * 4; i += 4) rgba[i] = rnd(3) == 0 ? 0 : rnd(2) ? 255 : rgba[i];
	CHECK(stbi_write_png(p, w, h, 4, rgba, w * 4));
}

/* What the window shows at pixel (x, y) of an unscaled w x h image over bg:
   each channel c * a + bg * (255 - a), over 255, rounded; bg past its
   edge; opaque (alpha ff) */
/* o: the opacity, 255 for an image, a fifth for the wallpaper */
static uint32_t model(int w, int h, uint32_t bg, int x, int y, unsigned o)
{
	if (x >= w || y >= h) return 0xff000000 | bg;
	const unsigned char *q = rgba + (y * w + x) * 4;
	unsigned a = (q[3] * o + 127) / 255;
	uint32_t v = 0xff000000;
	for (int c = 0; c < 3; c++) v |= (uint32_t)((q[c] * a + (bg >> (16 - 8 * c) & 0xff) * (255 - a) + 127) / 255) << (16 - 8 * c);
	return v;
}

/* Puts image n on a grid of rows x cols at (r, c), skip rows off, and draws
   every cell into px (a cols * cw wide window) as a backend does: cells
   with ATTR_IMAGE through image_draw, the rest left as 1 */
static uint32_t win[200 * 200];
static Grid g;
static void show(int n, int rows, int cols, int r, int c, int skip, int cw, int ch)
{
	CHECK(grid_resize(&g, rows, cols) == 0);
	image_put(&g, r, c, n, skip);
	for (int i = 0; i < rows * cols * cw * ch; i++) win[i] = 1;
	for (int y = 0; y < rows; y++)
		for (int x = 0; x < cols; x++)
			if (g.c[y * cols + x].attr == ATTR_IMAGE) image_draw(win + y * ch * cols * cw + x * cw, cols * cw, &g.c[y * cols + x]);
}

static void random_pngs(void)
{
	for (int t = 0; t < 400; t++) {
		int w = 1 + (int)rnd(40), h = 1 + (int)rnd(40), cw = 1 + (int)rnd(9), ch = 1 + (int)rnd(12);
		uint32_t bg = rnd(1u << 24);
		snprintf(path, sizeof path, "%s/r%d.png", dir, t);
		png(path, w, h);
		int tc = (w + cw - 1) / cw, tr = (h + ch - 1) / ch, n = image_load(path, tc + (int)rnd(3), tr + (int)rnd(3), cw, ch, bg);
		int cols, rows;
		CHECK(n >= 1 && n <= 255);
		image_size(n, &cols, &rows);
		CHECK(cols == tc && rows == tr);
		/* the whole image on a grid it fits in, then cut by the grid's edges and a scroll */
		int r = (int)rnd(3), c = (int)rnd(3), skip = (int)rnd((unsigned)tr + 1), gr = 1 + (int)rnd(12), gc = 1 + (int)rnd(12);
		if (gr * ch > 200 || gc * cw > 200) continue;
		show(n, gr, gc, r, c, skip, cw, ch);
		for (int y = 0; y < gr * ch; y++)
			for (int x = 0; x < gc * cw; x++) {
				int iy = y - r * ch + skip * ch, ix = x - c * cw, in = y >= r * ch && iy < tr * ch && ix >= 0 && ix < tc * cw;
				CHECK(win[y * gc * cw + x] == (in ? model(w, h, bg, ix, iy, 255) : 1));
			}
	}
}

/* A frame with an image allocates nothing: the lookup that finds it, putting
   it on the grid, drawing each of its cells */
static void frame(void)
{
	snprintf(path, sizeof path, "%s/f.png", dir);
	png(path, 30, 30);
	CHECK(image_load(path, 5, 5, 8, 8, 0) > 0 && grid_resize(&g, 8, 8) == 0);
	CHECK(__sanitizer_install_malloc_and_free_hooks(on_malloc, on_free));
	int n = image_load(path, 5, 5, 8, 8, 0);
	image_put(&g, 1, 1, n, 0);
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 8; x++)
			if (g.c[y * 8 + x].attr == ATTR_IMAGE) image_draw(win + y * 8 * 64 + x * 8, 64, &g.c[y * 8 + x]);
	CHECK(n > 0 && allocs == 0 && win[8 * 64 + 8] == model(30, 30, 0, 0, 0, 255));
}

/* The same file, size and bg: the same number, without reading the file:
   new bytes of the same size under the old mtime still show the old
   pixels.  Another mtime, size, box, cell or bg: read again. */
static void keys(void)
{
	snprintf(path, sizeof path, "%s/k.png", dir);
	png(path, 8, 8);
	int n = image_load(path, 4, 4, 2, 2, 0);
	CHECK(n > 0 && image_load(path, 4, 4, 2, 2, 0) == n);
	show(n, 4, 4, 0, 0, 0, 2, 2);
	uint32_t before = win[0];
	struct stat st;
	CHECK(stat(path, &st) == 0);
	unsigned char keep = rgba[0];
	FILE *f = fopen(path, "r+");
	CHECK(f && fseek(f, 0, SEEK_END) == 0);
	long size = ftell(f);
	rewind(f);
	for (long i = 0; i < size; i++) fputc('x', f);   /* no longer a PNG */
	fclose(f);
	struct timespec ts[2] = { st.st_atim, st.st_mtim };
	CHECK(utimensat(AT_FDCWD, path, ts, 0) == 0);
	CHECK(image_load(path, 4, 4, 2, 2, 0) == n);
	show(n, 4, 4, 0, 0, 0, 2, 2);
	CHECK(win[0] == before && rgba[0] == keep);
	CHECK(image_load(path, 5, 4, 2, 2, 0) == 0);     /* another box: read, no longer decodes */
	CHECK(image_load(path, 4, 4, 2, 2, 1) == 0);     /* another bg */
	CHECK(image_load(path, 4, 4, 2, 3, 0) == 0);     /* another cell height */
	CHECK(image_load(path, 4, 4, 3, 2, 0) == 0);     /* another cell width */
	CHECK(image_load(path, 4, 5, 2, 2, 0) == 0);     /* another box height */
	char twin[700];                                  /* another path, same bytes and mtime as before */
	snprintf(twin, sizeof twin, "%s/twin.png", dir);
	png(twin, 8, 8);
	CHECK(utimensat(AT_FDCWD, twin, ts, 0) == 0 && truncate(twin, size) == 0);
	CHECK(stat(twin, &st) == 0 && st.st_size == size);
	CHECK(utimensat(AT_FDCWD, twin, ts, 0) == 0);
	int t2 = image_load(twin, 4, 4, 2, 2, 0);
	CHECK(t2 != n);
	/* the same mtime, another size: read again (no longer decodes) */
	f = fopen(path, "a");
	fputc('x', f);
	fclose(f);
	CHECK(utimensat(AT_FDCWD, path, ts, 0) == 0);
	CHECK(image_load(path, 4, 4, 2, 2, 0) == 0);
	png(path, 8, 8);                                 /* a new PNG, new mtime */
	ts[1].tv_nsec = (ts[1].tv_nsec + 1) % 1000000000;
	CHECK(utimensat(AT_FDCWD, path, ts, 0) == 0);
	int m = image_load(path, 4, 4, 2, 2, 0);
	CHECK(m > 0);
	show(m, 4, 4, 0, 0, 0, 2, 2);
	CHECK(win[0] == model(8, 8, 0, 0, 0, 255));
	snprintf(path, sizeof path, "%s/none.png", dir);
	CHECK(image_load(path, 4, 4, 2, 2, 0) == 0);     /* missing */
}

/* A file that does not decode is remembered with its mtime: a valid PNG
   put there under the same mtime and size is not read */
static void bad(void)
{
	snprintf(path, sizeof path, "%s/bad.png", dir);
	png(path, 3, 3);
	struct stat st;
	CHECK(stat(path, &st) == 0);
	FILE *f = fopen(path, "r+");
	fputc('x', f);
	fclose(f);
	struct timespec ts[2] = { st.st_atim, st.st_mtim };
	CHECK(utimensat(AT_FDCWD, path, ts, 0) == 0);
	CHECK(image_load(path, 4, 4, 2, 2, 0) == 0);
	png(path, 3, 3);
	CHECK(utimensat(AT_FDCWD, path, ts, 0) == 0);
	CHECK(image_load(path, 4, 4, 2, 2, 0) == 0);
	ts[1].tv_sec++;
	CHECK(utimensat(AT_FDCWD, path, ts, 0) == 0);
	CHECK(image_load(path, 4, 4, 2, 2, 0) > 0);
}

/* Bigger than the box: scaled down to fit it, touching it, the aspect kept
   to a pixel; never scaled up.  The image is opaque red, so its drawn
   extent over black is its size.  A JPEG decodes. */
static void scale_and_jpeg(void)
{
	snprintf(path, sizeof path, "%s/big.png", dir);
	for (int t = 0; t < 200; t++) {
		int w = 1 + (int)rnd(64), h = 1 + (int)rnd(64), cw = 1 + (int)rnd(8), ch = 1 + (int)rnd(8);
		int bc = 1 + (int)rnd(8), br = 1 + (int)rnd(8), cols, rows, W = 0, H = 0;
		for (int i = 0; i < w * h; i++) memcpy(rgba + 4 * i, "\xff\0\0\xff", 4);
		CHECK(stbi_write_png(path, w, h, 4, rgba, w * 4));
		int n = image_load(path, bc, br, cw, ch, 0);
		CHECK(n > 0);
		image_size(n, &cols, &rows);
		CHECK(cols <= bc && rows <= br);
		show(n, br, bc, 0, 0, 0, cw, ch);
		while (W < bc * cw && win[W] != 0xff000000 && win[W] != 1) W++;
		while (H < br * ch && win[H * bc * cw] != 0xff000000 && win[H * bc * cw] != 1) H++;
		CHECK(cols == (W + cw - 1) / cw && rows == (H + ch - 1) / ch);
		if (w <= bc * cw && h <= br * ch) CHECK(W == w && H == h);
		else CHECK((W == bc * cw || H == br * ch) && abs(W * h - H * w) < (w > h ? w : h));
	}
	/* stb_image_write's JPEG writer is not clean under UBSan: a fixture,
	   16 x 16 of grey 200 (ImageMagick, quality 100) */
	int n = image_load("tests/test_image.jpg", 4, 4, 4, 4, 0), cols, rows;
	image_size(n, &cols, &rows);
	CHECK(n > 0 && cols == 4 && rows == 4);
	show(n, 4, 4, 0, 0, 0, 4, 4);
	for (int i = 0; i < 16 * 16; i++)
		for (int c = 0; c < 24; c += 8) CHECK((win[i] >> c & 0xff) >= 196 && (win[i] >> c & 0xff) <= 204);
}

/* An SVG (a LaTeX preview) drawn at 7 ch dots per inch: 60 x 30 points
   are 116.7 x 58.3 pixels at 20-pixel cells, twice that at 40; still
   fitted to the box; one too big to hold, or of no size, is unreadable */
static void svg(void)
{
	snprintf(path, sizeof path, "%s/f.svg", dir);
	const int size[][5] = { { 10, 20, 117, 58, 0 }, { 10, 40, 233, 117, 0 }, { 10, 20, 40, 20, 1 } };
	for (int t = 0; t < 3; t++) {
		FILE *o = fopen(path, "w");
		fputs("<svg xmlns='http://www.w3.org/2000/svg' width='60pt' height='30pt' viewBox='0 0 60 30'>"
		      "<path fill='#ff0000' d='M0 0h60v30h-60z'/></svg>", o);
		fclose(o);
		int cw = size[t][0], ch = size[t][1], bc = size[t][4] ? 5 : 100, br = size[t][4] ? 1 : 100, cols, rows, W = 0, H = 0;
		int n = image_load(path, bc, br, cw, ch, 0);
		image_size(n, &cols, &rows);
		CHECK(n > 0 && cols == (size[t][2] + cw - 1) / cw && rows == (size[t][3] + ch - 1) / ch);
		show(n, rows, cols, 0, 0, 0, cw, ch);
		while (W < cols * cw && (win[W + cols * cw * (H / 2)] & 0xff0000) >= 0x800000) W++;
		while (H < rows * ch && (win[H * cols * cw] & 0xff0000) >= 0x800000) H++;
		CHECK(abs(W - size[t][2]) <= 1 && abs(H - size[t][3]) <= 1);
	}
	FILE *o = fopen(path, "w");
	fputs("<svg xmlns='http://www.w3.org/2000/svg' width='50000pt' height='50000pt'><path d='M0 0h9v9z'/></svg>", o);
	fclose(o);
	CHECK(image_load(path, 100, 100, 10, 20, 0) == 0);
	/* nothing to draw (dvisvgm's for "$ $"): none */
	o = fopen(path, "w");
	fputs("<svg xmlns='http://www.w3.org/2000/svg' width='0pt' height='0pt' viewBox='0 0 0 0'></svg>", o);
	fclose(o);
	CHECK(image_load(path, 100, 100, 10, 20, 0) == 0);
}

/* dvisvgm's SVG of a TikZ Hasse diagram (tests/test_image_hasse.svg, M3:
   top, a, b, c, bottom, from tikz-cd), the reason previews left dvipng,
   which drew it blank: between the top and the middle row of labels only
   the three edges from the top are drawn, so every pixel row there shows
   three runs of ink */
static void hasse(void)
{
	int n = image_load("tests/test_image_hasse.svg", 100, 100, 10, 20, 0), cols, rows;
	image_size(n, &cols, &rows);
	CHECK(n > 0);
	show(n, rows, cols, 0, 0, 0, 10, 20);
	int w = cols * 10, runs[255 * 20] = { 0 }, h = 0;
	for (int y = 0; y < rows * 20; y++) {
		for (int x = 0; x < w; x++) runs[y] += (win[y * w + x] & 0xff) > 0x40 && (x == 0 || (win[y * w + x - 1] & 0xff) <= 0x40);
		if (runs[y]) h = y + 1;
	}
	CHECK(h > 90);   /* 53 points high: 103 pixels */
	for (int y = h / 5; y < h * 7 / 20; y++) CHECK(runs[y] == 3);
}

/* Slots: past 255 images the least recently used is reused, and the cells
   that showed it no longer draw it (its generation changed) */
static int fresh(int t)
{
	snprintf(path, sizeof path, "%s/u%d.png", dir, t);
	png(path, 2, 2);
	int n = image_load(path, 1, 1, 2, 2, 0);
	CHECK(n >= 1 && n <= 255);
	return n;
}
static int draws(const Cell *x)
{
	uint32_t px[4] = { 1, 1, 1, 1 };
	image_draw(px, 2, x);
	return px[0] != 1;
}
static void reuse(void)
{
	char a[600];
	int first = fresh(0);
	strcpy(a, path);
	CHECK(grid_resize(&g, 1, 1) == 0);
	image_put(&g, 0, 0, first, 0);
	Cell old = g.c[0];
	for (int t = 1; t < 255; t++) fresh(t);
	CHECK(draws(&old) && image_load(a, 1, 1, 2, 2, 0) == first);   /* now not the oldest */
	CHECK(fresh(255) != first && draws(&old));
	int seen = 0;
	for (int t = 256; t < 600; t++) seen |= fresh(t) == first;
	CHECK(seen && !draws(&old));
}

/* The budget: four 4000 x 4000 images (64 MB of pixels each, one file
   under four backgrounds) are kept; a fifth makes room by dropping the
   least recently used, though slots are left */
static void budget(void)
{
	static unsigned char red[4000 * 4 * 4000];
	for (size_t i = 0; i < sizeof red; i += 4) memcpy(red + i, "\xff\0\0\xff", 4);
	snprintf(path, sizeof path, "%s/huge.png", dir);
	CHECK(stbi_write_png(path, 4000, 4000, 4, red, 4000 * 4));
	Cell first = { 0 };
	for (unsigned bg = 1; bg <= 5; bg++) {
		int n = image_load(path, 250, 250, 16, 16, bg);
		CHECK(n > 0);
		if (bg == 1) {
			CHECK(grid_resize(&g, 1, 1) == 0);
			image_put(&g, 0, 0, n, 0);
			first = g.c[0];
		}
		uint32_t px[16 * 16] = { 1 };
		image_draw(px, 16, &first);
		CHECK((px[0] == 0xffff0000) == (bg < 5));
	}
}

/* latex and dvisvgm stand-ins: each logs its arguments (latex then the
   previews it was given); latex reads its input to the end (TeX asks there
   on an error), keeps the .tex as last.tex and appends it to all.tex, never
   ends on a fragment with "SPIN" (its pid in spin.pid), takes a second
   on one with "SLOW", fails without a
   log on one with "NONE" (no latex), fails on one with "FAIL", its log
   naming each line with one (TeX's "l.<line>"), and on one with "OPEN",
   its log naming the line past the last fragment (a group left open), else
   makes the .dvi (the .tex); dvisvgm writes an SVG per preview, holding its
   line, at -o's name with %p the page, and one more page for a preview
   with "TWO" and none for one with "ZERO" */
static void stand_ins(void)
{
	char f[700];
	snprintf(f, sizeof f, "%s/bin/latex", dir);
	mkdir(strcat(strcpy(path, dir), "/bin"), 0700);
	FILE *o = fopen(f, "w");
	fprintf(o, "#!/bin/sh\ncat >/dev/null\nfor a; do t=$a; done\n"
		"echo latex \"$@\" $(grep -c 'begin{preview}' \"$t\") >> %s/log\n"
		"cp \"$t\" %s/last.tex\ncat \"$t\" >> %s/all.tex\n"
		"grep -q SPIN \"$t\" && echo $$ > %s/spin.pid && exec sleep 1000\n"
		"grep -q SLOW \"$t\" && sleep 1\n"
		"grep -q NONE \"$t\" && exit 1\n"
		"grep -q OPEN \"$t\" && printf '!\\nl.%%s\\n' $(wc -l < \"$t\") > \"${t%%.tex}.log\" && exit 1\n"
		"grep -n FAIL \"$t\" | sed 's/:.*//; s/^/! Undefined control sequence.\\nl./' > \"${t%%.tex}.log\"\n"
		"grep -q FAIL \"$t\" && exit 1\n"
		"cp \"$t\" \"${t%%.tex}.dvi\"\ntouch \"${t%%.tex}.aux\"\n", dir, dir, dir, dir);
	fclose(o);
	chmod(f, 0700);
	snprintf(f, sizeof f, "%s/bin/dvisvgm", dir);
	o = fopen(f, "w");
	fprintf(o, "#!/bin/sh\necho dvisvgm \"$@\" >> %s/log\n"
		"while [ \"$1\" != -o ]; do shift; done\np=0\nn=$(grep -c 'begin{preview}' \"$3\")\n"
		"grep -q TWO \"$3\" && n=$((n + 1))\n"
		/* as dvisvgm 3.2: %p is padded to the width of the last page's
		   number, %1p not */
		"case \"$2\" in *%%1p*) w=1;; *) w=${#n};; esac\n"
		"grep 'begin{preview}' \"$3\" | grep -v ZERO | sed 's/TWO/&\\n&/' | while IFS= read -r l; do p=$((p + 1))\n"
		"printf '<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"60pt\" height=\"30pt\"><!--%%s--><path d=\"M0 0h60v30h-60z\"/></svg>' \"$l\" > \"$(echo \"$2\" | sed \"s/%%1*p/$(printf %%0${w}d $p)/\")\"; done\n", dir);
	fclose(o);
	chmod(f, 0700);
	char p[1200];
	snprintf(p, sizeof p, "%s/bin:%s", dir, getenv("PATH"));
	setenv("PATH", p, 1);
}

static long long ms(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

/* Runs the loop until core_changed */
static void wait_done(void)
{
	long long end = ms() + 15000;   /* past latex.c's TIMEOUT */
	for (core_changed = 0; !core_changed;) { CHECK(ms() < end); CHECK(loop_once(100) == 0); }
}

static int lines(void)
{
	char f[700];
	snprintf(f, sizeof f, "%s/log", dir);
	FILE *o = fopen(f, "r");
	int n = 0;
	for (int c; o && (c = fgetc(o)) != EOF;) n += c == '\n';
	if (o) fclose(o);
	return n;
}

static void nothing(void *ctx) { (void)ctx; }

/* does the file at s hold x? */
static int holds(const char *s, const char *x)
{
	char c[1200];
	snprintf(c, sizeof c, "grep -qF '%s' '%s'", x, s);
	return system(c) == 0;
}

/* Asks for each of the n fragments f until each is rendered or given up,
   turning the loop between rounds; the rendered ones' SVGs into s */
static void settle(const char **f, int n, const char *head, const char *out, const char **s)
{
	for (int round = 0; round < 1000; round++) {
		int busy = 0;
		for (int i = 0; i < n; i++) {
			const char *x = image_latex(f[i], strlen(f[i]), head, 0, out);
			s[i] = x ? strdup(x) : NULL;
		}
		for (int i = 0; i < n; i++) busy |= !s[i] && !strpbrk(f[i], "FTO");   /* FAIL, TWO, OPEN */
		if (!busy && round > 2) return;
		for (int i = 0; i < n; i++) free((char *)s[i]);
		CHECK(loop_once(100) == 0);
	}
	CHECK(0);
}

/* Runs the loop until the stand-ins have logged n lines in all and no
   batch is left (its files, ltximg-<pid>-<slot>...) */
static void until(int n)
{
	char c[800];
	snprintf(c, sizeof c, "ls %s/ltx/*/ltximg-*-* >/dev/null 2>&1", dir);
	for (long long end = ms() + 15000; lines() < n || !system(c);) { CHECK(ms() < end); CHECK(loop_once(100) == 0); }
	CHECK(lines() == n);
}

/* do the log's last k lines hold the latex runs' preview counts in want
   (in any order: they run side by side)? */
static int runs(int k, const char *want)
{
	char c[1200];
	snprintf(c, sizeof c, "test \"$(tail -n %d %s/log | grep '^latex' | sed 's/.* //' | sort | tr -d '\\n')\" = %s", k, dir, want);
	return system(c) == 0;
}

static void latex(void)
{
	char out[64], d[400], *s;
	stand_ins();
	snprintf(out, sizeof out, "%s/ltx/sub", dir);   /* made on first use */
	const char *tex = "$a \\le b$";
	CHECK(image_latex(tex, strlen(tex), "", 0xcdd6f4, out) == NULL);
	CHECK(image_latex(tex, strlen(tex), "", 0xcdd6f4, out) == NULL);   /* queued: not twice */
	wait_done();
	CHECK(lines() == 2 && runs(2, "1"));
	s = (char *)image_latex(tex, strlen(tex), "", 0xcdd6f4, out);
	CHECK(s && strstr(s, out) == s && strstr(s, "/ltximg-") && strstr(s, ".svg") && image_load(s, 9, 9, 2, 2, 0) > 0);
	CHECK(holds(s, tex) && holds(s, "\\color[HTML]{CDD6F4}"));
	CHECK(lines() == 2);                       /* done: never again */
	snprintf(d, sizeof d, "%s/log", dir);
	FILE *o = fopen(d, "r");
	char l[1000], m[1000], want[200];
	CHECK(fgets(l, sizeof l, o) && fgets(m, sizeof m, o));
	fclose(o);
	snprintf(want, sizeof want, "latex -interaction=nonstopmode ltximg-%ld-0.tex 1\n", (long)getpid());
	CHECK(!strcmp(l, want));
	snprintf(want, sizeof want, "dvisvgm --no-fonts=1 --exact-bbox -v0 -p 1- -o ltximg-%ld-0-%%1p.svg ltximg-%ld-0.dvi\n", (long)getpid(), (long)getpid());
	CHECK(!strcmp(m, want));
	snprintf(d, sizeof d, "%s/last.tex", dir);
	CHECK(holds(d, "\\usepackage[active,tightpage]{preview}") && holds(d, "\\end{document}"));
	/* each fragment numbers its equations from (1), as it would alone: the
	   picture is stored under its own text, whatever came before it */
	CHECK(holds(d, "\\begin{preview}\\setcounter{equation}{0}\\color"));
	/* nothing but the SVG left */
	snprintf(d, sizeof d, "ls %s | wc -l | grep -qx 1", out);
	CHECK(system(d) == 0);
	/* another colour is another render */
	CHECK(image_latex(tex, strlen(tex), "", 0xcdd6f5, out) == NULL);
	wait_done();
	CHECK(lines() == 4 && (s = (char *)image_latex(tex, strlen(tex), "", 0xcdd6f5, out)) && holds(s, "{CDD6F5}"));
	/* the note's #+LATEX_HEADER lines: in the preamble, another render,
	   and another batch, beside the one without them */
	const char *head = "\\usepackage{tikz-cd}\n";
	CHECK(image_latex(tex, strlen(tex), head, 0xcdd6f4, out) == NULL);
	CHECK(image_latex("$z$", 3, "", 0xcdd6f4, out) == NULL);
	until(8);
	snprintf(d, sizeof d, "%s/all.tex", dir);
	CHECK(runs(4, "11") && holds(d, "tikz-cd"));
	CHECK((s = (char *)image_latex(tex, strlen(tex), head, 0xcdd6f4, out)) && holds(s, tex));
	CHECK((s = (char *)image_latex("$z$", 3, "", 0xcdd6f4, out)) && holds(s, "$z$"));
	/* batches run side by side: one is not held up by a slow one */
	int before = lines();
	CHECK(image_latex("SLOW", 4, "", 0, out) == NULL && image_latex("$s$", 3, "x\n", 0, out) == NULL);
	for (long long t = ms(); !image_latex("$s$", 3, "x\n", 0, out);) { CHECK(ms() - t < 700); CHECK(loop_once(50) == 0); }
	until(before + 4);
	CHECK(image_latex("SLOW", 4, "", 0, out));
	/* what one turn of the loop asks for is one run, each SVG its own
	   fragment's; one for another directory another run */
	const char *three[] = { "$x_1$", "$x_2$", "$x_3$" }, *got[8];
	char other[96];
	snprintf(other, sizeof other, "%s/ltx/other", dir);
	for (int i = 0; i < 3; i++) CHECK(image_latex(three[i], 5, "", 0, out) == NULL);
	CHECK(image_latex("$y$", 3, "", 0, other) == NULL);
	until(16);
	CHECK(runs(4, "13"));
	for (int i = 0; i < 3; i++) {
		CHECK((s = (char *)image_latex(three[i], 5, "", 0, out)) && holds(s, three[i]));
		for (int j = 0; j < 3; j++) CHECK(j == i || !holds(s, three[j]));
	}
	CHECK((s = (char *)image_latex("$y$", 3, "", 0, other)) && holds(s, "$y$"));
	/* past 9 pages, where dvisvgm pads page numbers */
	char twelve[12][16];
	for (int i = 0; i < 12; i++) snprintf(twelve[i], sizeof twelve[i], "$w_%d$", i);
	for (int i = 0; i < 12; i++) CHECK(image_latex(twelve[i], strlen(twelve[i]), "", 0, out) == NULL);
	wait_done();
	CHECK(lines() == 18);
	for (int i = 0; i < 12; i++) CHECK((s = (char *)image_latex(twelve[i], strlen(twelve[i]), "", 0, out)) && holds(s, twelve[i]));
	/* a batch that fails: the fragment its log names again alone, the
	   others together, side by side; one never failed asked meanwhile in
	   a batch of its own; the bad one given up; nothing left behind */
	before = lines();
	const char *mix[] = { "$p$", "FAIL", "$q$\n\\relax", "$fresh$" };
	for (int i = 0; i < 3; i++) CHECK(image_latex(mix[i], strlen(mix[i]), "", 0, out) == NULL);
	until(before + 1);
	for (int i = 0; i < 4; i++) CHECK(image_latex(mix[i], strlen(mix[i]), "", 0, out) == NULL);
	until(before + 1 + 1 + 2 + 2);
	CHECK(runs(5, "112"));
	settle(mix, 4, "", out, got);
	CHECK(got[0] && holds(got[0], "$p$") && !got[1] && got[2] && holds(got[2], "$q$") && got[3]);
	for (int i = 0; i < 4; i++) free((char *)got[i]);
	CHECK(image_latex("FAIL", 4, "", 0, out) == NULL);
	for (int i = 0; i < 5; i++) CHECK(loop_once(10) == 0);
	CHECK(lines() == before + 6);
	snprintf(d, sizeof d, "ls %s | wc -l | grep -qx 24", out);
	CHECK(system(d) == 0);
	/* the line a fragment starts on counts the lines of those before it:
	   the one named is the one in error, after a fragment of three lines */
	before = lines();
	const char *lined[] = { "$a$\n\n$b$", "$c$", "FAIL 2", "$d$" };
	settle(lined, 4, "", out, got);
	CHECK(got[0] && got[1] && !got[2] && got[3]);
	until(before + 1 + 1 + 2);
	for (int i = 0; i < 4; i++) free((char *)got[i]);
	/* and the #+LATEX_HEADER lines before them */
	before = lines();
	const char *headed[] = { "$e_1$", "FAIL 3", "$e_2$" };
	settle(headed, 3, "% a note's own line\n", out, got);
	CHECK(got[0] && !got[1] && got[2]);
	for (int i = 0; i < 3; i++) free((char *)got[i]);
	until(before + 1 + 1 + 2);
	/* an error the log puts past the last fragment (one left open) names
	   none of them: each again alone */
	before = lines();
	const char *open[] = { "$o_1$", "OPEN", "$o_2$" };
	settle(open, 3, "", out, got);
	CHECK(got[0] && !got[1] && got[2]);
	until(before + 1 + 1 + 2 * 2);
	for (int i = 0; i < 3; i++) free((char *)got[i]);
	/* an error in the preamble (the note's #+LATEX_HEADER) fails every
	   fragment under it: all given up after one run */
	before = lines();
	CHECK(image_latex("$h_1$", 5, "FAIL\n", 0, out) == NULL && image_latex("$h_2$", 5, "FAIL\n", 0, out) == NULL);
	wait_done();
	for (int round = 0; round < 5; round++) {
		CHECK(image_latex("$h_1$", 5, "FAIL\n", 0, out) == NULL && image_latex("$h_2$", 5, "FAIL\n", 0, out) == NULL);
		CHECK(loop_once(10) == 0);
	}
	CHECK(lines() == before + 1);
	/* a fragment that makes two pages would shift the ones after it: the
	   batch fails, and each fragment again alone */
	before = lines();
	const char *two[] = { "$r$", "TWO", "$t$" };
	settle(two, 3, "", out, got);
	CHECK(got[0] && holds(got[0], "$r$") && !got[1] && got[2] && holds(got[2], "$t$"));
	CHECK(lines() == before + 2 * 4);
	for (int i = 0; i < 3; i++) free((char *)got[i]);
	snprintf(d, sizeof d, "ls %s | wc -l | grep -qx 33", out);
	until(before + 2 * 4);
	CHECK(system(d) == 0);
	/* and one that makes none (an \iffalse left open), as the one after
	   it would show in its place */
	before = lines();
	const char *zero[] = { "$u$", "ZERO", "$v$" };
	settle(zero, 3, "", out, got);
	CHECK(got[0] && holds(got[0], "$u$") && !got[1] && got[2] && holds(got[2], "$v$"));
	for (int i = 0; i < 3; i++) free((char *)got[i]);
	until(before + 2 * 4);
	/* a dir relative to the working directory (Org's ltximg/ next to the note) */
	char cwd[600];
	CHECK(getcwd(cwd, sizeof cwd) && chdir(dir) == 0);
	CHECK(image_latex(tex, strlen(tex), "", 1, "ltx/rel") == NULL);
	wait_done();
	CHECK((s = (char *)image_latex(tex, strlen(tex), "", 1, "ltx/rel")) && image_load(s, 9, 9, 2, 2, 0) > 0);
	CHECK(chdir(cwd) == 0);
	/* a dir too long for a batch's names (it would overrun them): none,
	   and no run */
	before = lines();
	static char deep[40000];
	memset(deep, 'd', sizeof deep - 1);
	CHECK(image_latex(tex, strlen(tex), "", 2, deep) == NULL);
	for (int i = 0; i < 5; i++) CHECK(loop_once(10) == 0);
	CHECK(lines() == before);
	/* the fragment's own bytes: n, not up to a NUL */
	CHECK(image_latex("$x$ and more", 3, "", 0, out) == NULL);
	wait_done();
	snprintf(d, sizeof d, "grep -q '{000000}\\$x\\$\\\\end{preview}$' %s/last.tex", dir);
	CHECK(system(d) == 0);
	/* a screen of failing fragments (no latex): each tried in its batch
	   and alone, however many, then no more runs however often they are
	   asked for */
	before = lines();
	char frag[100][24];
	const char *fp[100];
	for (int i = 0; i < 100; i++) snprintf(frag[i], sizeof frag[i], "NONE %d", i), fp[i] = frag[i];
	for (int round = 0; round < 1000 && lines() < before + 102; round++) {
		for (int i = 0; i < 100; i++) CHECK(image_latex(fp[i], strlen(fp[i]), "", 0, out) == NULL);
		CHECK(loop_once(100) == 0);
	}
	CHECK(lines() == before + 102);
	for (int round = 0; round < 20; round++) {
		for (int i = 0; i < 100; i++) CHECK(image_latex(fp[i], strlen(fp[i]), "", 0, out) == NULL);
		CHECK(loop_once(10) == 0);
	}
	CHECK(lines() == before + 102);
	/* every run's timeout cancelled when it ends: the loop's 16 timers free */
	static char slot[16];
	for (int i = 0; i < 16; i++) CHECK(loop_timer(nothing, &slot[i], 1000) == 0);
	for (int i = 0; i < 16; i++) loop_timer(nothing, &slot[i], -1);
	/* a fragment TeX never finishes is killed and not tried again */
	CHECK(image_latex("SPIN", 4, "", 0, out) == NULL);
	long long t0 = ms();
	wait_done();
	CHECK(ms() - t0 >= 9000);
	snprintf(d, sizeof d, "%s/spin.pid", dir);
	FILE *sp = fopen(d, "r");
	int pid = 0;
	CHECK(sp && fscanf(sp, "%d", &pid) == 1 && pid > 0);
	fclose(sp);
	for (long long end = ms() + 3000; kill(pid, 0) == 0;) { CHECK(ms() < end); CHECK(loop_once(100) == 0); }
	CHECK(image_latex("SPIN", 4, "", 0, out) == NULL && lines() == before + 103);
}

/* The wallpaper ($XDG_CONFIG_HOME/homeros/wallpaper): each pixel a fifth
   of the image's over bg; the part covering a window is its middle, cut to
   the window's aspect; the same pixels without decoding again until the
   file or bg changes; deleted, none */
static void wallpaper(void)
{
	char f[700];
	uint32_t bg = 0x1e1e2e;
	int w, h, src[4];
	unsigned v, v2;
	snprintf(f, sizeof f, "%s/homeros", dir);
	CHECK(mkdir(f, 0700) == 0 && setenv("XDG_CONFIG_HOME", dir, 1) == 0);
	snprintf(f, sizeof f, "%s/homeros/wallpaper", dir);
	CHECK(!image_wallpaper(30, 20, bg, &w, &h, src, &v));
	png(f, 30, 40);
	const uint32_t *px = image_wallpaper(30, 20, bg, &w, &h, src, &v);
	CHECK(px && w == 30 && h == 40);
	for (int i = 0; i < 30 * 40; i++) CHECK(px[i] == model(30, 40, bg, i % 30, i / 30, 51));
	static const int win[3][2] = { { 30, 20 }, { 15, 40 }, { 400, 300 } }, want[3][4] = { { 0, 10, 30, 20 }, { 7, 0, 15, 40 }, { 0, 9, 30, 22 } };
	unsigned long a0 = allocs;
	for (int t = 0; t < 3; t++) {
		CHECK(image_wallpaper(win[t][0], win[t][1], bg, &w, &h, src, &v2) == px && v2 == v);
		CHECK(src[0] == want[t][0] && src[1] == want[t][1] && src[2] == want[t][2] && src[3] == want[t][3]);
	}
	CHECK(allocs == a0);   /* not decoded again */
	uint32_t first = px[0];
	px = image_wallpaper(30, 20, 0, &w, &h, src, &v2);
	CHECK(px && v2 != v && px[0] != first);   /* another bg */
	png(f, 8, 8);
	px = image_wallpaper(30, 20, 0, &w, &h, src, &v);
	CHECK(px && v != v2 && w == 8 && h == 8);   /* another file */
	CHECK(unlink(f) == 0 && !image_wallpaper(30, 20, 0, &w, &h, src, &v));
}

/* image_line on an Org note: the link's picture, and Org's display
   fragments (syntax_latex) below the line they end on, rendered under the
   note's #+LATEX_HEADER; inline math stays text */
static void org_previews(void)
{
	char path[600], d[700], img[4096];
	CHECK(realpath("tests/test_image.png", img));
	snprintf(path, sizeof path, "%s/note.org", dir);
	char body[8192];
	int n = snprintf(body, sizeof body,
		"#+LATEX_HEADER: \\usepackage{zz}\n"   /* 0 */
		"[[file:%s]]\n"                        /* 1 */
		"inline $y$ stays, \\[w\\] not\n"      /* 2 */
		"$$x^2$$\n"                            /* 3 */
		"\\begin{equation}\n"                  /* 4 */
		"e = mc^2\n"                           /* 5 */
		"\\end{equation}\n", img);             /* 6 */
	Text *t = text_new(body, (size_t)n);
	Syntax *x = syntax_open(path, t);
	CHECK(t && x);
	size_t r1, r2;
	while (syntax_update(x, t, NULL, &r1, &r2) == 2) {}
	int k = image_line(t, x, path, 1, 40, 20, 8, 16, 0xcdd6f4, 0);
	CHECK(k > 0 && image_line(t, x, path, 1, 30, 20, 8, 16, 0xcdd6f4, 0) != k);   /* another box, another image */
	CHECK(image_line(t, x, path, 1, 40, 20, 8, 16, 0xcdd6f4, 0) == k);
	int before = lines();
	for (size_t l = 0; l < 7; l++)
		if (l != 1) CHECK(image_line(t, x, path, l, 40, 20, 8, 16, 0xcdd6f4, 0) == 0);
	wait_done();
	CHECK(lines() == before + 2);   /* one latex run: the three display fragments, not $y$ */
	snprintf(d, sizeof d, "%s/last.tex", dir);
	CHECK(holds(d, "\\usepackage{zz}") && holds(d, "$$x^2$$") && holds(d, "e = mc^2") && holds(d, "\\[w\\]") && !holds(d, "$y$"));
	for (size_t l = 0; l < 7; l++)
		CHECK((image_line(t, x, path, l, 40, 20, 8, 16, 0xcdd6f4, 0) > 0) == (l == 1 || l == 2 || l == 3 || l == 6));
	snprintf(d, sizeof d, "%s/ltximg", dir);   /* beside the note */
	CHECK(access(d, F_OK) == 0);
	/* another header: the fragments render again under it */
	size_t at = strlen("#+LATEX_HEADER: \\usepackage{");
	CHECK(!text_delete(t, at, 2) && !text_insert(t, at, "yy", 2));
	syntax_edit(x, t, at, 2, "yy", 2);
	while (syntax_update(x, t, NULL, &r1, &r2) == 2) {}
	CHECK(image_line(t, x, path, 3, 40, 20, 8, 16, 0xcdd6f4, 0) == 0);
	wait_done();
	snprintf(d, sizeof d, "%s/last.tex", dir);
	CHECK(holds(d, "\\usepackage{yy}") && image_line(t, x, path, 3, 40, 20, 8, 16, 0xcdd6f4, 0) > 0);
	/* an edit that keeps the line count ends the link's image (text_tick) */
	at = text_line_start(t, 1);
	CHECK(!text_delete(t, at, 1) && !text_insert(t, at, "(", 1));
	syntax_edit(x, t, at, 1, "(", 1);
	while (syntax_update(x, t, NULL, &r1, &r2) == 2) {}
	CHECK(image_line(t, x, path, 1, 40, 20, 8, 16, 0xcdd6f4, 0) == 0);
	syntax_free(x);
	text_free(t);
}

int main(void)
{
	CHECK(mkdtemp(dir));
	random_pngs();
	frame();
	keys();
	bad();
	scale_and_jpeg();
	svg();
	hasse();
	reuse();
	budget();
	latex();
	org_previews();
	wallpaper();
	char rm[700];
	snprintf(rm, sizeof rm, "rm -rf %s", dir);
	CHECK(system(rm) == 0);
	grid_free(&g);
	printf("test_image: ok\n");
	return 0;
}
