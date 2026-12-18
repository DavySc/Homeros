/* BQN's side of its session (repl.h, FEATURES.md F5.7): CBQN's own REPL
   (BQN on PATH), kept between Runs.  As Beacon does, everything runs in a
   REPL made by •ReBQN{repl⇐"loose"}, made afresh by each Run: the file
   with its folder and name (so •Import and errors know them, and errors
   print "path:line:" with the line and carets under it), then what Enter
   sends, in the scope the file left, a line at a time, each followed by
   a mark whose line ends its output.
   Ctrl-C ends the process (CBQN's REPL breaks on SIGINT only when built
   with REPL_INTERRUPT, and its input is a pipe here); the next Run starts
   another. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "repl.h"
#include "bqn.h"
#include "keys.h"
#include "tools.h"
#include "core.h"
#include "loop.h"
#include "match.h"
#include "syntax.h"
#include "text.h"
#include "uni.h"

#define B bqn_repl
static Str cmd, put, part, q;   /* the command running (CBQN's "at" line names it: not shown); output so far; a line not ended yet; lines waiting */
static int drop;       /* the next line is the caret line under cmd's */
static int pre;        /* bytes of CBQN's prompt still to drop */
/* the line sent after each command: CBQN shows it as itself, so its line
   ends the command's output, after CBQN's prompt.  The prompt alone
   (three blanks, no break) cannot end it: output lines start with three
   blanks too, and a read can end after them (measured: 1 run in 10). */
#define MARK "\"\xe2\x90\x84\""   /* "␄" */
#ifdef _WIN32
/* CBQN for Windows (vylsaz's, winget BQN.CBQN) prompts with bracketed
   paste on and off, and its paths start with a drive (measured under Wine) */
#define PROMPT "\033[?2004h\033[?2004l"
#define ABS(s) ((s)[1] == ':')
#else
#define PROMPT "   "
#define ABS(s) (*(s) == '/')
#endif
#define DONE PROMPT MARK "\n"

static int is(const Buf *b)
{
	const char *f = b->path ? syntax_filetype(b->path, NULL) : NULL;
	return f && !strcmp(f, "bqn");
}

int bqn_buf(const Buf *b) { return is(b) || (B.nr && B.nr == b->nr); }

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

/* the next waiting line to CBQN, then the mark.  One at a time, so the
   "at" line CBQN ends an error with names cmd.  -1 when it cannot be
   sent: nothing waits any more. */
static int next(void)
{
	char *e = memchr(q.s, '\n', q.n);
	size_t k = e ? (size_t)(e - q.s) + 1 : 0;
	if (!k) return 0;
	cmd.n = 0;
	if (str_add(&cmd, q.s, k - 1) || proc_write(B.proc, q.s, k) || proc_write(B.proc, MARK "\n", strlen(MARK "\n"))) {
		B.done = B.sent, q.n = 0;
		return -1;
	}
	memmove(q.s, q.s + k, q.n -= k);
	return 0;
}

/* a whole line (with its break): CBQN's "at" line for our own command and
   its carets go; a location's three lines wait in B.rec */
static void line(const char *s, size_t n)
{
	const char *c = s + n - 3;
	/* the mark's line: CBQN ends what it shows with a break, a value's
	   line and an error alike */
	if (n == strlen(DONE) && !memcmp(s, DONE, n)) {
		drop = 0, pre = strlen(PROMPT), B.rec.n = 0;
		if (++B.done == B.sent) str_add(&put, "   ", 3);   /* the prompt, ours */
		else next();
		return;
	}
	if (drop) { drop = 0; return; }
	if (n == cmd.n + 4 && !memcmp(s, "at ", 3) && !memcmp(s + 3, cmd.s, cmd.n)) { drop = 1; return; }
	while (c > s && *c >= '0' && *c <= '9') c--;
	if (B.rec.n || (n > 4 && ABS(s) && s[n - 2] == ':' && *c == ':' && c < s + n - 3)) {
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
		if (pre) { pre--, s++, n--; continue; }   /* the prompt after a mark */
		if (!(z = memchr(s, '\n', n))) { str_add(&part, s, n); break; }
		size_t k = (size_t)(z - s) + 1;
		str_add(&part, s, k);
		/* CBQN for Windows ends lines in \r\n, and shows a source line's own \r */
		while (part.n > 1 && part.s[part.n - 2] == '\r') part.s[--part.n - 1] = '\n';
		line(part.s, part.n);
		part.n = 0;
		s += k, n -= k;
	}
	flush();
}

