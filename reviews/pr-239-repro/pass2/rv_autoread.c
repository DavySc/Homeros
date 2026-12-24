/* review of PR 239: probes of autoread through the core and the loop */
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

static char dir[] = "/tmp/rv239-XXXXXX", path[256];
static void put_lines(const char *p, int n)
{
	FILE *f = fopen(p, "w");
	for (int i = 1; i <= n; i++) fprintf(f, "line %d of the file, with some text\n", i);
	fclose(f);
}
static void spin(int ms) { for (int k = 0; k < ms / 5; k++) loop_once(5); }
static void feed(Editor *e, const char *s) { for (; *s; s++) keys_feed(e, *s == '$' ? 27 : *s, 0); }

int main(int argc, char **argv)
{
	const char *which = argc > 1 ? argv[1] : "race";
	static Grid g;
	Editor e;
	CHECK(mkdtemp(dir));
	snprintf(path, sizeof path, "%s/f.txt", dir);
	put_lines(path, 1000);
	CHECK(!core_open(&e, NULL) && !grid_resize(&g, 24, 80));
	CHECK(!core_edit_file(&e, path, 0));
	core_update(&e); core_draw(&e, NULL, &g);
	if (!strcmp(which, "race")) {
		int N = argc > 2 ? atoi(argv[2]) : 200, lost = 0, steps = 0;
		for (int i = 0; i < N; i++) {
			core_goto(&e, 499, 3); core_update(&e);
			unsigned long s0 = undo_seq(e.buf->undo);
			pid_t pid = fork();
			if (!pid) { put_lines(path, 1000 + i % 2); _exit(0); }
			int st; 
			while (waitpid(pid, &st, WNOHANG) == 0) loop_once(1);
			spin(200);
			core_update(&e);
			lost += e.win->line != 499;
			steps += (int)(undo_seq(e.buf->undo) - s0);
			if (core_lines(&e) != (size_t)(1000 + i % 2)) printf("  stale text at %d: %zu lines\n", i, core_lines(&e));
		}
		printf("race: %d rewrites of a 1000-line file (fopen w, fprintf, fclose): cursor left line 500 in %d, undo seq advanced %d\n", N, lost, steps);
	} else if (!strcmp(which, "visual")) {
		feed(&e, "GVkk");
		put_lines(path, 3); spin(300);
		core_update(&e); core_draw(&e, NULL, &g);
		printf("visual: after truncation lines=%zu cursor=%zu\n", core_lines(&e), e.win->line);
		feed(&e, "d"); core_update(&e); core_draw(&e, NULL, &g);
		printf("visual: after d lines=%zu modified=%d\n", core_lines(&e), core_modified(e.buf));
	} else if (!strcmp(which, "insert")) {
		feed(&e, "Gi");
		put_lines(path, 3); spin(300);
		core_update(&e); core_draw(&e, NULL, &g);
		printf("insert: mode=%d lines=%zu cursor=%zu,%zu\n", e.mode, core_lines(&e), e.win->line, e.win->col);
		feed(&e, "abc$"); core_update(&e); core_draw(&e, NULL, &g);
		printf("insert: after typing lines=%zu modified=%d\n", core_lines(&e), core_modified(e.buf));
		feed(&e, "u"); core_update(&e); printf("  u: lines=%zu\n", core_lines(&e));
		feed(&e, "u"); core_update(&e); printf("  u: lines=%zu msg=%s\n", core_lines(&e), e.msg);
		feed(&e, "."); core_update(&e); core_draw(&e, NULL, &g); printf("  .: lines=%zu\n", core_lines(&e));
	} else if (!strcmp(which, "insert2")) {
		/* typed in Insert mode, undone by BS: still Insert mode, text equal but modified? */
		feed(&e, "Gix");
		put_lines(path, 3); spin(300);
		printf("insert2: mode=%d lines=%zu modified=%d changed=%d\n", e.mode, core_lines(&e), core_modified(e.buf), e.buf->changed);
		feed(&e, "$u"); spin(20);
		put_lines(path, 4); spin(300);
		printf("insert2: after Esc u and another change lines=%zu modified=%d changed=%d\n", core_lines(&e), core_modified(e.buf), e.buf->changed);
	} else if (!strcmp(which, "cmdline")) {
		feed(&e, "G/line 99");
		core_update(&e); core_draw(&e, NULL, &g);
		put_lines(path, 3); spin(300);
		core_update(&e); core_draw(&e, NULL, &g);
		feed(&e, "9"); core_update(&e); core_draw(&e, NULL, &g);
		feed(&e, "$"); core_update(&e); core_draw(&e, NULL, &g);
		printf("cmdline: lines=%zu cursor=%zu\n", core_lines(&e), e.win->line);
		feed(&e, "G:%s/line/x/"); core_draw(&e, NULL, &g); put_lines(path, 2); spin(300); core_update(&e); core_draw(&e, NULL, &g); feed(&e, "\r"); core_update(&e); core_draw(&e, NULL, &g);
		printf("cmdline: after :s lines=%zu msg=%s\n", core_lines(&e), e.msg);
	} else if (!strcmp(which, "other")) {
		/* the file in a second window scrolled to its end, and in a tab; current is another buffer */
		feed(&e, "G"); core_update(&e);
		CHECK(!core_split(&e, 0, 0));
		char p2[300]; snprintf(p2, sizeof p2, "%s/g.txt", dir); put_lines(p2, 50);
		CHECK(!core_edit_file(&e, p2, 0));
		feed(&e, "ggjzfjjzfj"); core_update(&e); core_draw(&e, NULL, &g);
		put_lines(path, 3); spin(300);
		core_update(&e); core_draw(&e, NULL, &g);
		for (Win *w = e.wins; w; w = w->next) printf("other: win buf=%d line=%zu top=%zu lines=%zu\n", w->buf->nr, w->line, w->top, text_len(w->buf->text));
		feed(&e, "\027w"); core_update(&e); core_draw(&e, NULL, &g);
		feed(&e, "u"); core_update(&e); core_draw(&e, NULL, &g);
		printf("other: after C-w w, u: lines=%zu cursor=%zu modified=%d\n", core_lines(&e), e.win->line, core_modified(e.buf));
	} else if (!strcmp(which, "cursor")) {
		core_goto(&e, 499, 3); core_update(&e);
		put_lines(path, 1001); spin(300); core_update(&e);
		printf("same-size reload: cursor %zu,%zu lines %zu modified %d\n", e.win->line + 1, e.win->col, core_lines(&e), core_modified(e.buf));
		feed(&e, "u"); core_update(&e);
		printf("  u: cursor %zu,%zu lines %zu modified %d\n", e.win->line + 1, e.win->col, core_lines(&e), core_modified(e.buf));
		feed(&e, "\022"); core_update(&e);
		printf("  C-r: cursor %zu,%zu lines %zu modified %d\n", e.win->line + 1, e.win->col, core_lines(&e), core_modified(e.buf));
		core_goto(&e, 499, 3); core_update(&e);
		put_lines(path, 3); spin(300); core_update(&e);
		printf("truncated: cursor %zu,%zu lines %zu\n", e.win->line + 1, e.win->col, core_lines(&e));
		feed(&e, "u"); core_update(&e);
		printf("  u: cursor %zu,%zu lines %zu modified %d\n", e.win->line + 1, e.win->col, core_lines(&e), core_modified(e.buf));
	} else if (!strcmp(which, "stale")) {
		/* pass 2: undo_drop leaves the old history's saved marks (umarks) behind */
		put_lines(path, 10002); spin(300);
		core_goto(&e, 4, 0); core_update(&e);
		feed(&e, argc > 2 ? argv[2] : "J");
		printf("stale: first history: seq %lu\n", undo_seq(e.buf->undo));
		CHECK(!core_write(&e, e.buf, 0));
		put_lines(path, 10003); spin(400);
		printf("stale: after the reload: lines %zu seq %lu modified %d\n", core_lines(&e), undo_seq(e.buf->undo), core_modified(e.buf));
		core_goto(&e, 19, 0); core_update(&e);
		feed(&e, argc > 3 ? argv[3] : "yyp"); core_update(&e);
		feed(&e, "u"); core_update(&e);
		printf("stale: after yyp u: cursor %zu '[ %zu '] %zu lines %zu\n", e.win->line + 1, e.buf->mark[MARK_LBRACKET].line + 1, e.buf->mark[MARK_RBRACKET].line + 1, core_lines(&e));
	} else if (!strcmp(which, "busy")) {
		/* pass 2: a file appended every 50 ms: when is it shown? */
		struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
		pid_t pid = fork();
		if (!pid) { for (int i = 0; i < 60; i++) { FILE *f = fopen(path, "a"); fprintf(f, "appended %d\n", i); fclose(f); usleep(50000); } _exit(0); }
		size_t seen = core_lines(&e); int st, reloads = 0; double first = 0;
		for (;;) {
			loop_once(5);
			clock_gettime(CLOCK_MONOTONIC, &b);
			double t = (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9;
			if (core_lines(&e) != seen) { seen = core_lines(&e); if (!reloads++) first = t; }
			if (t > 4.5) break;
		}
		waitpid(pid, &st, 0);
		printf("busy: 60 appends 50 ms apart (3 s): %d reloads, the first %.2f s after the writer started, %zu lines at the end\n", reloads, first, seen);
	} else if (!strcmp(which, "mem")) {
		int mb = argc > 2 ? atoi(argv[2]) : 10, N = argc > 3 ? atoi(argv[3]) : 20;
		put_lines(path, mb * 1000000 / 37); spin(300);
		for (int i = 0; i < N; i++) {
			FILE *f = fopen(path, "a"); fprintf(f, "appended %d\n", i); fclose(f);
			struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
			spin(10);
			size_t want = (size_t)(mb * 1000000 / 37) + 1 + (size_t)i;
			while (core_lines(&e) != want) loop_once(5);
			clock_gettime(CLOCK_MONOTONIC, &b);
			if (i % 5 == 4 || i == 0) {
				FILE *s = fopen("/proc/self/statm", "r"); long sz, rss; if (fscanf(s, "%ld %ld", &sz, &rss) != 2) rss = 0; fclose(s);
				printf("mem: reload %d of a %d MB file: RSS %ld MB, last reload within %.0f ms\n", i + 1, mb, rss * 4096 / 1000000, (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6);
			}
		}
	}
	fflush(stdout);
	_exit(0);
}
