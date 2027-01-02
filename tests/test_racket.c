/* requirements (design/FEATURES.md): F5.6 */
/* Racket's Run and interactions (racket.h) against a real racket: F5 runs
   the file with its main and test submodules in the file's folder, Enter
   evaluates in the module's namespace (or waits for the rest of an
   expression, or feeds a program's read-line), Ctrl-C breaks a loop and is
   Vim's again once it has, text goes both ways unchanged (quotes,
   backslashes, NUL), u undoes output as one step, an error is drawn in the
   file (only there) and Enter on its location opens it, a second Run
   stops the first (none of its output after it, even mid-flood), output
   while the user types goes before the input. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "racket.h"
#include "text.h"

static Editor e;

static Buf *ibuf(void)
{
	for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) return w->buf;
	return NULL;
}

/* the interactions' text, its last 4095 bytes (a flood can be longer, and
   until() looks at the end) */
static const char *shown(void)
{
	static char t[4096];
	Buf *b = ibuf();
	size_t n = b ? text_len(b->text) : 0, k = n < sizeof t - 1 ? n : sizeof t - 1;
	t[text_read(b ? b->text : NULL, n - k, t, k)] = 0;
	return t;
}

/* runs the loop until the interactions end in s.  It fails once they have
   not changed for 30 s (a racket that died, hangs or printed something
   else) or after 120 s in all (a flood that never ends).  The longest quiet
   stretch in passing runs: 0.6 s idle, 1.1 s with a busy process per core,
   3.7 s with four (16 runs); PR 211's review measured 18.5 s and a whole
   test of at most 47 s with 64 busy loops.  (The old limit was 3,000 turns,
   which a flood used up in under 5 s.) */
static void until(const char *s)
{
	static char last[4096];
	long long start = loop_now(), quiet = start;
	for (;;) {
		const char *t = shown();
		size_t n = strlen(t), k = strlen(s);
		long long now = loop_now();
		if (n >= k && !strcmp(t + n - k, s)) return;
		if (strcmp(t, last)) strcpy(last, t), quiet = now;
		if (now - quiet > 30000000000LL || now - start > 120000000000LL) break;
		loop_once(100);
	}
	fprintf(stderr, "interactions: [%s], wanted the end [%s]\n", shown(), s);
	CHECK(!"the interactions never ended as expected");
}

static void type(const char *s)
{
	for (; *s; s++) keys_input(&e, *s == '\n' ? KEY_ENTER : *s, 0);
}

