/* LaTeX previews (image.h's image_latex), batched as AUCTeX's preview-latex
   does: the fragments asked for until the loop next turns (a frame's) go to
   one latex run, each in a preview environment (preview.sty, tightpage)
   that makes it a page of its own, then dvisvgm draws every page as an SVG
   with its glyphs as paths (Org's dvisvgm process), which image_load
   rasterises at the cell size.  One run instead of one per fragment: 20
   fragments 275-335 ms against 7.4-8.1 s (measured, src/image/README.md);
   dvisvgm, not dvipng, which draws TikZ blank (measured).  An SVG is named
   by a hash of fragment and colour, so a render is never repeated and a
   stale one never shown.  A batch works under its own names (with the pid:
   two editors may render the same formula) and renames each SVG into place
   last, so the SVG a lookup sees is always whole (LatexRender.tla).  A batch
   that fails is not searched for its culprit: its fragments are tried again
   one at a time, and only one that fails alone is given up. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "file.h"
#include "image.h"
#include "loop.h"

/* BATCH: fragments in a run, a few screens' worth.  TIMEOUT: a fragment
   TeX never finishes (\loop\iftrue\repeat) is killed, so it does not hold
   the batch for good; ms, for each of latex and dvisvgm (a Hasse diagram
   in TikZ takes about a second) */
enum { BATCH = 64, TIMEOUT = 10000 };

static struct batch {
	FILE *tex;              /* being written; NULL once running or empty */
	int n, id, svg, alone;  /* svg: dvisvgm runs; alone: one fragment, tried alone */
	unsigned long long head, h[BATCH];   /* head: the preamble's hash */
	char dir[PATH_MAX - 64];   /* room for the names in it */
} b;
/* fragments of a failed batch (1: to be tried alone) and given up (2):
   all of them, or a screen of failing fragments (no latex installed) would
   start one run after another for ever, each failure asking for the frame
   that starts the next */
static struct bad { unsigned long long h; int k; } *bad;
static size_t nbad;

/* a fragment's SVG, dir/ltximg-<h>.svg, for h; else the batch's own
   files, dir/ltximg-<pid>.ext, and page p's, dir/ltximg-<pid>-<p>.ext */
static char *name(char *f, const char *dir, unsigned long long h, int p, const char *ext)
{
	if (h) snprintf(f, PATH_MAX, "%s/ltximg-%016llx.svg", dir, h);
	else if (p) snprintf(f, PATH_MAX, "%s/ltximg-%ld-%d.%s", dir, (long)getpid(), p, ext);
	else snprintf(f, PATH_MAX, "%s/ltximg-%ld.%s", dir, (long)getpid(), ext);
	return f;
}

static void stop(void *ctx) { proc_kill(*(int *)ctx); }

/* runs a tool in the batch's dir, under the timeout */
static int run(char **argv, ProcFn fn)
{
	if ((b.id = proc_spawn(argv, b.dir, fn, NULL)) < 0) return -1;
	proc_close(b.id);   /* TeX reads its input on an error: end it */
	loop_timer(stop, &b.id, TIMEOUT);
	return 0;
}

static void mark(unsigned long long h, int k)
{
	for (size_t i = 0; i < nbad; i++)
		if (bad[i].h == h) { bad[i].k = k; return; }
	struct bad *more = realloc(bad, (nbad + 1) * sizeof *bad);
	if (more) (bad = more)[nbad++] = (struct bad){ h, k };
}

