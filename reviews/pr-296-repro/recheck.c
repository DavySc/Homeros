/* PR 296 merge check: a file under a bombus.toml with dialect = "pg" whose folder has a SQL Server dir line.
   Opened, it is checked before its connection is known (as PostgreSQL, the file's); once the status line finds
   the connection it must be checked again as T-SQL.  Prints the findings before and after. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "lsp.h"
#include "sql.h"
static Editor e;
static void put(const char *path, const char *s) { FILE *f = fopen(path, "w"); CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600)); }
static void show(const char *when)
{
	int n, p = 0;
	const LspDiag *d = lsp_diags(e.buf->lsp, &n);
	for (int i = 0; i < n; i++) p |= !strncmp(d[i].msg, "parse: ", 7);
	printf("%s: sql_dialect %d, %d findings, parse error %d (the text parses in PostgreSQL only)\n", when, sql_dialect(e.buf->text), n, p);
}
int main(void)
{
	char dir[] = "/tmp/rev296rXXXXXX", conf[4096];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("m", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	snprintf(conf, sizeof conf, "m mssql 127.0.0.1 - db\ndir %s/m m\n", dir);
	put("homeros/sql", conf);
	put("m/a.sql", "select a::int from t limit 1\n");
	put("m/bombus.toml", "dialect = \"pg\"\n");
	CHECK(!core_open(&e, "m/a.sql"));
	show("opened");
	sql_status(&e, e.buf);
	show("after the status line");
	for (int k = 0; k < 30; k++) loop_once(10);
	show("after 300 ms");
	return 0;
}
