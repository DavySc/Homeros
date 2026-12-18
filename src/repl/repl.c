/* A language's session (repl.h): the interactions buffer, its input after
   the last prompt, output landing around what is being typed, error
   locations, Run, Enter and Ctrl-C.  What a language sends and how it
   reads its output is its own (racket.c, bqn.c). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "repl.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "syntax.h"
#include "text.h"
#include "tools.h"
#include "undo.h"

static Repl *const all[] = { &racket_repl, &bqn_repl };
#define N ((int)(sizeof all / sizeof *all))
static Editor *E;

static Buf *ibuf(const Repl *s) { return s->nr ? core_buf_find(E, s->nr) : NULL; }

/* the session whose interactions or language b is */
static Repl *of(const Buf *b)
{
	for (int i = 0; i < N; i++) if (all[i]->is(b) || (all[i]->nr && all[i]->nr == b->nr)) return all[i];
	return NULL;
}

/* the Run's error in its file, over the colours, as DrRacket's pink */
static void efaces(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	Repl *s = all[0];   /* by the file Run last, not of(): no file type asked a line */
	if (b->syn) syntax_faces(b->syn, a, z, f);
	else memset(f, FACE_NONE, z - a);
	for (int i = 1; i < N && s->src != b->nr; i++) s = all[i];
	if (!s->hl || b->nr != s->src || undo_seq(b->undo) != s->seq) return;
	size_t ea = (size_t)s->loc[0].pos, ez = ea + (size_t)s->loc[0].span;
	for (size_t i = ea > a ? ea : a; i < z && i < ez; i++) f[i - a] = FACE_DIAG_UNDER_ERROR;
}

/* Output at the end, as one undo step.  The core's buffers end in a line
   break, and output ends in one of ours, which the next output goes
   before: after a prompt or a program's "Enter a number: " it ends that
   line, after a line break it is an empty line where typing goes (a key
   typed on the output's last line would come before the input); the
   blanks of the line Enter left (2) go too.  Once something is typed after
   the input's start, or a prompt waits, output goes before that line
   instead, as DrRacket's does, until Enter: the input stays whole. */
void repl_put(Repl *s, const char *t, size_t n)
{
	Buf *b = ibuf(s);
	if (!b || !n) return;
	size_t z = text_len(b->text), l = text_line_start(b->text, text_lines(b->text) - 1), a = z - !!s->open;
	if (s->in > a) s->in = a;
	char w[256];
	size_t k = a - s->in < sizeof w ? text_read(b->text, s->in, w, a - s->in) : sizeof w;
	while (k && (w[k - 1] == ' ' || w[k - 1] == '\t' || w[k - 1] == '\n')) k--;
	size_t li = text_line_start(b->text, text_line_of(b->text, s->in));
	if (s->pr == SIZE_MAX && (k || (s->done >= s->sent && s->in > li))) s->pr = li, s->po = 0;
	int nl = t[n - 1] == '\n';
	s->txt.n = 0;
	if (s->pr != SIZE_MAX) {
		size_t up = core_lines(E) - E->win->line, col = E->win->col;
		if (str_add(&s->txt, t, n - (nl && s->po)) || (!nl && !s->po && str_add(&s->txt, "\n", 1))
		    || core_buf_edit(E, b, s->pr, 0, s->txt.s, s->txt.n)) return;
		s->pr += n, s->po = !nl, s->in += s->txt.n;
		if (E->buf == b) core_goto(E, core_lines(E) - up, col);   /* the cursor stays in the input */
		return;
	}
	if (s->open == 2 && l == s->in) a = l;   /* only blanks after Enter */
	if (str_add(&s->txt, t, n) || (a == z && str_add(&s->txt, "\n", 1))) return;
	if (core_buf_edit(E, b, a, a < z ? z - 1 - a : 0, s->txt.s, s->txt.n)) return;
	s->open = 1;
	/* input is typed after it, from before the prompt's trailing blank,
	   which Esc takes away as an unused autoindent's (stop_insert()) */
	size_t sp = 0;
	while (!nl && sp < n && t[n - 1 - sp] == ' ') sp++;
	s->in = text_len(b->text) - 1 - sp;
	/* the cursor after the prompt as soon as it is there, so a key typed
	   next lands after it */
	if (E->buf == b && E->win->line + 1 >= core_lines(E)) core_goto(E, core_lines(E) - 1, SIZE_MAX);
}

void repl_loc(Repl *s, const char *path, size_t n, long line, long col, long pos, long span)
{
	Buf *b = ibuf(s), *f = core_buf_find(E, s->src);
	if (!b || line < 1 || col < 0 || span < 0) return;
	ReplLoc l = { text_lines(b->text) - !!s->open, s->a.n, line, col, pos, span };   /* the line output goes to next */
	if (s->nloc == s->cap) {
		size_t c = s->cap ? 2 * s->cap : 16;
		ReplLoc *q = realloc(s->loc, c * sizeof *q);
		if (!q) return;
		s->loc = q, s->cap = c;
	}
	if (str_add(&s->a, path, n) || str_add(&s->a, "", 1)) return;
	s->loc[s->nloc++] = l;
	if (s->nloc > 1 || !f || !f->full || strcmp(f->full, s->a.s + l.file)) return;
	if (pos < 0) s->loc[0].pos = (long)text_line_start(f->text, (size_t)line - 1) + col;
	s->hl = 1, s->seq = undo_seq(f->undo), core_changed = 1;
}

