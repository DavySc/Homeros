/* Review probe for PR 233: build/san/test_zz233 STEP... (prints, never fails).
   Steps, on one PostgreSQL buffer: T:<sql> its text ("\n" in the argument is a
   line break); l (SPC l); L (SPC L); f5; V:<line> select that line; esc;
   disc (:Disconnect); c:<ms> Ctrl-C after ms; E:<text> Enter on the results' line with that text; w:<ms> wait.
   Needs the test servers (src/sql/README.md) and SQL_SA_PASSWORD, SQL_PG_PASSWORD. */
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

static Editor e;
static char res[1 << 18];
static const char *results(void)
{
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	size_t n = w ? text_read(w->buf->text, 0, res, sizeof res - 1) : 0;
	return res[n] = 0, res;
}
static void spin(int ms) { for (int i = 0; i < ms / 10; i++) loop_once(10); }
static void done(void)
{
	spin(100);
	for (int i = 0; i < 3000 && !strstr(results(), "Completion time") && !strstr(res, "cancelled") ; i++) loop_once(10);
	spin(100);
	printf("msg \"%s\"\n%s\n", e.msg, results());
}

int main(int argc, char **argv)
{
	const char *pg = getenv("SQL_PG_PASSWORD");
	char dir[512] = "/tmp/zz233XXXXXX", conf[4096], f[4096];
	CHECK(pg && mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("pg", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	snprintf(f, sizeof f, "pg pg 127.0.0.1 postgres postgres trust pass=%s\ndir %s/pg pg\n", pg, dir);
	FILE *o = fopen(conf, "w");
	CHECK(o && fputs(f, o) >= 0 && !fclose(o) && !chmod(conf, 0600));
	o = fopen("pg/x.sql", "w");
	CHECK(o && fputs("select 1\n", o) >= 0 && !fclose(o));
	CHECK(!core_open(&e, "pg/x.sql"));
	for (int k = 1; k < argc; k++) {
		char *a = argv[k];
		printf("==== %s\n", a);
		if (a[0] == 'T' && a[1] == ':') {
			char t[8192]; size_t n = 0;
			for (const char *p = a + 2; *p && n < sizeof t - 1; p++) if (p[0] == '\\' && p[1] == 'n') t[n++] = '\n', p++; else t[n++] = *p;
			t[n++] = '\n';
			CHECK(!text_delete(e.buf->text, 0, text_len(e.buf->text)) && !text_insert(e.buf->text, 0, t, n));
		} else if (!strcmp(a, "l")) { int r = sql_plan(&e, 0); printf("sql_plan(0) = %d\n", r); done(); }
		else if (!strcmp(a, "L")) { int r = sql_plan(&e, 1); printf("sql_plan(1) = %d, msg \"%s\"\n", r, e.msg); }
		else if (!strcmp(a, "f5")) { int r = sql_key(&e, KEY_F5); printf("F5 = %d\n", r); done(); }
		else if (!strcmp(a, "f5nw")) { int r = sql_key(&e, KEY_F5); printf("F5 = %d\n", r); }
		else if (!strcmp(a, "lnw")) { int r = sql_plan(&e, 0); printf("sql_plan(0) = %d\n", r); }
		else if (a[0] == 'V') core_goto(&e, atoi(a + 2), 0), keys_visual(&e, 'V', 1);
		else if (!strcmp(a, "esc")) keys_feed(&e, KEY_ESC, 0);
		else if (!strcmp(a, "disc")) printf("disconnect = %d\n", sql_disconnect(&e));
		else if (a[0] == 'c') { spin(atoi(a + 2)); printf("Ctrl-C = %d\n", sql_key(&e, KEY_CTRL_C)); done(); }
		else if (a[0] == 'E' && a[1] == ':') {   /* Enter on the results' line that holds the text */
			const char *t = results(), *m = strstr(t, a + 2);
			Win *w = e.wins;
			int k = 1;
			while (w && !w->buf->nonumber) w = w->next, k++;
			if (!m || !w) { printf("no such line\n"); continue; }
			CHECK(!core_win_goto(&e, 'w', k));
			core_goto(&e, text_line_of(w->buf->text, (size_t)(m - t)), 0);
			int r = sql_key(&e, KEY_ENTER);
			printf("Enter = %d: now in buffer %d (%s), line %zu col %zu (both from 0)\n", r, e.buf->nr, e.buf->nonumber ? "results" : "query", e.win->line, e.win->col);
		} else if (a[0] == 'w') { spin(atoi(a + 2)); printf("msg \"%s\"\n%s\n", e.msg, results()); }
	}
	return 0;
}
