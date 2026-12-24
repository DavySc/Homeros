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
   that fails keeps none of its pages (a fragment before the error may have
   made two, shifting the rest): the fragments latex's log names go again
   alone, the others together, in parallel; one that fails alone is given
   up. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "file.h"
#include "image.h"
#include "loop.h"
#include "image_int.h"
#include "match.h"

/* BATCH: fragments in a run, a few screens' worth.  SLOTS: runs at once,
   a core each (the retries of a failed batch run side by side), and each
   holds one of the loop's 16 timers.  TIMEOUT: a fragment TeX never
   finishes (\loop\iftrue\repeat) is killed, so it does not hold its slot
   for good; ms, for each of latex and dvisvgm (a Hasse diagram in TikZ
   takes about a second) */
enum { BATCH = 64, SLOTS = 4, TIMEOUT = 10000 };

static struct batch {
	FILE *tex;              /* being written; NULL once running or empty */
	int n, id, svg;         /* svg: dvisvgm runs */
	int line[BATCH + 1];    /* the .tex line each fragment starts on, then \end{document}'s */
	long group;             /* its fragments' group (0: fragments never failed) */
	unsigned long long head, h[BATCH];   /* head: the preamble's hash */
	char dir[PATH_MAX - 64];   /* room for the names in it */
} b[SLOTS];
/* fragments of a failed batch: the group each goes again with (g > 0,
   only with its own), or given up (-1); all of them, or a screen of
   failing fragments (no latex installed) would start one run after another
   for ever, each failure asking for the frame that starts the next */
static struct bad { unsigned long long h; long g; } *bad;
static size_t nbad;
static long groups;
unsigned image_latex_ends;

/* the batch's own files, dir/ltximg-<pid>-<slot>.ext, and page pg's,
   dir/ltximg-<pid>-<slot>-<pg>.ext */
static char *name(char *f, const struct batch *p, int pg, const char *ext)
{
	if (pg) snprintf(f, PATH_MAX, "%s/ltximg-%ld-%d-%d.%s", p->dir, (long)getpid(), (int)(p - b), pg, ext);
	else snprintf(f, PATH_MAX, "%s/ltximg-%ld-%d.%s", p->dir, (long)getpid(), (int)(p - b), ext);
	return f;
}

/* a fragment's SVG, dir/ltximg-<h>.svg */
static char *svgname(char *f, const char *dir, unsigned long long h)
{
	snprintf(f, PATH_MAX, "%s/ltximg-%016llx.svg", dir, h);
	return f;
}

static void stop(void *ctx) { proc_kill(*(int *)ctx); }

static void step(void *ctx, int stream, const char *out, size_t n);

/* runs a tool in the batch's dir, under the timeout */
static int run(struct batch *p, char **argv)
{
	if ((p->id = proc_spawn(argv, p->dir, step, p)) < 0) return -1;
	proc_close(p->id);   /* TeX reads its input on an error: end it */
	loop_timer(stop, &p->id, TIMEOUT);
	return 0;
}

static void mark(unsigned long long h, long g)
{
	for (size_t i = 0; i < nbad; i++)
		if (bad[i].h == h) { bad[i].g = g; return; }
	struct bad *more = realloc(bad, (nbad + 1) * sizeof *bad);
	if (more) (bad = more)[nbad++] = (struct bad){ h, g };
}

/* marks in k the fragments latex's log has an error in ("l.<line>" under
   each): above 0 if any; -2 for an error in the preamble (all would fail), -1
   for one past the last fragment (one left open, a runaway argument: any
   of them) */
static int errors(struct batch *p, char *k)
{
	char f[PATH_MAX], *s = NULL;
	size_t n = 0;
	int m = 0;
	FileId id;
	file_load(name(f, p, 0, "log"), &s, &n, &id);
	for (size_t i = 0; m >= 0 && i + 3 < n; i++) {
		const char *q = s + i + 3;
		long l = s[i] == '\n' && s[i + 1] == 'l' && s[i + 2] == '.' ? match_num(&q, s + n) : -1;
		int j = 0;
		if (l < 0) continue;
		if (l < p->line[0] || l >= p->line[p->n]) { m = l < p->line[0] ? -2 : -1; break; }
		while (p->line[j + 1] <= l) j++;
		m++;
		k[j] = 1;
	}
	free(s);
	return m;
}

