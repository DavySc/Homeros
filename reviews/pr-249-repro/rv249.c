/* review of PR 249: probes of the 1 s cap and of undo_drop's marks */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "grid.h"
#include "text.h"
#include "undo.h"

static char dir[] = "/tmp/rv249-XXXXXX", path[256], p2[300];
static void put_lines(const char *p, int n)
{
	FILE *f = fopen(p, "w");
	for (int i = 1; i <= n; i++) fprintf(f, "line %d of the file, with some text\n", i);
	fclose(f);
}
static void spin(int ms) { for (int k = 0; k < ms / 5; k++) loop_once(5); }
static void feed(Editor *e, const char *s) { for (; *s; s++) keys_feed(e, *s == '$' ? 27 : *s, 0); }
static double now(void) { struct timespec b; clock_gettime(CLOCK_MONOTONIC, &b); return b.tv_sec + b.tv_nsec / 1e9; }
static long rss(void) { FILE *s = fopen("/proc/self/statm", "r"); long sz, r; if (fscanf(s, "%ld %ld", &sz, &r) != 2) r = 0; fclose(s); return r * 4096 / 1000000; }

int main(int argc, char **argv)
{
	const char *which = argc > 1 ? argv[1] : "busy";
	static Grid g;
	Editor e;
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);
	snprintf(p2, sizeof p2, "%s/g.txt", dir);
	put_lines(path, 1000);
	put_lines(p2, 50);
	CHECK(!core_open(&e, NULL) && !grid_resize(&g, 24, 80));
	CHECK(!core_edit_file(&e, path, 0));
	core_update(&e); core_draw(&e, NULL, &g);
	if (!strcmp(which, "stale")) {
		/* old history: group 1 the reload, group 2 a join; new history's group 2 a put */
		put_lines(path, 10002); spin(300);
		core_goto(&e, 4, 0); core_update(&e);
		feed(&e, argc > 2 ? argv[2] : "J");
		printf("stale: old history seq %lu\n", undo_seq(e.buf->undo));
		CHECK(!core_write(&e, e.buf, 0));
		put_lines(path, 10003); spin(400);
		printf("stale: after the reload: lines %zu seq %lu\n", core_lines(&e), undo_seq(e.buf->undo));
		core_goto(&e, 9, 0); core_update(&e);
		feed(&e, "x");
		core_goto(&e, 19, 0); core_update(&e);
		feed(&e, "yyp"); core_update(&e);
		feed(&e, "jmbjmckk"); core_update(&e);
		printf("stale: before u: seq %lu cursor %zu 'b %zu 'c %zu\n", undo_seq(e.buf->undo), e.win->line + 1, e.buf->mark['b' - 'a'].line + 1, e.buf->mark['c' - 'a'].line + 1);
		feed(&e, "u"); core_update(&e);
		printf("stale: after u: cursor %zu 'b set %d line %zu 'c set %d line %zu '[ %zu '] %zu lines %zu\n", e.win->line + 1,
		       e.buf->mark['b' - 'a'].set, e.buf->mark['b' - 'a'].line + 1, e.buf->mark['c' - 'a'].set, e.buf->mark['c' - 'a'].line + 1,
		       e.buf->mark[MARK_LBRACKET].line + 1, e.buf->mark[MARK_RBRACKET].line + 1, core_lines(&e));
	} else if (!strcmp(which, "free")) {
		/* an editor freed within 100 ms of an outside change: does its timer still fire? */
		put_lines(path, 3);
		struct pollfd pf = { e.buf->watch, POLLIN, 0 };
		CHECK(poll(&pf, 1, 1000) == 1);
		core_watch(&e, e.buf->watch);
		core_free(&e);
		spin(300);
		printf("free: no report\n");
	} else if (!strcmp(which, "busy")) {
		/* a file appended every gap ms for secs s: when is it shown? */
		int gap = argc > 2 ? atoi(argv[2]) : 50, secs = argc > 3 ? atoi(argv[3]) : 5;
		double a = now();
		pid_t pid = fork();
		if (!pid) { for (int i = 0; i < secs * 1000 / gap; i++) { FILE *f = fopen(path, "a"); fprintf(f, "appended %d\n", i); fclose(f); usleep(gap * 1000); } _exit(0); }
		size_t seen = core_lines(&e); int st, reloads = 0; double last = 0, maxgap = 0;
		printf("busy: gap %d ms for %d s: reloads at", gap, secs);
		for (;;) {
			loop_once(2);
			double t = now() - a;
			if (core_lines(&e) != seen) { seen = core_lines(&e); reloads++; printf(" %.2f", t); if (t - last > maxgap) maxgap = t - last; last = t; }
			if (t > secs + 1.5) break;
		}
		waitpid(pid, &st, 0);
		printf("\nbusy: %d reloads, longest wait %.2f s, %zu lines at the end (want %d), undo seq %lu\n", reloads, maxgap, seen, 1000 + secs * 1000 / gap, undo_seq(e.buf->undo));
	} else if (!strcmp(which, "other")) {
		/* f.txt busy; g.txt (not the current buffer, in a split) changed once at a random moment */
		CHECK(!core_split(&e, 0, 0));
		CHECK(!core_edit_file(&e, p2, 0));
		Buf *gb = e.buf;
		int N = argc > 2 ? atoi(argv[2]) : 10; double worst = 0, sum = 0;
		pid_t pid = fork();
		if (!pid) { for (;;) { FILE *f = fopen(path, "a"); fprintf(f, "appended\n"); fclose(f); usleep(50000); } }
		spin(300);
		for (int i = 0; i < N; i++) {
			spin(100 + rand() % 900);
			put_lines(p2, 51 + i);
			double a = now();
			while (text_len(gb->text) && core_lines(&e) != (size_t)(51 + i)) loop_once(2);
			double d = now() - a; sum += d; if (d > worst) worst = d;
		}
		kill(pid, 9);
		printf("other: %d changes of a second file while the first is appended every 50 ms: shown after mean %.2f s, worst %.2f s\n", N, sum / N, worst);
	} else if (!strcmp(which, "mem")) {
		/* a log of n lines appended every 50 ms for secs s */
		int n = argc > 2 ? atoi(argv[2]) : 9000, secs = argc > 3 ? atoi(argv[3]) : 30;
		put_lines(path, n); spin(400);
		printf("mem: start %d lines, RSS %ld MB\n", n, rss());
		pid_t pid = fork();
		if (!pid) { for (;;) { FILE *f = fopen(path, "a"); fprintf(f, "appended\n"); fclose(f); usleep(50000); } }
		double a = now(); int next = 5;
		while (now() - a < secs) {
			loop_once(5);
			if (now() - a > next) { printf("mem: %d s: %zu lines, undo seq %lu, RSS %ld MB\n", next, core_lines(&e), undo_seq(e.buf->undo), rss()); next += 5; }
		}
		kill(pid, 9);
	} else if (!strcmp(which, "rewrite")) {
		/* the file rewritten in place nonstop (fopen w, 1000 lines, fclose, gap ms): how often is a short file shown? */
		int gap = argc > 2 ? atoi(argv[2]) : 20, secs = argc > 3 ? atoi(argv[3]) : 20;
		core_goto(&e, 499, 3); core_update(&e);
		pid_t pid = fork();
		if (!pid) { for (;;) { put_lines(path, 1000); usleep(gap * 1000); } }
		double a = now(); unsigned long s = undo_seq(e.buf->undo); int reads = 0, shortr = 0, lost = 0;
		while (now() - a < secs) {
			loop_once(2);
			if (undo_seq(e.buf->undo) != s) { s = undo_seq(e.buf->undo); reads++; shortr += core_lines(&e) != 1000; core_update(&e); lost += e.win->line != 499; if (e.win->line != 499) { core_goto(&e, 499, 3); core_update(&e); } }
		}
		kill(pid, 9);
		printf("rewrite: gap %d ms, %d s: %d reads, %d of a half-written file, cursor left line 500 in %d\n", gap, secs, reads, shortr, lost);
	}
	fflush(stdout);
	_exit(0);
}
