/* review probes for PR 262 (not part of the PR) */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "file.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
#include "grid.h"
#include "tools.h"

static Editor e;
static Grid g;
static const char *screen(void)
{
	static char t[1 << 15];
	size_t n = 0;
	grid_resize(&g, 30, 120);
	core_draw(&e, NULL, &g), tools_draw(&e, &g);
	for (int r = 0; r < g.rows; r++) { for (int c = 0; c < g.cols; c++) { int i = r * g.cols + c, k = g.c[i].len < 5 ? g.c[i].len : 0; memcpy(t + n, g.c[i].ch, k), n += k; } t[n++] = '\n'; }
	return t[n] = 0, t;
}
static const char *results(void)
{
	static char res[1 << 16];
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	size_t z = w ? text_len(w->buf->text) : 0, a = z > sizeof res - 1 ? z - (sizeof res - 1) : 0;
	size_t n = w ? text_read(w->buf->text, a, res, z - a) : 0;
	res[n] = 0;
	return res;
}
static const char *until(const char *s)
{
	for (int i = 0; i < 1500 && !strstr(results(), s); i++) loop_once(10);
	return results();
}
static void typed(const char *s) { for (; *s; s++) keys_input(&e, (unsigned char)*s, 0); }
static void put(const char *path, const char *s, int mode)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, (mode_t)mode));
}
static void spin(int n) { for (int i = 0; i < n; i++) loop_once(10); }

int main(int argc, char **argv)
{
	const char *sa = getenv("SQL_SA_PASSWORD"), *pg = getenv("SQL_PG_PASSWORD"), *sc = argc > 1 ? argv[1] : "list";
	char dir[512], conf[4096], f[8192];
	snprintf(dir, sizeof dir, "/tmp/rv262XXXXXX");
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("q", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	snprintf(conf, sizeof conf, "%s/homeros/sql", dir);
	snprintf(f, sizeof f,
		"# group Production\nwork mssql 127.0.0.1 sa master trust color=red pass=%s\nreports mssql 127.0.0.1 sa - color=red pass=%s\n"
		"# group Local\nlocal pg 127.0.0.1 postgres postgres trust color=blue pass=%s\ntest mssql 127.0.0.1 sa - trust color=blue\n"
		"np mssql 127.0.0.1 sa master trust\ntest2 mssql 127.0.0.1 sa - trust pass=%s\n", sa, sa, pg, sa);
	put(conf, f, !strcmp(sc, "mode644") ? 0644 : 0600);
	put("q/a.sql", "select db_name() as d\n", 0600);
	CHECK(!core_open(&e, "q/a.sql"));
	if (!strcmp(sc, "mode644")) {   /* a line without pass= in a 0644 file: the prompt's password then refused? */
		CHECK(!sql_connect(&e, "np"));
		printf("msg1: %s\n", e.msg);
		typed(sa), typed("\r");
		printf("msg2: %s\n", e.msg);
		int r = sql_key(&e, KEY_F5);
		printf("F5=%d msg3: %s\n", r, e.msg);
		printf("results: %s\n", until("Completion time"));
	} else if (!strcmp(sc, "db")) {   /* :Connect np/msdb asked: the database kept? */
		CHECK(!sql_connect(&e, "np/msdb"));
		printf("msg1: %s\n", e.msg);
		typed(sa), typed("\r");
		printf("status: %s\n", sql_status(&e, e.buf));
	} else if (!strcmp(sc, "alone")) {   /* the picker's password-needed server alone: asked, then its databases */
		CHECK(!sql_connect(&e, ""));
		puts(screen());
		CHECK(!sql_connect(&e, "test"));
		printf("msg1: %s\n", e.msg);
		typed(sa), typed("\r");
		printf("msg2: %s status %s\n", e.msg, sql_status(&e, e.buf));
		spin(300);
		puts(screen());
	} else if (!strcmp(sc, "notrust")) {   /* a server alone whose read fails: does the picker say the fix? */
		CHECK(!sql_connect(&e, "reports"));
		printf("msg1: %s\n", e.msg);
		spin(300);
		printf("msg2: %s\n", e.msg);
		puts(screen());
		CHECK(!sql_connect(&e, "reports/master") && sql_key(&e, KEY_F5) == 1);
		printf("results: %s\n", until("trust"));
	} else if (!strcmp(sc, "tab")) {   /* Tab on items that are not servers */
		CHECK(!sql_connect(&e, "work") && sql_key(&e, KEY_F5) == 1);
		until("Completion time");
		CHECK(!sql_connect(&e, ""));
		typed("Edit"); keys_input(&e, '\t', 0);
		printf("tab on Edit: msg [%s]\n", e.msg);
		puts(screen());
	} else if (!strcmp(sc, "race")) {   /* a server alone read in flight, then a prompt: the picker opens over the prompt */
		CHECK(!sql_connect(&e, "test2"));   /* a server alone: its read in flight */
		CHECK(!sql_connect(&e, "np"));
		printf("msg1: %s\n", e.msg);
		spin(300);
		printf("msg2: %s\n", e.msg);
		puts(screen());
		typed("abc");
		printf("after abc: msg [%s]\n", e.msg);
		puts(screen());
	} else {   /* list: the picker as drawn after logins */
		CHECK(!sql_connect(&e, "work") && sql_key(&e, KEY_F5) == 1);
		until("Completion time");
		CHECK(!sql_connect(&e, "local") && sql_key(&e, KEY_F5) == 1);
		until("Completion time");
		spin(100);
		CHECK(!sql_connect(&e, ""));
		puts(screen());
		keys_input(&e, KEY_ESC, 0), keys_input(&e, KEY_ESC, 0);
		CHECK(!sql_connect(&e, "work"));
		puts(screen());
	}
	return 0;
}
