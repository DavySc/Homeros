/* reviewer's repro: a run that changes names ends while the names are being read again for the run before it.
   rr T_MS : prints how many objects sql_catalog gives with no name asked, before and after, and how many are named rvdup */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "sql.h"
#include "text.h"
static Editor e;
static char res[1 << 16];
static const char *results(void)
{
	Win *w = e.wins;
	while (w && !w->buf->nonumber) w = w->next;
	size_t z = w ? text_len(w->buf->text) : 0, a = z > sizeof res - 1 ? z - (sizeof res - 1) : 0;
	res[w ? text_read(w->buf->text, a, res, z - a) : 0] = 0;
	return res;
}
static int ndup;
static void count(void *ctx, const SqlName *n) { (void)ctx; if (!n->part && !strcasecmp(n->name, "rvdup")) ndup++; }
static int all(void) { ndup = 0; return sql_catalog(&e, e.buf, "", NULL, count, NULL); }
static void none(void *ctx, const SqlName *n) { (void)ctx, (void)n; }
static int has(const char *name) { return sql_catalog(&e, e.buf, "", name, none, NULL) > 0; }
static void put(const char *p, const char *s) { FILE *f = fopen(p, "w"); fputs(s, f), fclose(f); }
static void run(const char *path, const char *sql, const char *mark)
{
	put(path, sql);
	if (core_edit_file(&e, path, 0) || sql_key(&e, KEY_F5) != 1) { fprintf(stderr, "F5: %s\n", e.msg); exit(2); }
	for (int i = 0; i < 30000 && !(strstr(results(), mark) && strstr(res, "Completion time")); i++) loop_once(1);
}
int main(int argc, char **argv)
{
	if (argc == 4 && !strcmp(argv[1], "--sql-host")) return sql_host(argv[2], argv[3]);
	char dir[] = "/tmp/rvrrXXXXXX", f[1024];
	int T = atoi(argv[1]);
	if (!mkdtemp(dir) || chdir(dir) || mkdir("homeros", 0700)) return 2;
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	snprintf(f, sizeof f, "ms mssql 127.0.0.1 sa tempdb trust pass=Homeros_Test1\ndir %s ms\n", dir);
	put("homeros/sql", f), chmod("homeros/sql", 0600), put("0.sql", "select 1\n");
	if (core_open(&e, "0.sql")) return 2;
	sql_status(&e, e.buf);
	run("a.sql", "drop table if exists rvdup, rvdup2\ngo\nselect 'ENDZ'\n", "ENDZ");
	for (int i = 0; i < 6000 && !has("sp_who"); i++) loop_once(10);
	for (int i = 0; i < 300; i++) loop_once(10);   /* the read after that run, to its end */
	int before = all();
	run("b.sql", "create table rvdup (i int)\ngo\nselect 'ENDA'\n", "ENDA");
	for (long long t = loop_now(); loop_now() - t < T * 1000000LL;) loop_once(1);
	run("c.sql", "create table rvdup2 (i int)\ngo\nselect 'ENDB'\n", "ENDB");
	for (int i = 0; i < 6000 && !has("rvdup2"); i++) loop_once(10);
	for (int i = 0; i < 300; i++) loop_once(10);
	int after = all();
	printf("T=%d ms: %d objects before, %d after two tables more, rvdup listed %d times\n", T, before, after, ndup);
	return 0;
}
