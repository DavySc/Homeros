/* PR 217 review probe: results shown in another frame. usage: zz217 SCENARIO */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "grid.h"
#include "tools.h"

static Editor e;
static Grid g;
static char res[1 << 16];

static void put(const char *path, const char *s, int mode)
{
	FILE *f = fopen(path, "w");
	fputs(s, f); fclose(f); chmod(path, mode);
}
static const char *textof(Buf *b)
{
	size_t z = text_len(b->text), a = z > sizeof res - 1 ? z - (sizeof res - 1) : 0;
	size_t n = text_read(b->text, a, res, z - a);
	res[n] = 0;
	return res;
}
static int wait_for(Buf *b, const char *s)
{
	for (int i = 0; i < 3000 && !strstr(textof(b), s); i++) loop_once(10);
	return strstr(res, s) != NULL;
}
static int nwins(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; return n; }
static int ntabs(void) { int n = 0; for (Tab *t = e.tabs; t; t = t->next) n++; return n; }
static void dump(const char *what, Tab *t, int rows)
{
	core_draw(&e, t, &g);
	printf("--- %s\n", what);
	for (int r = 0; r < rows && r < g.rows; r++) {
		char l[1024]; size_t n = 0;
		for (int c = 0; c < g.cols; c++) { const Cell *x = &g.c[r * g.cols + c]; if (x->len && x->len <= 4) memcpy(l + n, grid_text(x), x->len), n += x->len; }
		while (n && l[n - 1] == ' ') n--;
		printf("%2d|%.*s\n", r, (int)n, l);
	}
}
static void sel(size_t line) { core_goto(&e, line, 0); keys_visual(&e, 'V', line); }
static void f5line(size_t line) { sel(line); int k = sql_key(&e, KEY_F5); printf("F5 line %zu -> %d msg='%s'\n", line, k, e.msg); keys_feed(&e, KEY_ESC, 0); }

int main(int argc, char **argv)
{
	const char *sc = argc > 1 ? argv[1] : "draw";
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD");
	char dir[512] = "/tmp/zz217XXXXXX", conf[4096], f[4096];
	CHECK(sa && pg && mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\ndir %s/ms ms\n", sa, pg, dir);
	put(conf, f, 0600);
	put("ms/a.sql", "select top 3000 a.object_id, a.name from sys.all_objects a, sys.all_objects b order by 1\nselect 42 as answer\n", 0600);
	put("ms/c.sql", "select 7 as seven\n", 0600);
	CHECK(!core_open(&e, "ms/a.sql") && !grid_resize(&g, 20, 80));
	if (!strcmp(sc, "tty")) e.tabline = 1;
	e.rows = 20, e.cols = 80;
	core_update(&e);
	Buf *q = e.buf;
	f5line(0);
	CHECK(nwins() == 2);
	Buf *r = e.wins->next->buf;
	CHECK(wait_for(r, "Completion time"));
	printf("results lines %zu\n", text_lines(r->text));
	/* the results into their own frame, scrolled to the end */
	CHECK(!core_win_goto(&e, 'w', 2) && !core_win_to_tab(&e, 0) && e.tab != e.tabs);
	Tab *t2 = e.tab;
	core_goto(&e, text_lines(r->text) - 1, 0); core_update(&e);
	dump("frame 2 before, at the end", NULL, 20);
	core_tab_enter(&e, e.tabs);
	CHECK(e.buf == q && nwins() == 1);
	if (!strcmp(sc, "draw") || !strcmp(sc, "tty")) {
		f5line(1);
		printf("after F5: wins here %d, tabs %d, cur buf is query %d, tab is first %d\n", nwins(), ntabs(), e.buf == q, e.tab == e.tabs);
		CHECK(wait_for(r, "Completion time"));
		core_update(&e);
		dump("frame 1 after small F5", NULL, 20);
		dump("frame 2 after small F5 (not entered)", t2, 12);
		printf("t2 win line %zu top %zu\n", t2->wins->line, t2->wins->top);
		/* the long one again: where is frame 2's view? */
		f5line(0);
		CHECK(wait_for(r, "Completion time"));
		dump("frame 2 after long F5 (not entered)", t2, 8);
		printf("t2 win line %zu top %zu of %zu\n", t2->wins->line, t2->wins->top, text_lines(r->text));
	} else if (!strcmp(sc, "bd")) {
		int nr = r->nr;
		int k = core_buf_delete(&e, nr, 1);
		printf("bd -> %d msg='%s' tabs %d found %d\n", k, e.msg, ntabs(), core_buf_find(&e, nr) != NULL);
		f5line(1);
		printf("after F5: wins here %d tabs %d\n", nwins(), ntabs());
		for (int i = 0; i < 200; i++) loop_once(10);
		dump("frame 1", NULL, 20);
	} else if (!strcmp(sc, "both")) {
		{ int k_ = sql_results(&e); printf("SPC r -> %d wins %d\n", k_, nwins()); }
		f5line(1);
		CHECK(wait_for(r, "Completion time"));
		printf("wins %d; here line %zu, there line %zu, lines %zu\n", nwins(), e.wins->next->line, t2->wins->line, text_lines(r->text));
		{ int k_ = sql_results(&e); printf("SPC r -> %d wins %d\n", k_, nwins()); }
		f5line(0);
		CHECK(wait_for(r, "Completion time"));
		printf("wins %d tabs %d lines %zu\n", nwins(), ntabs(), text_lines(r->text));
	} else if (!strcmp(sc, "other")) {
		/* another query's results shown here, ours in frame 2 */
		CHECK(!core_edit_file(&e, "ms/c.sql", 0));
		{ int k_ = sql_key(&e, KEY_F5); printf("F5 c -> %d wins %d\n", k_, nwins()); }
		Buf *rc = e.wins->next ? e.wins->next->buf : NULL;
		CHECK(rc && rc != r && wait_for(rc, "Completion time"));
		CHECK(!core_edit_file(&e, "ms/a.sql", 0));
		f5line(1);
		CHECK(wait_for(r, "answer"));
		printf("wins here %d, second shows c's results %d, tabs %d\n", nwins(), e.wins->next && e.wins->next->buf == rc, ntabs());
		{ int k_ = sql_results(&e); printf("SPC r -> %d wins %d second shows a's %d\n", k_, nwins(), e.wins->next && e.wins->next->buf == r); }
	} else if (!strcmp(sc, "close")) {
		/* frame 2 closed during a run */
		f5line(0);
		printf("tabclose -> %d\n", core_tabclose(&e, t2));
		CHECK(wait_for(r, "Completion time"));
		printf("wins %d tabs %d lines %zu\n", nwins(), ntabs(), text_lines(r->text));
		f5line(1);
		CHECK(wait_for(r, "answer"));
		printf("wins %d tabs %d\n", nwins(), ntabs());
	} else if (!strcmp(sc, "enter")) {
		/* into frame 2 during a run: the window there follows as in one frame? */
		f5line(0);
		core_tab_enter(&e, t2);
		CHECK(wait_for(r, "Completion time"));
		printf("in frame 2: line %zu of %zu\n", e.win->line, text_lines(r->text));
		/* F5 typed in the results frame itself */
		printf("F5 in results -> %d msg='%s'\n", sql_key(&e, KEY_F5), e.msg);
	}
	printf("done %s\n", sc);
	return 0;
}
