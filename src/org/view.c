/* The agenda buffer (SPC o a, :OrgAgenda): org_agenda's text over every
   .org file under ~/org, as Davy's kittymax shows Org's *Org Agenda*, and
   its keys (org-agenda-mode-map's, kitty-org.el's choice): f and b a span
   later and earlier, . today, vd and vw a day or a week, r again, RET the
   entry here (org-agenda-switch-to), TAB in another window
   (org-agenda-goto), q away (org-agenda-quit buries the buffer). */
#include "core.h"
#include "date.h"
#include "file.h"
#include "keys.h"
#include "org.h"
#include "str.h"
#include "text.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
	int nr;              /* its buffer, 0 none */
	int key, span;       /* org_agenda's key; 7 or 1 days for a and d */
	long day;            /* the day shown first (today's week's Monday for a) */
	char match[256];
	char **path;         /* the files of the last fill, for RET */
	int npath, vpend;    /* vpend: v typed, a d or w to follow */
	const OrgAt *at;     /* each line's entry, from org_agenda */
	size_t lines;
} A;

/* kitty-org-agenda-files: directory-files-recursively "\\.org\\'" with hidden
   directories pruned, a directory's subdirectories' files before its own;
   an unreadable directory has none (file-accessible-directory-p) */
typedef struct { Str dir; int files, oom; } Walk;
static int seen(void *ctx, const char *name, int kind);
static int walk(Walk *w)
{
	int was = w->files, r;
	w->files = 0, r = file_list(w->dir.s, seen, w);
	if (!w->oom) w->files = 1, r |= file_list(w->dir.s, seen, w);
	w->files = was;
	return r;
}
static int seen(void *ctx, const char *name, int kind)
{
	Walk *w = ctx;
	size_t k = strlen(name), at = w->dir.n;
	if (kind == 2 || (kind == 1) == w->files || (kind == 1 && name[0] == '.')) return 0;
	if (!kind && !(k >= 4 && name[k - 4] == '.' && strchr("oO", name[k - 3]) && strchr("rR", name[k - 2]) && strchr("gG", name[k - 1]))) return 0;
	if (str_addz(&w->dir, "/") || str_addz(&w->dir, name)) return w->oom = 1, -1;
	if (kind) walk(w);
	else {
		char **v = realloc(A.path, (size_t)(A.npath + 1) * sizeof *v);
		if (v) A.path = v;
		if (!v || !(v[A.npath] = strdup(w->dir.s))) w->oom = 1;
		else A.npath++;
	}
	w->dir.n = at, w->dir.s[at] = 0;
	return w->oom ? -1 : 0;
}

/* the text of path: its buffer's when one is open (Org reads the visiting
   buffer), else the file's with dos line ends dropped as the buffer would */
static char *text_of(Editor *e, const char *path, size_t *n)
{
	char full[PATH_MAX];
	int ok = !file_full(path, full);
	for (Buf *b = e->bufs; ok && b; b = b->next)
		if (b->full && !strcmp(b->full, full)) {
			char *s = malloc(text_len(b->text) + 1);
			if (s) *n = text_read(b->text, 0, s, text_len(b->text));
			return s;
		}
	char *s;
	FileId id;
	if (file_load(path, &s, n, &id)) return NULL;
	file_eol(s, n);
	return s;
}

static void free_paths(void)
{
	for (int i = 0; i < A.npath; i++) free(A.path[i]);
	free(A.path);
	A.path = NULL, A.npath = 0;
}

/* org-agenda-redo: the files read again (notes come and go) and the view
   made; the cursor stays, or with today >= 0 goes to today's date line,
   where org-agenda-list leaves point */
