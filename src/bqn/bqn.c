/* BQN's side of its session (repl.h, FEATURES.md F5.7): CBQN's own REPL
   (BQN on PATH), kept between Runs.  As Beacon does, everything runs in a
   REPL made by •ReBQN{repl⇐"loose"}, made afresh by each Run: the file
   with its folder and name (so •Import and errors know them, and errors
   print "path:line:" with the line and carets under it), then what Enter
   sends, in the scope the file left.  CBQN prints its prompt, three
   blanks, when it waits for a line: that is when a command is done.
   Ctrl-C ends the process (CBQN's REPL breaks on SIGINT only when built
   with REPL_INTERRUPT, and its input is a pipe here); the next Run starts
   another. */
#include <stdint.h>
#include <string.h>
#include "repl.h"
#include "core.h"
#include "loop.h"
#include "match.h"
#include "syntax.h"
#include "uni.h"

#define B bqn_repl
static Str cmd, put, part;   /* the last command (CBQN's "at" line names it: not shown); output so far; a line not ended yet */
static int drop;       /* the next line is the caret line under cmd's */

static int is(const Buf *b)
{
	const char *f = b->path ? syntax_filetype(b->path, NULL) : NULL;
	return f && !strcmp(f, "bqn");
}

static void flush(void)
{
	repl_put(&B, put.s, put.n);
	put.n = 0;
}

/* bytes of the first k code points of s (n bytes) */
static size_t cps(const char *s, size_t n, size_t k)
{
	size_t i = 0;
	while (k-- && i < n) i += uni_len((const unsigned char *)s, n, i);
	return i;
}

/* "path:line:" (B.rec), then the line indented two, then carets under
   it: a location, its columns counted in code points */
static void where(void)
{
	char *s = B.rec.s, *l1 = memchr(s, '\n', B.rec.n) + 1, *l2 = memchr(l1, '\n', (size_t)(B.rec.s + B.rec.n - l1)) + 1;
	const char *c = l1 - 3, *q = l2, *t = l1 + 2;
	while (*c != ':') c--;
	const char *u = c + 1;
	long at = match_num(&u, l1);
	size_t k = 0, w = 0, ln = (size_t)(l2 - 1 - t);
	while (*q == ' ') q++, k++;
	while (q[w] == '^') w++;
	if (k >= 2 && l1[0] == ' ' && l1[1] == ' ') {
		size_t a = cps(t, ln, k - 2);
		flush();
		repl_loc(&B, s, (size_t)(c - s), at, (long)a, -1, (long)cps(t + a, ln - a, w));
	}
	str_add(&put, s, B.rec.n);
	B.rec.n = 0;
}

/* a whole line (with its break): CBQN's "at" line for our own command and
   its carets go; a location's three lines wait in B.rec */
static void line(const char *s, size_t n)
{
	const char *c = s + n - 3;
	if (drop) { drop = 0; return; }
	if (n == cmd.n + 4 && !memcmp(s, "at ", 3) && !memcmp(s + 3, cmd.s, cmd.n)) { drop = 1; return; }
	while (c > s && *c >= '0' && *c <= '9') c--;
	if (B.rec.n || (*s == '/' && n > 4 && s[n - 2] == ':' && *c == ':' && c < s + n - 3)) {
		if (str_add(&B.rec, s, n)) B.rec.n = 0;
		size_t k = 0;
		for (size_t i = 0; i < B.rec.n; i++) k += B.rec.s[i] == '\n';
		if (k == 3) where();
		return;
	}
	str_add(&put, s, n);
}

static void out(Repl *x, int stream, const char *s, size_t n)
{
	(void)x, (void)stream;
	for (const char *z; n; ) {
		if (!(z = memchr(s, '\n', n))) { str_add(&part, s, n); break; }
		size_t k = (size_t)(z - s) + 1;
		if (part.n) { str_add(&part, s, k); line(part.s, part.n); part.n = 0; }
		else line(s, k);
		s += k, n -= k;
	}
	/* the prompt: the first one is a fresh process's, before the Run */
	if (part.n == 3 && !memcmp(part.s, "   ", 3) && !B.rec.n && (B.skip || B.sent > B.done)) {
		if (B.skip) B.skip = 0;
		else B.done++, str_add(&put, part.s, 3);
		part.n = 0;
	}
	flush();
}

/* the text as a BQN string, ours or to R */
static int send(const char *pre, const char *t, size_t n)
{
	cmd.n = 0;
	int r = str_add(&cmd, pre, strlen(pre)) || str_add(&cmd, "\"", 1);
	for (size_t i = 0; i < n && !r; i++)
		r = t[i] == '\n' ? str_add(&cmd, "\"∾(@+10)∾\"", strlen("\"∾(@+10)∾\""))
		  : str_add(&cmd, t + i, 1) || (t[i] == '"' && str_add(&cmd, "\"", 1));
	if (r || str_add(&cmd, "\"\n", 2) || proc_write(B.proc, cmd.s, cmd.n)) return -1;
	cmd.n--, B.sent++;
	return 0;
}

static int start(Repl *x)
{
	/* stderr into stdout, so an error comes before the prompt after it */
	char *argv[] = { "sh", "-c", "exec BQN 2>&1", NULL };
	drop = 0, part.n = put.n = 0;
	x->skip = 1;
	return repl_spawn(x, argv);
}

static int run(Repl *x, Buf *f)
{
	if (x->proc >= 0 && x->sent > x->done) proc_kill(x->proc), x->proc = -1;   /* a second Run stops the first */
	if (x->proc < 0 && start(x)) return -1;
	Str a = { 0 };
	const char *sl = strrchr(f->full, '/');
	int r = str_addf(&a, "r←•ReBQN{repl⇐\"loose\"} ⋄ ⟨\"%.*s\",\"%s\",⟨⟩⟩ R •FChars ", (int)(sl + 1 - f->full), f->full, sl + 1)
	        || send(a.s, f->full, strlen(f->full));
	str_free(&a);
	return r;
}

static int eval(Repl *x, const char *t, size_t n)
{
	/* the prompt's blanks are the input's start: CBQN's own REPL never
	   sees them either */
	while (n && *t == ' ') t++, n--;
	if (n > 1) return send("R ", t, n - 1);   /* without Enter's break */
	x->sent++;   /* a blank line: CBQN prompts again */
	return proc_write(x->proc, "\n", 1);
}

static int brk(Repl *x) { proc_kill(x->proc); return 1; }

Repl bqn_repl = { "BQN", is, start, run, eval, brk, out, .proc = -1, .pr = SIZE_MAX };
