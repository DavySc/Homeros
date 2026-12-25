/* review probes for PR 308: p SCENARIO.  Links as a test (every module). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "core.h"
#include "file.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "grid.h"
#include "tools.h"
static Editor e;
static Grid gr;
static char res[1 << 16];
static const char *results(void)
{
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	size_t n = w ? text_read(w->buf->text, 0, res, sizeof res - 1) : 0;
	res[n] = 0;
	return res;
}
static const char *until(const char *s)
{
	for (int i = 0; i < 1500 && !strstr(results(), s); i++) loop_once(10);
	return res;
}
static void put(const char *f, const char *s, size_t n) { FILE *p = fopen(f, "w"); fwrite(s, 1, n, p); fclose(p); }
static void typed(const char *s) { for (; *s; s++) keys_input(&e, (unsigned char)*s, 0); }
static void buf(const char *what)
{
	char t[400]; size_t n = text_read(e.buf->text, 0, t, sizeof t - 1);
	printf("%s: mode %d msg [%s] buffer [", what, e.mode, e.msg);
	for (size_t i = 0; i < n; i++) t[i] == '\n' ? printf("\\n") : (unsigned char)t[i] < 32 ? printf("\\x%02x", t[i]) : putchar(t[i]);
	puts("]");
}
int main(int argc, char **argv)
{
	const char *sc = argc > 1 ? argv[1] : "";
	char d[] = "/tmp/p308XXXXXX", f[600];
	if (!mkdtemp(d) || chdir(d)) return 1;
	setenv("XDG_CONFIG_HOME", d, 1), setenv("XDG_STATE_HOME", d, 1), setenv("HOME", d, 1);
	mkdir("homeros", 0700);
	int n = snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa master trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\nora oracle 127.0.0.1 system FREEPDB1 trust pass=%s\n", getenv("SQL_SA_PASSWORD"), getenv("SQL_PG_PASSWORD"), getenv("SQL_ORA_PASSWORD"));
	put("homeros/sql", f, (size_t)n), chmod("homeros/sql", 0600);
	const char *srv = argc > 3 ? argv[3] : "ms";
	if (!strcmp(sc, "grow") || !strcmp(sc, "blockgrow")) {   /* a count's insert (or a block's) ends at the prompt's Esc: the text grows */
		const char *q = argc > 2 ? argv[2] : "select @a as a, 10 as n\nselect 20 as m\n";
		put("q.sql", q, strlen(q));
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		typed(!strcmp(sc, "grow") ? "3I " : "\x16jI  ");
		buf("before F5");
		keys_input(&e, KEY_F5, 0);
		buf("at the prompt");
		typed("int = 1\r");
		until("Completion time");
		buf("after");
		printf("results:\n%s\n", res);
	} else if (!strcmp(sc, "esc")) {   /* the prompt left with Esc, the answer typed later, after an edit elsewhere */
		const char *q = "select @a as a\n";
		put("q.sql", q, strlen(q));
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		keys_input(&e, KEY_F5, 0);
		buf("at the prompt");
		keys_input(&e, KEY_ESC, 0);
		typed(":Declare @a int = 7\r");
		for (int i = 0; i < 150; i++) loop_once(10);
		buf("after");
		printf("results:\n%s\n", results());
	} else if (!strcmp(sc, "cmd")) {   /* at the prompt: Ctrl-U, another command that changes the text, then the answer in the same command line? (a new : goes through sql_key) */
		const char *q = "select @a as a, 1 as k\n";
		put("q.sql", q, strlen(q));
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		keys_input(&e, KEY_F5, 0);
		typed("\x15s/1 as k/2 as k/\r");
		buf("after :s");
		typed(":Declare @a int = 7\r");
		for (int i = 0; i < 150; i++) loop_once(10);
		buf("after");
		printf("results:\n%s\n", results());
	} else if (!strcmp(sc, "bytes")) {   /* which byte strings F5 refuses */
		static const struct { const char *name, *s; size_t n; } b[] = {
			{ "NUL", "\0", 1 }, { "E9", "\xe9", 1 }, { "overlong C0 80", "\xc0\x80", 2 }, { "surrogate ED A0 80", "\xed\xa0\x80", 3 },
			{ "past U+10FFFF F4 90 80 80", "\xf4\x90\x80\x80", 4 }, { "cut E2 94", "\xe2\x94", 2 }, { "FF", "\xff", 1 },
			{ "U+FFFD", "\xef\xbf\xbd", 3 }, { "U+FFFE", "\xef\xbf\xbe", 3 }, { "U+10FFFF", "\xf4\x8f\xbf\xbf", 4 }, { "U+0080", "\xc2\x80", 2 }, { "frog", "\xf0\x9f\x90\xb8", 4 }, { "DEL 01", "\x7f\x01", 2 },
		};
		put("q.sql", "x", 1);
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		for (size_t i = 0; i < sizeof b / sizeof *b; i++) {
			char q[200] = "select 1 as a\n\nselect 2 as b -- ";
			size_t m = strlen(q);
			memcpy(q + m, b[i].s, b[i].n), m += b[i].n;   /* at the very end too: no last line end */
			text_delete(e.buf->text, 0, text_len(e.buf->text)), text_insert(e.buf->text, 0, q, m);
			*e.msg = 0;
			keys_input(&e, KEY_F5, 0);
			int sent = !strstr(e.msg, "nothing sent");
			if (sent) until("Completion time");
			printf("%-28s %s [%s]\n", b[i].name, sent ? "SENT   " : "refused", e.msg);
			if (sent) for (int k = 0; k < 20; k++) loop_once(10);
		}
		/* the bad byte outside a selection: line 1 alone runs */
		text_delete(e.buf->text, 0, text_len(e.buf->text)), text_insert(e.buf->text, 0, "select 5 as five\n-- \0\n", 22);
		core_goto(&e, 0, 0), keys_visual(&e, 'V', 0), *e.msg = 0;
		keys_input(&e, KEY_F5, 0);
		printf("NUL outside a V selection: [%s] %s\n", e.msg, strstr(until("Completion time"), "five") ? "ran" : "did not run");
		keys_input(&e, KEY_ESC, 0);
		core_goto(&e, 1, 0), keys_visual(&e, 'v', 0), *e.msg = 0;
		keys_input(&e, KEY_F5, 0);
		printf("NUL in a v selection on line 2: [%s]\n", e.msg);
	} else if (!strcmp(sc, "sent")) {   /* the server's own copy of the batch against the buffer, for sequences uni_len takes */
		static const struct { const char *name, *s; size_t n; } b[] = {
			{ "overlong C0 80", "\xc0\x80", 2 }, { "overlong E0 80 AF", "\xe0\x80\xaf", 3 }, { "surrogate ED A0 80", "\xed\xa0\x80", 3 }, { "pair ED A0 BD ED B0 B8", "\xed\xa0\xbd\xed\xb0\xb8", 6 },
			{ "past U+10FFFF F4 90 80 80", "\xf4\x90\x80\x80", 4 }, { "U+FFFD", "\xef\xbf\xbd", 3 }, { "U+FFFE", "\xef\xbf\xbe", 3 }, { "U+10FFFF", "\xf4\x8f\xbf\xbf", 4 }, { "U+0080", "\xc2\x80", 2 }, { "frog", "\xf0\x9f\x90\xb8", 4 },
		};
		int pg = !strcmp(srv, "pg");
		put("q.sql", "x", 1);
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		for (size_t i = 0; i < sizeof b / sizeof *b; i++) {
			char q[400]; size_t m = (size_t)snprintf(q, sizeof q, "%s\n/* '", pg ? "select current_query()" : "select text from sys.dm_exec_requests cross apply sys.dm_exec_sql_text(sql_handle) where session_id = @@spid");
			memcpy(q + m, b[i].s, b[i].n), m += b[i].n, memcpy(q + m, "' */\n", 5), m += 5;
			text_delete(e.buf->text, 0, text_len(e.buf->text)), text_insert(e.buf->text, 0, q, m);
			*e.msg = 0;
			keys_input(&e, KEY_F5, 0);
			if (strstr(e.msg, "nothing sent")) { printf("%-28s refused [%s]\n", b[i].name, e.msg); continue; }
			until("Completion time");
			Buf *qb = e.buf, *rb = NULL;
			for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) rb = w->buf;
			char got[600] = ""; size_t g = 0;
			if (strstr(res, "\n1 ")) {
				core_win_goto(&e, 'w', core_buf_shown(&e, rb->nr));
				core_goto(&e, 2, 5);
				if (sql_key(&e, KEY_ENTER) == 1 && e.buf != rb) g = text_read(e.buf->text, 0, got, sizeof got), core_close(&e, 1);
				core_win_goto(&e, 'w', core_buf_shown(&e, qb->nr));
			}
			printf("%-28s sent; the server's copy %s", b[i].name, g >= m && !memcmp(got, q, m) ? "IS the buffer" : "DIFFERS:");
			if (!(g >= m && !memcmp(got, q, m))) { if (!g) printf(" no row; results: %.300s", res); else { const char *c = strstr(got, "/* '"); for (const char *p = c ? c : got; *p && *p != '\n'; p++) printf(" %02X", (unsigned char)*p); } }
			puts("");
			for (int k = 0; k < 20; k++) loop_once(10);
		}
	} else if (!strncmp(sc, "reload", 6)) {   /* the file changes on disk while F5 asks; the answer after the reload */
		const char *q = "select 1\nselect 'the selection' as ran, @id as id\nselect 3\n";
		const char *nw = !strcmp(sc, "reload") ? "select 'OTHER TEXT' as ran, @id as id -- or 1 = 1\nselect 1\nselect 'the selection' as ran, @id as id\n"
			: !strcmp(sc, "reload-same") ? "select 0\nselect 'the selection' as ran, @id as id\nselect 4\nselect 5\n"
			: "select 1\nselect 'the selection' as ran, @id as id -- more\nselect 3\n";
		put("q.sql", q, strlen(q));
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		core_goto(&e, 1, 0);
		if (strcmp(sc, "reload-v")) keys_visual(&e, 'V', 1); else typed("v$h");
		keys_input(&e, KEY_F5, 0);
		buf("at the prompt");
		sleep(1), put("q.sql", nw, strlen(nw));
		for (int i = 0; i < 100; i++) loop_once(10);
		buf("after the reload");
		typed("int = 3\r");
		for (int i = 0; i < 200; i++) loop_once(10);
		buf("after the answer");
		printf("results:\n%s\n", results());
	} else if (!strcmp(sc, "block")) {
		const char *q = "select 1 as a\nselect 2 as b\n";
		put("q.sql", q, strlen(q));
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		typed("\x16jl"), *e.msg = 0;
		keys_input(&e, KEY_F5, 0);
		buf("F5 on a block");
		printf("visual still %d\n", e.ks.visual);
		typed(" l");   /* SPC l: the estimated plan */
		buf("SPC l on a block");
		for (int i = 0; i < 100; i++) loop_once(10);
		printf("results:\n%s\n", results());
	} else if (!strcmp(sc, "cell")) {   /* Enter on cells: an empty string, a NULL, a value with a line break */
		const char *q = argc > 2 ? argv[2] : "select '' as e, null as n, 'a' + char(10) + 'b' as two, N'x' as x\n";
		put("q.sql", q, strlen(q));
		if (core_open(&e, "q.sql")) return 1;
		printf("connect %d\n", sql_connect(&e, srv));
		grid_resize(&gr, 24, 80), core_draw(&e, e.tab, &gr);
		keys_input(&e, KEY_F5, 0);
		printf("results:\n%s\n", until("Completion time"));
		Buf *rb = NULL;
		for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) rb = w->buf;
		for (size_t col = 4; col < 40; col += 2) {
			core_win_goto(&e, 'w', core_buf_shown(&e, rb->nr));
			core_goto(&e, 2, col);
			int r = sql_key(&e, KEY_ENTER);
			if (r == 1 && e.buf != rb) { char w[40]; snprintf(w, sizeof w, "Enter at column %zu", col); buf(w); core_close(&e, 1); }
		}
	}
	return 0;
}
