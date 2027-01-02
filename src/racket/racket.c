/* Racket's Run and interactions (racket.h).  The bridge (bridge.c) gets
   its program on the racket process's stdin, then one command per Run,
   Enter and Ctrl-C; its stdout is the interactions' text, with records
   (NUL, a letter, tab-split fields, a newline) for where commands are done
   and where errors point and Runs start (Racket.tla). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "racket.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "match.h"
#include "str.h"
#include "syntax.h"
#include "text.h"
#include "tools.h"
#include "undo.h"

extern const char racket_bridge[];

/* a location the interactions printed: on line at, the file's line from 1,
   byte column and offset */
typedef struct { size_t at, file; long line, col, pos, span; } Loc;

static struct {
	Editor *e;
	int proc, gen;         /* the bridge (-1 none), its generation (an old one's output is dropped) */
	int nr, src;           /* the interactions buffer, the buffer last Run (0 none) */
	long sent, done;       /* commands sent, and done as far as the bridge said (Racket.tla) */
	long skip;             /* the Run whose start the bridge has not reported: output before it is the last program's */
	size_t in;             /* the interactions' input: from here, after the last prompt */
	int inrec;             /* the bytes coming are a record's */
	int open;              /* the text's last line break is ours (1), or its whole last line, blanks after Enter (2) */
	size_t pr; int po;     /* where output goes before the input (SIZE_MAX: at the end), and whether the break there is ours */
	Str rec, a, out;       /* the record so far; the arena of the locations' paths; put()'s text */
	Loc *loc; size_t nloc, cap;
	int hl;                /* loc[0] is in the Run's file: drawn as an error until it changes */
	unsigned long seq;     /* the file's undo_seq then */
} R = { .proc = -1, .pr = SIZE_MAX };

static Buf *ibuf(void) { return R.nr ? core_buf_find(R.e, R.nr) : NULL; }

int racket_buf(const Buf *b)
{
	const char *f = b->path ? syntax_filetype(b->path, NULL) : NULL;
	return f && !strcmp(f, "racket");
}

