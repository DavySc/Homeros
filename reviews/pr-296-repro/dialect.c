/* PR 296 review: which dialect wins, the connection's or the bombus.toml's */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "lsp.h"
#include "sql.h"
#include "sqlfmt.h"
static Editor e;
static const char P[] = "select a::int from t limit 1\n";
static void put(const char *path, const char *s) { FILE *f = fopen(path, "w"); CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600)); }
int main(void)
{
	char dir[] = "/tmp/rev296XXXXXX", conf[4096];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("p", 0700) && !mkdir("m", 0700) && !mkdir("n", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	snprintf(conf, sizeof conf, "p pg 127.0.0.1 u db\nm mssql 127.0.0.1 - db\ndir %s/p p\ndir %s/m m\n", dir, dir);
	put("homeros/sql", conf);
	put("p/a.sql", P), put("m/a.sql", P), put("n/a.sql", P);
	put("p/bombus.toml", "dialect = \"tsql\"\n"), put("m/bombus.toml", "dialect = \"pg\"\n"), put("n/bombus.toml", "dialect = \"pg\"\n");
	const char *file[] = { "p/a.sql", "m/a.sql", "n/a.sql" };
	for (int i = 0; i < 3; i++) {
		CHECK(!(i ? core_edit_file(&e, file[i], 0) : core_open(&e, file[i])));
		sql_status(&e, e.buf);
		size_t a = 0, z = text_len(e.buf->text), n;
		const char *r;
		int k = sqlfmt(e.buf->path, e.buf->text, &a, &z, &r, &n);
		printf("%s: sql_dialect %d, kept %d (0: read as PostgreSQL, 1: as T-SQL)\n", file[i], sql_dialect(e.buf->text), k);
	}
	return 0;
}