static void step(void *ctx, int stream, const char *out, size_t n)
{
	struct batch *p = ctx;
	char f[PATH_MAX], g[PATH_MAX], o[48], k[BATCH] = { 0 };
	int e = 0;
	(void)out;
	if (stream) return;
	if (!p->svg && n) e = errors(p, k);
	else if (!p->svg) {   /* latex is done: dvisvgm, a page per fragment */
		snprintf(o, sizeof o, "ltximg-%ld-%d-%%1p.svg", (long)getpid(), (int)(p - b));   /* %p alone pads to the pages' width */
		char *argv[] = { "dvisvgm", "--no-fonts=1", "--exact-bbox", "-v0", "-p", "1-", "-o", o,
			strrchr(name(f, p, 0, "dvi"), '/') + 1, NULL };   /* run in dir */
		p->svg = 1;
		if (!run(p, argv)) return;
		n = 1;
	}
	loop_timer(stop, &p->id, -1);
	/* a page per fragment, or one made more or none (an \iffalse left
	   open) and every one after it would show its neighbour's */
	FileId id;
	n = n || file_id(name(f, p, p->n, "svg"), &id) || !id.exists || file_id(name(f, p, p->n + 1, "svg"), &id) || id.exists;
	/* each renamed into place, where a lookup finds another editor's
	   before this list; a failure's fragments go again: those latex named
	   each alone, the rest together; each alone when it named none */
	long rest = ++groups;
	for (int i = 0; i < p->n; i++)
		if (n || rename(name(f, p, i + 1, "svg"), svgname(g, p->dir, p->h[i])))
			mark(p->h[i], p->n == 1 || e == -2 ? -1 : e <= 0 || k[i] ? ++groups : rest);
	static const char *const ext[] = { "tex", "aux", "log", "dvi" };
	for (int i = 0; i < 4; i++) file_remove(name(f, p, 0, ext[i]));
	for (int i = 0; i <= p->n; i++) file_remove(name(f, p, i + 1, "svg"));
	p->n = p->svg = 0;
	core_changed = 1;
	image_latex_ends++;
}

/* the loop turned: the batches are complete.  Not -halt-on-error: the log
   names every fragment in error, not only the first */
static void start(void *ctx)
{
	char f[PATH_MAX];
	(void)ctx;
	for (struct batch *p = b; p < b + SLOTS; p++) {
		if (!p->tex) continue;
		int err = fputs("\\end{document}\n", p->tex) < 0;
		err |= fclose(p->tex) != 0;
		p->tex = NULL;
		char *argv[] = { "latex", "-interaction=nonstopmode", strrchr(name(f, p, 0, "tex"), '/') + 1, NULL };
		if (err || run(p, argv)) step(p, 0, NULL, 1);
	}
}

unsigned long long image_fnv(unsigned long long h, const void *s, size_t n)
{
	for (size_t i = 0; i < n; i++) h = (h ^ ((const unsigned char *)s)[i]) * 1099511628211ULL;
	return h;
}

/* newlines in s[0, n) */
static int lines(const char *s, size_t n)
{
	int k = 0;
	for (size_t i = 0; i < n; i++) k += s[i] == '\n';
	return k;
}

const char *image_latex(const char *tex, size_t n, const char *head, uint32_t fg, const char *dir)
{
	static char svg[PATH_MAX];
	char c[8];
	unsigned long long hh = image_fnv(14695981039346656037ULL, head, strlen(head));
	unsigned long long h = image_fnv(image_fnv(hh, c, (size_t)snprintf(c, sizeof c, "%06X", (unsigned)fg)), tex, n);
	long g = 0;
	if (strlen(dir) >= sizeof b->dir) return NULL;
	FileId id;
	if (!file_id(svgname(svg, dir, h), &id) && id.exists) return svg;
	for (size_t i = 0; i < nbad; i++)
		if (bad[i].h == h && (g = bad[i].g) < 0) return NULL;
	/* the open batch of its directory, preamble and group, else a free
	   slot; else asked again when a batch is done (core_changed) */
	struct batch *p = NULL;
	for (struct batch *q = b; q < b + SLOTS; q++) {
		for (int i = 0; i < q->n; i++)
			if (q->h[i] == h) return NULL;   /* rendering */
		if (q->n ? q->tex && !strcmp(q->dir, dir) && q->head == hh && q->group == g && q->n < BATCH : !p) p = q;
	}
	if (!p) return NULL;
	if (!p->n) {
		strcpy(p->dir, dir);
		char f[PATH_MAX];
		file_mkdirs(name(f, p, 0, "tex"));
		if (!(p->tex = fopen(f, "w"))) {   /* not tried again at every frame */
			mark(h, -1);
			return NULL;
		}
		/* Org's default packages for formulas (org-latex-default-packages-alist),
		   then the note's own #+LATEX_HEADER lines */
		fprintf(p->tex, "\\documentclass{article}\n\\usepackage{amsmath,amssymb,xcolor}\n%s\n"
		        "\\usepackage[active,tightpage]{preview}\n\\begin{document}\n", head);
		p->line[0] = 6 + lines(head, strlen(head));
		p->head = hh;
		p->group = g;
		loop_timer(start, NULL, 0);
	}
	p->line[p->n + 1] = p->line[p->n] + 1 + lines(tex, n);
	p->h[p->n++] = h;
	fprintf(p->tex, "\\begin{preview}\\setcounter{equation}{0}\\color[HTML]{%s}%.*s\\end{preview}\n", c, (int)n, tex);
	return NULL;
}