int main(void)
{
	char dir[] = "/tmp/racketXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("d", 0700));
	FILE *f = fopen("d/in.txt", "w");
	CHECK(f && fputs("3\n4\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("d/day.rkt", "w")));
	CHECK(fputs("#lang racket\n(define (part1 l) (apply + l))\n(define in (map string->number (file->lines \"in.txt\")))\n"
	            "(part1 in)\n(module+ main (displayln \"main\"))\n(module+ test (displayln \"test\"))\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("d/bad.rkt", "w")));
	CHECK(fputs("#lang racket\n; ünï\n(define (g x) (car x))\n(g 3)\n", f) >= 0 && !fclose(f));
	CHECK(!core_open(&e, "d/day.rkt"));
	Buf *src = e.buf;

	/* not a Racket buffer's keys */
	CHECK(racket_interactions(&e) == -1 && strstr(e.msg, "F5"));
	CHECK(!racket_key(&e, KEY_CTRL_C));

	/* Run: the value, main, test, then the prompt; the cursor stays */
	keys_input(&e, KEY_F5, 0);
	until("7\nmain\ntest\n> \n");
	CHECK(e.buf == src && ibuf() && e.wins->next && e.wins->next->buf == ibuf());

	/* Enter in Insert mode: part1 from the module's namespace; an
	   unfinished expression waits for its end */
	CHECK(!core_win_goto(&e, 'j', 1));
	keys_input(&e, 'A', 0);
	type("(part1\n");
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(e.mode == MODE_INSERT && !strcmp(shown(), "7\nmain\ntest\n> (part1\n\n"));
	type("'(1 2))\n");
	until("> (part1\n'(1 2))\n3\n> \n");
	/* the prompt takes the place of the blank line Enter left, autoindent and all */
	type("(define (f x)\n  (* x 3))\n");
	until("> \n");
	CHECK(strstr(shown(), "\n> (define (f x)\n  (* x 3))\n> \n"));
	CHECK(e.mode == MODE_INSERT && e.win->line + 1 == core_lines(&e));

	/* the program's read-line takes what Enter sends while it runs */
	type("(string-upcase (read-line))\n");
	for (int i = 0; i < 20; i++) loop_once(10);
	type("abc\n");
	until("\"ABC\"\n> \n");

	/* Ctrl-C breaks a loop, and with nothing running it is Vim's */
	type("(let l () (l))\n");
	for (int i = 0; i < 20; i++) loop_once(10);
	CHECK(racket_key(&e, KEY_CTRL_C));
	until("user break\n> \n");
	for (int i = 0; i < 20; i++) loop_once(10);   /* the idle record after the prompt */
	CHECK(!racket_key(&e, KEY_CTRL_C));

	/* a quote and a backslash reach Racket as typed; a NUL in the output
	   is shown (U+2400), not read as a record; what a program leaves
	   unread is the next input */
	type("(displayln \"q\\\"\\\\\")\n");
	until("q\"\\\n> \n");
	type("(displayln (string #\\nul #\\a))\n");
	until("\xe2\x90\x80" "a\n> \n");
	type("(read-char)\n");
	for (int i = 0; i < 20; i++) loop_once(10);
	type("x (+ 1 2)\n");
	until("3\n> \n");
	CHECK(strstr(shown(), "#\\x\n3\n> \n"));
	/* typed in, yet never unsaved: no E37 or E162 at :q */
	CHECK(!core_modified(ibuf()));

	/* u and CTRL-R in the interactions, and Enter still evaluates what
	   follows the prompt */
	type("(+ 1 4)\n");
	until("5\n> \n");
	keys_input(&e, KEY_ESC, 0);   /* the prompt's blank goes, as Neovim's */
	CHECK(!strcmp(shown() + strlen(shown()) - 4, "5\n>\n"));
	char was[4096];
	strcpy(was, shown());
	keys_input(&e, 'u', 0);
	CHECK(strcmp(shown(), was));
	keys_input(&e, KEY_CTRL_R, 0);
	CHECK(!strcmp(shown(), was));
	type("A(+ 1 5)\n");
	until(">(+ 1 5)\n6\n> \n");
	/* u back past the prompt: the last line is the input */
	keys_input(&e, KEY_ESC, 0);
	for (int i = 0; i < 6; i++) keys_input(&e, 'u', 0);
	type("o(+ 1 6)\n");
	until("7\n> \n");
	keys_input(&e, KEY_ESC, 0);

	/* SPC r hides the interactions and shows them again */
	CHECK(!racket_interactions(&e) && !ibuf() && e.buf == src);
	CHECK(!racket_interactions(&e) && ibuf() && e.buf == src);

	/* an error: the message, its location, drawn in the file; Enter on the
	   location opens it in the window above */
	CHECK(!core_edit_file(&e, "d/bad.rkt", 0));
	Buf *bad = e.buf;
	keys_input(&e, KEY_F5, 0);
	until("bad.rkt:3:14: (car x)\n> \n");
	CHECK(!strncmp(shown(), "car: contract violation\n  expected: pair?\n  given: 3\n/", 52));
	unsigned char fc[8];
	CHECK(bad->faces);
	bad->faces(bad, 35, 43, fc);   /* "(car x)" from byte 35: line 3, byte column 14 past "; ünï" */
	CHECK(fc[0] == FACE_DIAG_UNDER_ERROR && fc[6] == FACE_DIAG_UNDER_ERROR && fc[7] != FACE_DIAG_UNDER_ERROR);
	CHECK(!core_win_goto(&e, 'j', 1));
	keys_input(&e, KEY_ENTER, 0);   /* on the prompt: Vim's Enter */
	CHECK(e.buf != bad);
	core_goto(&e, 3, 0);
	keys_input(&e, KEY_ENTER, 0);
	CHECK(e.buf == bad && e.win->line == 2 && e.win->col == 14);
	/* an edit ends the error's drawing */
	type("x");
	keys_input(&e, KEY_ESC, 0);
	bad->faces(bad, 35, 43, fc);
	CHECK(fc[0] != FACE_DIAG_UNDER_ERROR);
	keys_input(&e, 'u', 0);

	/* an error in another file is drawn in no file: the Run's file has
	   nothing at the error's offset */
	CHECK((f = fopen("d/lib.rkt", "w")) && fputs("#lang racket\n(provide g)\n(define (g x) (car x))\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("d/use.rkt", "w")) && fputs("#lang racket\n(require \"lib.rkt\")\n;; padding padding padding\n(g 3)\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, "d/use.rkt", 0));
	Buf *use = e.buf;
	keys_input(&e, KEY_F5, 0);
	until("lib.rkt:3:14: (car x)\n> \n");
	unsigned char uf[64];
	use->faces(use, 0, 64, uf);
	for (int i = 0; i < 64; i++) CHECK(uf[i] != FACE_DIAG_UNDER_ERROR);

	/* a Run while one runs shuts it down: its late output never comes, and
	   only the second's prompt */
	CHECK(!core_edit_file(&e, "d/day.rkt", 1));
	f = fopen("d/day.rkt", "a");
	CHECK(f && fputs("(module+ test (sleep 1) (displayln \"late\"))\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, NULL, 1));
	keys_input(&e, KEY_F5, 0);
	until("main\ntest\n\n");   /* the empty line where input goes */
	CHECK(!core_edit_file(&e, "d/bad.rkt", 1));
	int h = e.win->h;
	core_zoom(&e);
	CHECK(e.win->h > h && racket_key(&e, KEY_F5) && e.win->h == h);   /* the interactions are seen again */
	until("(car x)\n> \n");
	for (int i = 0; i < 150; i++) loop_once(10);
	CHECK(!strstr(shown(), "late") && !strncmp(shown(), "car:", 4));
	/* F5 over a program that is still printing: what it printed before
	   its shutdown never reaches the new Run's interactions */
	CHECK((f = fopen("d/spam.rkt", "w")) && fputs("#lang racket/base\n(let l () (displayln \"spam spam spam spam\") (l))\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("d/say.rkt", "w")) && fputs("#lang racket/base\n(displayln \"new run\")\n", f) >= 0 && !fclose(f));
	for (int r = 0; r < 3; r++) {
		CHECK(!core_edit_file(&e, "d/spam.rkt", 1));
		keys_input(&e, KEY_F5, 0);
		until("spam\n\n");
		CHECK(!core_edit_file(&e, "d/say.rkt", 1));
		keys_input(&e, KEY_F5, 0);
		until("new run\n> \n");
		for (int i = 0; i < 20; i++) loop_once(10);
		CHECK(!strcmp(shown(), "new run\n> \n"));
	}

	/* typed after output that ends in a line break: on the empty line
	   after it, all of it the input (a key typed on the output's last line
	   came before the input's start and was lost) */
	CHECK((f = fopen("d/in.rkt", "w")) && fputs("#lang racket/base\n(void (write-bytes #\"hello\\n\"))\n(flush-output)\n(displayln (read-line))\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, "d/in.rkt", 1));
	keys_input(&e, KEY_F5, 0);
	until("hello\n\n");
	CHECK(!core_win_goto(&e, 'j', 1));
	type("GAxyz\n");
	until("hello\nxyz\nxyz\n> \n");
	keys_input(&e, KEY_ESC, 0);
	CHECK(!core_win_goto(&e, 'k', 1));

	/* output while the user types goes before the input, which stays
	   whole (DrRacket's), and the cursor stays in it */
	CHECK((f = fopen("d/tick.rkt", "w")) && fputs("#lang racket/base\n(void (thread (lambda () (for ([i 10]) (sleep 0.05) (printf \"tick ~a\\n\" i)))))\n", f) >= 0 && !fclose(f));
	CHECK(!core_edit_file(&e, "d/tick.rkt", 1));
	keys_input(&e, KEY_F5, 0);
	until("> \n");
	CHECK(!core_win_goto(&e, 'j', 1));
	type("A");
	for (const char *c = "(+ 40 2)"; *c; c++) {
		keys_input(&e, *c, 0);
		for (int i = 0; i < 10; i++) loop_once(10);
	}
	until("tick 9\n> (+ 40 2)\n");
	CHECK(e.win->line + 1 == core_lines(&e) && e.win->col == 10);
	type("\n");
	until("tick 9\n> (+ 40 2)\n42\n> \n");
	keys_input(&e, KEY_ESC, 0);

	puts("racket ok");
	return 0;
}
