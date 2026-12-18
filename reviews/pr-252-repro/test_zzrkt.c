/* review of PR 199: probes of Racket's Run and interactions */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "fold.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "repl.h"
#include "text.h"

static Editor e;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static Buf *ibuf(void) { for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) return w->buf; return NULL; }
static const char *shown(void)
{
	static char t[8192];
	Buf *b = ibuf();
	size_t n = b ? text_len(b->text) : 0, a = n > sizeof t - 1 ? n - (sizeof t - 1) : 0;
	t[text_read(b ? b->text : NULL, a, t, n - a)] = 0;
	return t;
}
static int until(const char *s, int ms)
{
	for (double t0 = now(); now() - t0 < ms / 1e3;) {
		const char *t = shown();
		size_t n = strlen(t), k = strlen(s);
		if (n >= k && !strcmp(t + n - k, s)) return 1;
		loop_once(10);
	}
	return 0;
}
static void type(const char *s) { for (; *s; s++) keys_input(&e, *s == '\n' ? KEY_ENTER : *s == '\033' ? KEY_ESC : *s, 0); }
static void file(const char *p, const char *s) { FILE *f = fopen(p, "w"); CHECK(f && fputs(s, f) >= 0 && !fclose(f)); }

int main(int argc, char **argv)
{
	const char *which = argc > 1 ? argv[1] : "";
	char dir[] = "/tmp/zzrktXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	file("ok.rkt", "#lang racket\n(define x 5)\n");
	file("syn.rkt", "#lang racket\n(define x 5\n");
	file("flood.rkt", "#lang racket/base\n(for ([i 200000]) (displayln i))\n");
	file("loop.rkt", "#lang racket/base\n(let l () (displayln \"spam spam spam spam spam spam spam spam\") (l))\n");
	if (!strcmp(which, "inlost")) {
		/* input typed after a program's output that ended in a line break */
		file("in.rkt", "#lang racket/base\n(write-bytes #\"hello\\n\")\n(flush-output)\n(displayln (read-line))\n");
		CHECK(!core_open(&e, "in.rkt"));
		keys_input(&e, KEY_F5, 0);
		printf("hello %d\n", until("hello\n", 20000));
		CHECK(!core_win_goto(&e, 'j', 1));
		type("GAxyz\n");
		until("> \n", 5000);
		printf("shown [%s]\n", shown());
	} else if (!strcmp(which, "undo")) {
		CHECK(!core_open(&e, "ok.rkt"));
		keys_input(&e, KEY_F5, 0);
		printf("prompt %d\n", until("> \n", 20000));
		CHECK(!core_win_goto(&e, 'j', 1));
		type("A(+ x 1)\n");
		printf("value %d [%s]\n", until("6\n> \n", 5000), shown());
		type("(+ x 2)\n");
		printf("value %d\n", until("7\n> \n", 5000));
		type("\033");
		for (int i = 0; i < 6; i++) { type("u"); printf("after u %d: [%s] msg [%s]\n", i + 1, shown(), e.msg); }
		type("A(+ x 3)\n");
		printf("value %d [%s]\n", until("8\n> \n", 5000), shown());
	} else if (!strcmp(which, "syn")) {
		CHECK(!core_open(&e, "syn.rkt"));
		keys_input(&e, KEY_F5, 0);
		printf("prompt %d [%s]\n", until("> \n", 20000), shown());
		CHECK(!core_win_goto(&e, 'j', 1));
		type("A(+ 1 2)\n");
		printf("value %d [%s]\n", until("> \n", 5000), shown());
	} else if (!strcmp(which, "quit")) {
		CHECK(!core_open(&e, "ok.rkt"));
		keys_input(&e, KEY_F5, 0);
		printf("prompt %d\n", until("> \n", 20000));
		printf("interactions modified after output only: %d\n", core_modified(ibuf()));
		CHECK(!core_win_goto(&e, 'j', 1));
		type("A(+ x 1)\n");
		until("6\n> \n", 5000);
		type("\033");
		printf("interactions modified after typing: %d\n", core_modified(ibuf()));
		type(":q\n");
		printf(":q in the interactions: msg [%s] windows %d quit %d\n", e.msg, e.wins->next != NULL, e.quit);
		type(":q\n");
		printf(":q in the file: msg [%s] quit %d\n", e.msg, e.quit);
	} else if (!strcmp(which, "flood")) {
		CHECK(!core_open(&e, "flood.rkt"));
		double t0 = now();
		keys_input(&e, KEY_F5, 0);
		int ok = until("199999\n> \n", 120000);
		printf("200,000 lines: %d in %.2f s, buffer %zu bytes\n", ok, now() - t0, text_len(ibuf()->text));
	} else if (!strcmp(which, "loop")) {
		CHECK(!core_open(&e, "loop.rkt"));
		keys_input(&e, KEY_F5, 0);
		double t0 = now(), worst = 0;
		while (now() - t0 < 5) { double a = now(); loop_once(10); if (now() - a > worst) worst = now() - a; }
		printf("5 s of an endless printer: buffer %zu bytes, longest loop_once %.0f ms\n", text_len(ibuf()->text), worst * 1e3);
		printf("Ctrl-C taken %d\n", repl_key(&e, KEY_CTRL_C));
		t0 = now();
		int seen = until("user break\n> \n", 60000);
		double dt = now() - t0;
		printf("break seen %d after %.2f s, buffer %zu bytes, tail [%s]\n", seen, dt, text_len(ibuf()->text), strlen(shown()) > 80 ? shown() + strlen(shown()) - 80 : shown());
		printf("Ctrl-C again taken %d\n", repl_key(&e, KEY_CTRL_C));
	} else if (!strcmp(which, "race")) {
		/* typing the moment the prompt's text is there, as test_racket does */
		CHECK(!core_open(&e, "ok.rkt"));
		keys_input(&e, KEY_F5, 0);
		until("> \n", 20000);
		CHECK(!core_win_goto(&e, 'j', 1));
		type("A");
		int bad = 0;
		for (int i = 0; i < 40; i++) {
			type("(+ x 1)\n");
			if (!until("6\n> \n", 3000)) {
				const char *t = shown();
				if (!bad++) printf("round %d: the interactions end [%s]\n", i + 1, strlen(t) > 60 ? t + strlen(t) - 60 : t);
				type("\033GA");   /* back to the end for the next round */
				for (double t0 = now(); now() - t0 < 0.3;) loop_once(10);
			}
		}
		printf("%d of 40 inputs typed as the prompt appeared were not evaluated\n", bad);
	} else if (!strcmp(which, "async")) {
		/* second pass: output arriving while the user types in the interactions, then u */
		file("tick.rkt", "#lang racket/base\n(void (thread (lambda () (for ([i 30]) (sleep 0.05) (printf \"tick ~a\\n\" i)))))\n");
		CHECK(!core_open(&e, "tick.rkt"));
		keys_input(&e, KEY_F5, 0);
		until("> \n", 20000);
		CHECK(!core_win_goto(&e, 'j', 1));
		type("A");
		const char *in = "(+ 40 2)";
		for (const char *c = in; *c; c++) { keys_input(&e, *c, 0); for (double t0 = now(); now() - t0 < 0.2;) loop_once(10); }
		printf("typed while ticking: [%s]\n", shown());
		type("\n");
		for (double t0 = now(); now() - t0 < 1.5;) loop_once(10);
		printf("after Enter: tail [%s]\n", strlen(shown()) > 120 ? shown() + strlen(shown()) - 120 : shown());
		type("\033");
		for (int i = 0; i < 60; i++) type("u");
		printf("after 60 u: [%s] msg [%s]\n", shown(), e.msg);
		for (int i = 0; i < 60; i++) keys_input(&e, KEY_CTRL_R, 0);
		printf("after 60 CTRL-R: tail [%s]\n", strlen(shown()) > 120 ? shown() + strlen(shown()) - 120 : shown());
		type("Go(+ 1 1)\n");
		printf("evaluates again: %d\n", until("2\n> \n", 5000));
	} else if (!strcmp(which, "rerun")) {
		/* third pass: F5 while the last program is still printing */
		file("say.rkt", "#lang racket/base\n(displayln \"new run\")\n");
		int stale = 0;
		for (int i = 0; i < 20; i++) {
			CHECK(i ? !core_edit_file(&e, "loop.rkt", 1) : !core_open(&e, "loop.rkt"));
			keys_input(&e, KEY_F5, 0);
			for (double t0 = now(); now() - t0 < 0.3;) loop_once(10);
			CHECK(!core_edit_file(&e, "say.rkt", 1));
			keys_input(&e, KEY_F5, 0);
			until("new run\n> \n", 20000);
			for (double t0 = now(); now() - t0 < 0.3;) loop_once(10);
			if (strncmp(shown(), "new run\n", 8) || text_len(ibuf()->text) > 20) { if (!stale++) printf("round %d: %zu bytes, start [%.60s]\n", i + 1, text_len(ibuf()->text), shown()); }
		}
		printf("%d of 20 Runs over a printing program kept its old output\n", stale);
	} else if (!strcmp(which, "cut")) {
		/* fourth pass: F5 while the last program's error is being reported
		   (many records): is a record cut by the shutdown, and the "r" lost with it? */
		file("deep.rkt", "#lang racket/base\n(define (f n) (if (zero? n) (car 1) (add1 (f (sub1 n)))))\n(f 3000)\n");
		file("say.rkt", "#lang racket/base\n(displayln \"new run\")\n");
		int rounds = argc > 2 ? atoi(argv[2]) : 100, blank = 0, mid = 0;
		srand(1);
		for (int i = 0; i < rounds; i++) {
			CHECK(i ? !core_edit_file(&e, "deep.rkt", 1) : !core_open(&e, "deep.rkt"));
			keys_input(&e, KEY_F5, 0);
			for (double t0 = now(); now() - t0 < 20 && !strstr(shown(), "deep.rkt:"); ) loop_once(5);
			if (strstr(shown(), "> \n")) continue;
			mid++;
			for (double t0 = now(), d = (rand() % 200) / 1e3; now() - t0 < d;) loop_once(1);
			CHECK(!core_edit_file(&e, "say.rkt", 1));
			keys_input(&e, KEY_F5, 0);
			if (!until("new run\n> \n", 5000) && !blank++) printf("round %d: [%.80s]\n", i + 1, shown());
			else if (strcmp(shown(), "new run\n> \n")) printf("round %d differs: [%.80s]\n", i + 1, shown());
		}
		printf("%d of %d Runs over an error report (%d of them mid-report) never showed the new program\n", blank, rounds, mid);
	} else if (!strcmp(which, "fake")) {
		/* a racket that fails at once with a message on stderr */
		CHECK(!mkdir("bin", 0755));
		file("bin/racket", argc > 2 ? "#!/bin/sh\nsleep 0.3\necho 'racket: broken installation' >&2\nexit 3\n" : "#!/bin/sh\necho 'racket: broken installation' >&2\nexit 3\n");
		CHECK(!chmod("bin/racket", 0755));
		char path[4096]; snprintf(path, sizeof path, "%s/bin:%s", dir, getenv("PATH")); setenv("PATH", path, 1);
		CHECK(!core_open(&e, "ok.rkt"));
		keys_input(&e, KEY_F5, 0);
		for (int i = 0; i < 100; i++) loop_once(10);
		printf("msg [%s] interactions [%s]\n", e.msg, shown());
	} else if (!strcmp(which, "fold")) {
		/* fifth pass, after main's folds: output arrives while the current
		   window shows another buffer with closed folds (core_buf_edit's
		   copy of the current window shares its folds) */
		file("tick.rkt", "#lang racket/base\n(for ([i 30]) (sleep 0.05) (printf \"tick ~a\\n\" i))\n");
		file("fold.org", "* a\n** b\ntext\nmore\n** c\ntext\nmore\n* d\ntext\n** e\ntext\nlast\n");
		CHECK(!core_open(&e, "tick.rkt"));
		keys_input(&e, KEY_F5, 0);
		for (double t0 = now(); now() - t0 < 20 && !strstr(shown(), "tick 0"); ) loop_once(5);
		CHECK(!core_edit_file(&e, "fold.org", 1));
		size_t a = 0, z = 0, a2 = 0, z2 = 0;
		printf("folds %d, zM %d\n", !!e.win->fold, core_fold(&e, FOLD_CLOSE_ALL, 0, 1));
		for (int i = 0; i < 20; i++) loop_once(5);
		if (argc > 2) type("jzcgg"); /* a closed fold made by keys, should zM close none */
		int c1 = 0, c2 = 0;
		for (size_t l = 0; l < 12 && !c1; l++) c1 = e.win->fold && fold_closed(e.win->fold, l, &a, &z);
		core_goto(&e, 8, 0);
		size_t line = e.win->line;
		printf("until last tick %d\n", until("tick 29\n> \n", 20000));
		for (size_t l = 0; l < 12 && !c2; l++) c2 = e.win->fold && fold_closed(e.win->fold, l, &a2, &z2);
		printf("fold before %d [%zu,%zu] after %d [%zu,%zu]; cursor line %zu then %zu; buffer %s\n", c1, a, z, c2, a2, z2, line, e.win->line, e.buf->path);
		type("zRggdd");
		const char *fl = (const char *)core_line(&e, 0, &a);
		printf("after zR gg dd: first line [%.*s], interactions end [%s]\n", (int)a, fl, shown() + strlen(shown()) - 12);
	} else if (!strcmp(which, "noracket")) {
		setenv("PATH", "/nonexistent", 1);
		CHECK(!core_open(&e, "ok.rkt"));
		keys_input(&e, KEY_F5, 0);
		for (int i = 0; i < 50; i++) loop_once(10);
		printf("msg [%s] interactions [%s]\n", e.msg, shown());
		keys_input(&e, KEY_F5, 0);
		for (int i = 0; i < 50; i++) loop_once(10);
		printf("again: msg [%s] interactions [%s]\n", e.msg, shown());
	}
	return 0;
}