static int fill(Editor *e, long today)
{
	const char *home = file_home();
	Walk w = { { 0 }, 0, 0 };
	free_paths();
	int r = !*home || str_addz(&w.dir, home) || str_addz(&w.dir, "/org") ? -1 : walk(&w);
	str_free(&w.dir);
	OrgFile *f = r ? NULL : calloc((size_t)A.npath + 1, sizeof *f);
	int nf = 0;
	for (int i = 0; i < A.npath; i++)
		if (f && (f[nf].s = text_of(e, A.path[i], &f[nf].n))) f[nf].name = A.path[i], A.path[nf++] = A.path[i];
		else free(A.path[i]);
	A.npath = nf;
	size_t len = 0;
	const char *t = f ? org_agenda(f, nf, A.key == 'a' && A.span == 1 ? 'd' : A.key, A.match, A.day, date_now(), &len, &A.at, &A.lines) : NULL;
	const char *why = r && !w.oom ? "Org: ~/org could not be read" : !f ? "E342: Out of memory" : "Org: the agenda failed";
	for (int i = 0; i < nf; i++) free((void *)f[i].s);
	free(f);
	Buf *b = core_buf_find(e, A.nr);
	if (!t) {   /* the buffer emptied, so no line points into the files no longer listed */
		A.lines = 0;
		if (b) core_buf_fill(e, b, "", 0, 0);
		core_msg(e, why);
		return -1;
	}
	/* the day lines: the ones not indented after the first */
	size_t line = SIZE_MAX, l = 0, k = 0;
	for (const char *p = t, *z = t + len, *q; A.key == 'a' && today >= A.day && today < A.day + A.span && p < z; p = q ? q + 1 : z, l++)
		if ((q = memchr(p, '\n', (size_t)(z - p)), p > t) && *p != ' ' && *p != '\n' && k++ == (size_t)(today - A.day)) { line = l; break; }
	if (b) core_buf_fill(e, b, t, len, line);
	return 0;
}

int org_agenda_open(Editor *e, int key, const char *match)
{
	if (!key || !strchr("adtmM", key)) { core_msg(e, "Org: agenda keys are a, d, t, m and M"); return -1; }
	if ((key == 'm' || key == 'M') && !(match && match[strspn(match, " \t")])) { core_msg(e, "Org: a match is needed"); return -1; }
	if (match && strlen(match) >= sizeof A.match) { core_msg(e, "Org: the match is too long"); return -1; }
	long today = date_fdiv(date_now(), 1440);
	A.key = key == 'd' ? 'a' : key, A.span = key == 'd' ? 1 : 7, A.vpend = 0;
	A.day = key == 'd' ? today : today - (((today + 3) % 7 + 7) % 7);   /* org-agenda-start-on-weekday 1 */
	snprintf(A.match, sizeof A.match, "%s", match ? match : "");
	if (!core_buf_find(e, A.nr) ? core_edit_file(e, "", 0) : core_buf_goto(e, A.nr)) return -1;
	A.nr = e->buf->nr;
	e->buf->nomodifiable = e->buf->nonumber = 1;
	e->buf->status = "*Org Agenda*";
	return fill(e, today);
}

/* RET and TAB: the entry's file at its marker */
static int go(Editor *e, int other)
{
	size_t l = e->win->line;
	if (l >= A.lines || A.at[l].file < 0) { core_msg(e, "Not on an entry"); return 1; }
	if ((other && core_split(e, 0, 0)) || core_edit_file(e, A.path[A.at[l].file], 0)) return 1;
	size_t p = A.at[l].pos, ln = text_line_of(e->buf->text, p);
	core_goto(e, ln, p - text_line_start(e->buf->text, ln));
	return 1;
}

int org_agenda_key(Editor *e, int key)
{
	if (!A.nr || e->buf->nr != A.nr || e->mode != MODE_NORMAL || e->ks.visual) return 0;
	if (A.vpend) {
		A.vpend = 0;
		if (key != 'd' && key != 'w') return 1;
		long today = date_fdiv(date_now(), 1440), d = A.day <= today && today < A.day + A.span ? today : A.day;
		A.span = key == 'd' ? 1 : 7;
		A.day = key == 'd' ? d : d - (((d + 3) % 7 + 7) % 7);
		return fill(e, -1), 1;
	}
	switch (A.key == 'a' ? key : key == 'r' || key == 'q' || key == KEY_ENTER || key == KEY_TAB ? key : 0) {
	case 'f': case 'b': A.day += key == 'f' ? A.span : -A.span; return fill(e, -1), 1;
	case '.': return org_agenda_open(e, A.span == 1 ? 'd' : 'a', NULL), 1;
	case 'v': A.vpend = 1; return 1;
	case 'r': return fill(e, -1), 1;
	case 'q': return core_buf_alt(e), 1;
	case KEY_ENTER: case KEY_TAB: return go(e, key == KEY_TAB);
	}
	return 0;
}
