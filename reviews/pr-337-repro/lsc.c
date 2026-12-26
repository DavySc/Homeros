/* reviewer's live probe: lsc ms|pg|ora SETUP.sql LASTNAME SYSNAME < cases ; each case a line with | (¶ a newline);
   prints what scope_names offers (words left out unless a 5th argument) and the ms it took */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "snip.h"
#include "sql.h"
#include "../src/snip/scope.h"
static Editor e;
static int all, cnt;
static void names(void *ctx, const char *w, const char *kind, const char *menu, int pri)
{
	(void)ctx;
	if (!all && (*kind == 'K' || !strcmp(kind, "Function"))) return;
	if (++cnt <= 40) printf(" %s:%.2s%s%s", w, kind, menu ? "=" : "", menu ? menu : "");
	if (cnt <= 40 && getenv("PRI")) printf("/%d", pri);
}
static void none(void *ctx, const SqlName *n) { (void)ctx, (void)n; }
static int has(const char *name) { return sql_catalog(&e, e.buf, "", name, none, NULL) > 0; }
int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "--sql-host")) return sql_host(argv[2], argv[3]);
	char dir[] = "/tmp/rvlscXXXXXX", f[2048], path[64], *line = NULL, *s = NULL;
	size_t cap = 0, sn = 0;
	const char *pw = "Homeros_Test1";
	FILE *c = fopen(argv[2], "r");
	if (c) { s = malloc(1 << 20), sn = fread(s, 1, (1 << 20) - 1, c), s[sn] = 0, fclose(c); }
	all = argc > 5;
	if (!mkdtemp(dir) || chdir(dir) || mkdir("homeros", 0700) || mkdir("ms", 0700) || mkdir("pg", 0700) || mkdir("ora", 0700)) return 2;
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa tempdb trust pass=%s\npg pg 127.0.0.1 postgres postgres trust pass=%s\nora oracle 127.0.0.1 system FREEPDB1 trust pass=%s\ndir %s/ms ms\ndir %s/pg pg\ndir %s/ora ora\n", pw, pw, pw, dir, dir, dir);
	c = fopen("homeros/sql", "w"), fputs(f, c), fclose(c), chmod("homeros/sql", 0600);
	snprintf(path, sizeof path, "%s/a.sql", argv[1]);
	c = fopen(path, "w"), fputs(s ? s : "select 1\n", c), fclose(c);
	if (core_open(&e, path)) return 2;
	sql_status(&e, e.buf);
	if (s && sql_key(&e, KEY_F5) != 1) { fprintf(stderr, "F5: %s\n", e.msg); return 2; }
	for (int i = 0; i < 6000 && !(has(argv[3]) && has(argv[4])); i++) loop_once(10);
	if (!has(argv[3]) || !has(argv[4])) { fprintf(stderr, "names not read: %s\n", e.msg); return 2; }
	snprintf(path, sizeof path, "%s/q.sql", argv[1]);
	core_edit_file(&e, path, 1), sql_status(&e, e.buf);
	while (getline(&line, &cap, stdin) > 0) {
		static char t[1 << 16];
		size_t n = 0, at = 0;
		for (char *p = line; *p && *p != '\n'; p++) {
			if (!strncmp(p, "¶", 2)) { t[n++] = '\n', p++; continue; }
			if (*p == '|' && !at) { at = n; continue; }
			t[n++] = *p;
		}
		core_edit(&e, 0, text_len(e.buf->text), t, n);
		scope_index(e.buf);
		line[strcspn(line, "\n")] = 0, cnt = 0;
		printf("%s\n  =>", line);
		long long t0 = loop_now();
		int r = scope_names(&e, at, at, names, NULL);
		for (int i = 0; i < 1000 && (r & SCOPE_WAIT); i++) { loop_once(10); printf(" (wait)"); cnt = 0; r = scope_names(&e, at, at, names, NULL); }
		printf("%s  [r=%d n=%d %.1f ms]\n", cnt > 40 ? " ..." : "", r, cnt, (double)(loop_now() - t0) / 1e6);
	}
	return 0;
}