static void out(void *ctx, int stream, const char *t, size_t n)
{
	Repl *s = all[(intptr_t)ctx % N];
	if ((intptr_t)ctx / N != s->gen) return;
	if (stream) { s->out(s, stream, t, n); return; }
	char m[64];
	s->proc = -1, s->done = s->sent, s->skip = 0, s->rec.n = 0;
	repl_put(s, m, (size_t)snprintf(m, sizeof m, "\n%s exited with code %d\n", s->name, (int)n));
}

int repl_spawn(Repl *s, char *const argv[])
{
	int i = 0;
	while (all[i] != s) i++;
	s->gen++, s->rec.n = 0, s->sent = s->done = 0;
	if ((s->proc = proc_spawn(argv, NULL, out, (void *)(intptr_t)(s->gen * N + i))) >= 0) return 0;
	core_msg(E, "%s: cannot run %s", s->name, argv[0]);
	return -1;
}

/* the interactions in a window below (go 0), or hidden when shown (go -1);
   the cursor stays */
static int show(Repl *s, int go)
{
	if (core_below(E, &s->nr, go)) return -1;
	Buf *b = ibuf(s);
	b->nonumber = b->nofile = 1;
	return 0;
}

static int run(Repl *s, Buf *f)
{
	if (core_write(E, f, 0) || (s->proc < 0 && s->start(s)) || show(s, 0)) return -1;
	Buf *b = ibuf(s);
	if (text_len(b->text) > 1 && core_buf_edit(E, b, 0, text_len(b->text) - 1, "", 0)) return -1;   /* one empty line, its break ours */
	s->src = f->nr, s->in = 0, s->pr = SIZE_MAX, s->open = text_len(b->text) > 0, s->nloc = s->a.n = 0, s->hl = 0;
	if (!f->faces) f->faces = efaces;
	core_changed = 1;
	return s->run(s, f);
}

/* Enter on a location line: that place, in the window above */
static int jump(Repl *s)
{
	for (size_t i = 0; i < s->nloc; i++) {
		if (s->loc[i].at != E->win->line) continue;
		LspLoc l = { .path = s->a.s + s->loc[i].file, .line = (size_t)s->loc[i].line - 1, .col = (size_t)s->loc[i].col };
		if (!core_win_goto(E, 'p', 1) || !core_split(E, 0, 0)) tools_locs(E, &l, 1, 0);
		return 1;
	}
	return 0;
}

int repl_key(Editor *e, int key)
{
	if (key != KEY_F5 && key != KEY_CTRL_C && key != KEY_ENTER && key != 'K') return 0;
	E = e;
	Repl *s = of(e->buf);
	if (!s) return 0;
	if (key == 'K') return e->mode == MODE_NORMAL && s->help && s->help(e);
	Buf *b = ibuf(s);
	int in = b && e->buf == b;
	if (key == KEY_F5) {
		Buf *f = in ? core_buf_find(e, s->src) : e->buf;
		if (f) run(s, f);
		return 1;
	}
	if (key == KEY_CTRL_C) return s->proc >= 0 && s->sent > s->done && s->brk(s);
	if (!in || e->ks.pending) return 0;
	if (e->mode == MODE_NORMAL) return jump(s);
	if (e->mode != MODE_INSERT || s->proc < 0) return 0;
	size_t at = text_line_start(b->text, e->win->line) + e->win->col, z = text_len(b->text);
	/* u took the prompt away: the input is the last line */
	if (s->in >= z) s->in = text_line_start(b->text, text_lines(b->text) - 1);
	if (at < s->in) return 0;
	keys_feed(e, KEY_ENTER, 0);
	s->open = 2;
	z = text_line_start(b->text, text_lines(b->text) - 1);   /* to the line Enter made */
	char *t = malloc(z - s->in + 1);
	if (!t) return 1;
	text_read(b->text, s->in, t, z - s->in);
	if (s->eval(s, t, z - s->in)) core_msg(e, "%s: the process is gone", s->name);
	s->in = z, s->pr = SIZE_MAX;
	free(t);
	return 1;
}

int repl_interactions(Editor *e)
{
	E = e;
	Repl *s = of(e->buf);
	if (!s) return 1;
	if (!ibuf(s)) { core_msg(e, "%s: no interactions yet (F5 runs the file)", s->name); return -1; }
	return show(s, -1);
}

void repl_free(void)
{
	for (int i = 0; i < N; i++)
		if (all[i]->proc >= 0) proc_kill(all[i]->proc), all[i]->proc = -1;
}