/* the Run's error in its file, over the colours, as DrRacket's pink */
static void efaces(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	if (b->syn) syntax_faces(b->syn, a, z, f);
	else memset(f, FACE_NONE, z - a);
	if (!R.hl || b->nr != R.src || undo_seq(b->undo) != R.seq) return;
	size_t ea = (size_t)R.loc[0].pos, ez = ea + (size_t)R.loc[0].span;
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
static void put(Buf *b, const char *s, size_t n)
{
	size_t z = text_len(b->text), l = text_line_start(b->text, text_lines(b->text) - 1), a = z - !!R.open;
	if (!n) return;
	if (R.in > a) R.in = a;
	char t[256];
	size_t k = a - R.in < sizeof t ? text_read(b->text, R.in, t, a - R.in) : sizeof t;
	while (k && (t[k - 1] == ' ' || t[k - 1] == '\t' || t[k - 1] == '\n')) k--;
	size_t li = text_line_start(b->text, text_line_of(b->text, R.in));
	if (R.pr == SIZE_MAX && (k || (R.done >= R.sent && R.in > li))) R.pr = li, R.po = 0;
	int nl = s[n - 1] == '\n';
	R.out.n = 0;
	if (R.pr != SIZE_MAX) {
		size_t up = core_lines(R.e) - R.e->win->line, col = R.e->win->col;
		if (str_add(&R.out, s, n - (nl && R.po)) || (!nl && !R.po && str_add(&R.out, "\n", 1))
		    || core_buf_edit(R.e, b, R.pr, 0, R.out.s, R.out.n)) return;
		R.pr += n, R.po = !nl, R.in += R.out.n;
		if (R.e->buf == b) core_goto(R.e, core_lines(R.e) - up, col);   /* the cursor stays in the input */
		return;
	}
	if (R.open == 2 && l == R.in) a = l;   /* only blanks after Enter */
	if (str_add(&R.out, s, n) || (a == z && str_add(&R.out, "\n", 1))) return;
	if (core_buf_edit(R.e, b, a, a < z ? z - 1 - a : 0, R.out.s, R.out.n)) return;
	R.open = 1;
	/* input is typed after it, from before the prompt's trailing blank,
	   which Esc takes away as an unused autoindent's (stop_insert()) */
	size_t sp = 0;
	while (!nl && sp < n && s[n - 1 - sp] == ' ') sp++;
	R.in = text_len(b->text) - 1 - sp;
	/* the cursor after the prompt as soon as it is there, so a key typed
	   next lands after it */
	if (R.e->buf == b && R.e->win->line + 1 >= core_lines(R.e)) core_goto(R.e, core_lines(R.e) - 1, SIZE_MAX);
}

static void record(char *s, size_t n)
{
	Buf *b = ibuf();
	const char *p = s + 1, *e = s + n;
	if (*s == 'r') {
		if (match_num(&p, e) == R.skip) R.skip = 0;
		return;
	}
	if (*s == 'i' || *s == 'm') {
		long k = match_num(&p, e);
		if (k > R.done) R.done = k;   /* m: not whole expressions yet, the input goes on */
		return;
	}
	char *t = memchr(s, '\t', n);
	if (*s != 'e' || !t || !b || R.skip) return;
	Loc l = { .at = text_lines(b->text) - !!R.open, .file = R.a.n };   /* the line output goes to next */
	p = t + 1;
	long *v[] = { &l.line, &l.col, &l.pos, &l.span };
	for (int i = 0; i < 4; i++) {
		if (i && *p++ != '\t') return;
		*v[i] = match_num(&p, e);
		if (*v[i] < 0) return;
	}
	if (R.nloc == R.cap) {
		size_t c = R.cap ? 2 * R.cap : 16;
		Loc *q = realloc(R.loc, c * sizeof *q);
		if (!q) return;
		R.loc = q, R.cap = c;
	}
	if (str_add(&R.a, s + 1, (size_t)(t - s - 1)) || str_add(&R.a, "", 1)) return;
	R.loc[R.nloc++] = l;
	Buf *f = core_buf_find(R.e, R.src);
	if (R.nloc == 1 && f && f->full && !strcmp(f->full, R.a.s + l.file))
		R.hl = 1, R.seq = undo_seq(f->undo), core_changed = 1;
}

static void out(void *ctx, int stream, const char *s, size_t n)
{
	Buf *b = ibuf();
	if ((intptr_t)ctx != R.gen) return;
	if (!stream) {
		char t[64];
		R.proc = -1, R.done = R.sent, R.inrec = 0, R.skip = 0;
		if (b) put(b, t, (size_t)snprintf(t, sizeof t, "\nracket exited with code %d\n", (int)n));
		return;
	}
	for (size_t i = 0, k; i < n; i += k) {
		const char *z = memchr(s + i, R.inrec ? '\n' : 0, n - i);
		k = z ? (size_t)(z - s) - i : n - i;
		if (R.inrec || stream == 2) {   /* racket's own errors are text */
			if (stream == 2) { if (b) put(b, s + i, n - i); return; }
			if (str_add(&R.rec, s + i, k)) R.rec.n = 0;
			if (z) { R.inrec = 0; if (R.rec.n) record(R.rec.s, R.rec.n); R.rec.n = 0; }
		} else {
			if (b && !R.skip) put(b, s + i, k);
			R.inrec = !!z;
		}
		k += !!z;
	}
}

/* cmd with s as a Racket string and the next command's number */
static int send(const char *cmd, const char *s, size_t n)
{
	Str q = { 0 };
	int r = str_addf(&q, "(%s \"", cmd);
	for (size_t i = 0; i < n && !r; i++) {
		if (s[i] == '"' || s[i] == '\\') r = str_add(&q, "\\", 1);
		r = r || str_add(&q, s + i, 1);
	}
	if (!r) r = str_addf(&q, "\" %ld)\n", R.sent + 1);
	if (!r && !(r = proc_write(R.proc, q.s, q.n))) R.sent++;
	str_free(&q);
	return r;
}

/* the interactions in a window below (go 0), or hidden when shown (go -1);
   the cursor stays */
static int show(int go)
{
	static ToolPane pane = { .how = 'j' };
	if (core_pane(R.e, &R.nr, &pane, go)) return -1;
	ibuf()->nomodifiable = 0;   /* an expression is typed at its prompt */
	return 0;
}

static int run(Buf *f)
{
	Editor *e = R.e;
	if (core_write(e, f, 0)) return -1;
	if (R.proc < 0) {
		char *argv[] = { "racket", "-l", "racket/base", "-e", "(eval (read))", NULL };
		R.gen++, R.inrec = 0, R.rec.n = 0, R.sent = R.done = 0;
		if ((R.proc = proc_spawn(argv, NULL, out, (void *)(intptr_t)R.gen)) < 0) { core_msg(e, "racket: cannot run racket"); return -1; }
		if (proc_write(R.proc, racket_bridge, strlen(racket_bridge))) return -1;
	}
	core_unzoom(e);
	if (show(0)) return -1;
	Buf *b = ibuf();
	if (text_len(b->text) > 1 && core_buf_edit(e, b, 0, text_len(b->text) - 1, "", 0)) return -1;   /* one empty line, its break ours */
	R.src = f->nr, R.in = 0, R.pr = SIZE_MAX, R.open = text_len(b->text) > 0, R.nloc = R.a.n = 0, R.hl = 0;
	if (!f->faces) f->faces = efaces;
	core_changed = 1;
	R.skip = R.sent + 1;   /* the number send() gives it */
	return send("run", f->full, strlen(f->full));
}

/* Enter on a location line: that place, in the window above */
static int jump(void)
{
	Editor *e = R.e;
	for (size_t i = 0; i < R.nloc; i++) {
		if (R.loc[i].at != e->win->line) continue;
		LspLoc l = { .path = R.a.s + R.loc[i].file, .line = (size_t)R.loc[i].line - 1, .col = (size_t)R.loc[i].col };
		if (!core_win_goto(e, 'p', 1) || !core_split(e, 0, 0)) tools_locs(e, &l, 1, 0);
		return 1;
	}
	return 0;
}

int racket_key(Editor *e, int key)
{
	if (key != KEY_F5 && key != KEY_CTRL_C && key != KEY_ENTER) return 0;
	R.e = e;
	Buf *b = ibuf();
	int in = b && e->buf == b;
	if (!in && !racket_buf(e->buf)) return 0;
	if (key == KEY_F5) {
		Buf *f = in ? core_buf_find(e, R.src) : e->buf;
		if (f) run(f);
		return 1;
	}
	if (key == KEY_CTRL_C) return R.proc >= 0 && R.sent > R.done && !proc_write(R.proc, "(break)\n", 8);
	if (!in || e->ks.pending) return 0;
	if (e->mode == MODE_NORMAL) return jump();
	if (e->mode != MODE_INSERT || R.proc < 0) return 0;
	size_t at = text_line_start(b->text, e->win->line) + e->win->col, z = text_len(b->text);
	/* u took the prompt away: the input is the last line */
	if (R.in >= z) R.in = text_line_start(b->text, text_lines(b->text) - 1);
	if (at < R.in) return 0;
	keys_feed(e, KEY_ENTER, 0);
	R.open = 2;
	z = text_line_start(b->text, text_lines(b->text) - 1);   /* to the line Enter made */
	char *s = malloc(z - R.in + 1);
	if (!s) return 1;
	text_read(b->text, R.in, s, z - R.in);
	if (send("eval", s, z - R.in)) core_msg(e, "racket: the bridge is gone");
	R.in = z, R.pr = SIZE_MAX;
	free(s);
	return 1;
}

int racket_interactions(Editor *e)
{
	R.e = e;
	if (!racket_buf(e->buf) && !(ibuf() && e->buf == ibuf())) return 1;
	if (!ibuf()) { core_msg(e, "racket: no interactions yet (F5 runs the file)"); return -1; }
	return show(-1);
}