/* a line for CBQN: pre, then t as a BQN string */
static int send(const char *pre, const char *t, size_t n, int str)
{
	int r = str_add(&q, pre, strlen(pre)) || (str && str_add(&q, "\"", 1));
	for (size_t i = 0; i < n && !r; i++)
		r = t[i] == '\n' ? str_add(&q, "\"∾(@+10)∾\"", strlen("\"∾(@+10)∾\""))
		  : str_add(&q, t + i, 1) || (t[i] == '"' && str_add(&q, "\"", 1));
	if (r || (str && str_add(&q, "\"", 1)) || str_add(&q, "\n", 1)) return -1;
	return B.sent++ == B.done ? next() : 0;
}

static int start(Repl *x)
{
	/* stderr into stdout, so an error comes before the mark after it; on
	   Windows cmd's (its job ends BQN with it) */
#ifdef _WIN32
	char *argv[] = { "cmd.exe", "/c", "BQN 2>&1", NULL };
#else
	char *argv[] = { "sh", "-c", "exec BQN 2>&1", NULL };
#endif
	drop = 0, part.n = put.n = q.n = 0, pre = strlen(PROMPT);   /* its first prompt */
	return repl_spawn(x, argv);
}

static int run(Repl *x, Buf *f)
{
	if (x->proc >= 0 && x->sent > x->done) proc_kill(x->proc), x->proc = -1;   /* a second Run stops the first */
	if (x->proc < 0 && start(x)) return -1;
	Str a = { 0 };
	const char *sl = strrchr(f->full, '/');
#ifdef _WIN32
	if (strrchr(f->full, '\\') > sl) sl = strrchr(f->full, '\\');   /* GetFullPathNameW's */
#endif
	int r = str_addf(&a, "r←•ReBQN{repl⇐\"loose\"} ⋄ ⟨\"%.*s\",\"%s\",⟨⟩⟩ R •FChars ", (int)(sl + 1 - f->full), f->full, sl + 1)
	        || send(a.s, f->full, strlen(f->full), 1);
	str_free(&a);
	return r;
}

static int eval(Repl *x, const char *t, size_t n)
{
	/* the prompt's blanks are the input's start: CBQN's own REPL never
	   sees them either */
	while (n && *t == ' ') t++, n--;
	(void)x;
	return n > 1 ? send("R ", t, n - 1, 1) : send("", "", 0, 0);   /* without Enter's break; a blank line, which CBQN only prompts after */
}

static int brk(Repl *x) { proc_kill(x->proc); return 1; }

/* K: BQN's own help for the glyph under the cursor, in a float, as
   Beacon's glyph docs */
static const char *const pages[][3] = {
#include "help.h"
};

static int help(Editor *e)
{
	char c[5];
	size_t at = text_line_start(e->buf->text, e->win->line) + e->win->col, n = text_read(e->buf->text, at, c, 4);
	c[n ? uni_len((const unsigned char *)c, n, 0) : 0] = 0;
	for (size_t i = 0; *c && i < sizeof pages / sizeof *pages; i++)
		if (strstr(pages[i][0], c)) { core_float(e, pages[i][2], strlen(pages[i][2]), 1, NULL); return 1; }
	core_msg(e, "BQN: no help for %s", *c == '\n' ? "a line's end" : c);
	return 1;
}

/* the picker's lines: a glyph, its page's name */
static char row[128][64];
static const char *item[128];
static int nitem;

static void chosen(Editor *e, int i)
{
	const unsigned char *g = (const unsigned char *)row[i];
	keys_feed(e, 'i', 0);
	keys_feed(e, (int)uni_cp(g, strlen(row[i]), 0), 0);
}

int bqn_glyphs(Editor *e)
{
	if (!nitem)
		for (size_t i = 0; i < sizeof pages / sizeof *pages; i++)
			for (const char *g = pages[i][0]; *g && nitem < (int)(sizeof row / sizeof *row); g += uni_len((const unsigned char *)g, strlen(g), 0), nitem++) {
				snprintf(row[nitem], sizeof *row, "%.*s  %s", (int)uni_len((const unsigned char *)g, strlen(g), 0), g, pages[i][1]);
				item[nitem] = row[nitem];
			}
	return tools_select(e, "BQN glyphs", item, nitem, chosen);
}

Repl bqn_repl = { "BQN", is, start, run, eval, brk, out, help, .proc = -1, .pr = SIZE_MAX };