static void step(void *ctx, int stream, const char *out, size_t n)
{
	char f[PATH_MAX], g[PATH_MAX], o[32];
	(void)ctx;
	(void)out;
	if (stream) return;
	if (!n && !b.svg) {   /* latex is done: dvisvgm, a page per fragment */
		snprintf(o, sizeof o, "ltximg-%ld-%%1p.svg", (long)getpid());   /* %p alone pads to the pages' width */
		char *argv[] = { "dvisvgm", "--no-fonts=1", "--exact-bbox", "-v0", "-p", "1-", "-o", o,
			strrchr(name(f, b.dir, 0, 0, "dvi"), '/') + 1, NULL };   /* run in dir */
		b.svg = 1;
		if (!run(argv, step)) return;
		n = 1;
	}
	loop_timer(stop, &b.id, -1);
	/* a page per fragment, or a fragment that ended its preview made more
	   and every one after it would show its neighbour's */
	FileId id;
	n = n || file_id(name(f, b.dir, 0, b.n + 1, "svg"), &id) || id.exists;
	/* each renamed into place, where a lookup finds another editor's
	   before this list */
	for (int i = 0; i < b.n; i++)
		if (n || rename(name(f, b.dir, 0, i + 1, "svg"), name(g, b.dir, b.h[i], 0, "svg")))
			mark(b.h[i], b.n > 1 ? 1 : 2);
	static const char *const ext[] = { "tex", "aux", "log", "dvi" };
	for (int i = 0; i < 4; i++) remove(name(f, b.dir, 0, 0, ext[i]));
	for (int i = 0; i <= b.n; i++) remove(name(f, b.dir, 0, i + 1, "svg"));
	b.n = b.svg = 0;
	core_changed = 1;
}

/* the loop turned: the batch is complete */
static void start(void *ctx)
{
	char f[PATH_MAX];
	(void)ctx;
	int err = fputs("\\end{document}\n", b.tex) < 0;
	err |= fclose(b.tex) != 0;
	b.tex = NULL;
	char *argv[] = { "latex", "-interaction=nonstopmode", "-halt-on-error", strrchr(name(f, b.dir, 0, 0, "tex"), '/') + 1, NULL };
	if (err || run(argv, step)) step(NULL, 0, NULL, 1);
}

/* FNV-1a over s[0, n) from h */
static unsigned long long fnv(unsigned long long h, const char *s, size_t n)
{
	for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211ULL;
	return h;
}

const char *image_latex(const char *tex, size_t n, const char *head, uint32_t fg, const char *dir)
{
	static char svg[PATH_MAX];
	char c[8];
	unsigned long long hh = fnv(14695981039346656037ULL, head, strlen(head)), h;
	int k = 0;
	h = fnv(fnv(hh, c, (size_t)snprintf(c, sizeof c, "%06X", (unsigned)(fg & 0xffffff))), tex, n);
	h += !h;   /* 0 names the batch's own files */
	if (strlen(dir) >= sizeof b.dir) return NULL;
	FileId id;
	if (!file_id(name(svg, dir, h, 0, "svg"), &id) && id.exists) return svg;
	for (size_t i = 0; i < nbad; i++)
		if (bad[i].h == h && (k = bad[i].k) == 2) return NULL;
	for (int i = 0; i < b.n; i++)
		if (b.h[i] == h) return NULL;   /* rendering */
	/* asked again when the batch is done (core_changed): one running, or
	   for another directory or preamble, full, or this one or its one must
	   go alone */
	if (b.n && (!b.tex || strcmp(b.dir, dir) || b.head != hh || b.n == BATCH || b.alone || k)) return NULL;
	if (!b.n) {
		strcpy(b.dir, dir);
		char f[PATH_MAX];
		file_mkdirs(name(f, dir, 0, 0, "tex"));
		if (!(b.tex = fopen(f, "w"))) {   /* not tried again at every frame */
			mark(h, 2);
			return NULL;
		}
		/* Org's default packages for formulas (org-latex-default-packages-alist),
		   then the note's own #+LATEX_HEADER lines */
		fprintf(b.tex, "\\documentclass{article}\n\\usepackage{amsmath,amssymb,xcolor}\n%s\n"
		        "\\usepackage[active,tightpage]{preview}\n\\pagestyle{empty}\n\\begin{document}\n", head);
		b.head = hh;
		loop_timer(start, NULL, 0);
	}
	b.alone = k;
	b.h[b.n++] = h;
	fprintf(b.tex, "\\begin{preview}\\color[HTML]{%s}%.*s\\end{preview}\n", c, (int)n, tex);
	return NULL;
}
