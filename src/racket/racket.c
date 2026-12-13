/* Racket's side of its session (repl.h): the bridge (bridge.c) gets its
   program on the racket process's stdin, then one command per Run, Enter
   and Ctrl-C; its stdout is the interactions' text, with records (NUL, a
   letter, tab-split fields, a newline) for where commands are done and
   where errors point and Runs start (Racket.tla). */
#include <stdint.h>
#include <string.h>
#include "racket.h"
#include "repl.h"
#include "core.h"
#include "loop.h"
#include "match.h"
#include "syntax.h"

extern const char racket_bridge[];

#define R racket_repl
static int inrec;          /* the bytes coming are a record's */

int racket_buf(const Buf *b)
{
	const char *f = b->path ? syntax_filetype(b->path, NULL) : NULL;
	return f && !strcmp(f, "racket");
}

static void record(char *s, size_t n)
{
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
	if (*s != 'e' || !t || R.skip) return;
	long v[4];
	p = t + 1;
	for (int i = 0; i < 4; i++) {
		if (i && *p++ != '\t') return;
		if ((v[i] = match_num(&p, e)) < 0) return;
	}
	repl_loc(&R, s + 1, (size_t)(t - s - 1), v[0], v[1], v[2], v[3]);
}

static void out(Repl *x, int stream, const char *s, size_t n)
{
	(void)x;
	for (size_t i = 0, k; i < n; i += k) {
		const char *z = memchr(s + i, inrec ? '\n' : 0, n - i);
		k = z ? (size_t)(z - s) - i : n - i;
		if (inrec || stream == 2) {   /* racket's own errors are text */
			if (stream == 2) { repl_put(&R, s + i, n - i); return; }
			if (str_add(&R.rec, s + i, k)) R.rec.n = 0;
			if (z) { inrec = 0; if (R.rec.n) record(R.rec.s, R.rec.n); R.rec.n = 0; }
		} else {
			if (!R.skip) repl_put(&R, s + i, k);
			inrec = !!z;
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

static int start(Repl *x)
{
	char *argv[] = { "racket", "-l", "racket/base", "-e", "(eval (read))", NULL };
	inrec = 0;
	return repl_spawn(x, argv) || proc_write(R.proc, racket_bridge, strlen(racket_bridge));
}

static int run(Repl *x, Buf *f)
{
	x->skip = x->sent + 1;   /* the number send() gives it */
	return send("run", f->full, strlen(f->full));
}

static int eval(Repl *x, const char *t, size_t n) { (void)x; return send("eval", t, n); }
static int brk(Repl *x) { return !proc_write(x->proc, "(break)\n", 8); }

Repl racket_repl = { "racket", racket_buf, start, run, eval, brk, out, NULL, .proc = -1, .pr = SIZE_MAX };
