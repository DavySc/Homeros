/* A .sql buffer's dialect (sql_dialect: its connection's kind, from the
   connections file's dir lines or :Connect) goes to Bombus: two buffers
   with different connections, each formatted and checked in its own
   (Davy, 2026-12-04: T-SQL, PostgreSQL, Db2 for i).  `fetch first 1 rows
   only` parses in PostgreSQL and Db2 for i, not in T-SQL; `||` is newer
   T-SQL (a version finding) only in T-SQL. */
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
static const char Q[] = "select a || b from t fetch first 1 rows only\n";

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600));
}

/* buffer nr's findings: whether one is a parse error, one a version note */
static void found(int nr, int parse, int version)
{
	int n, p = 0, v = 0;
	const LspDiag *d = lsp_diags(core_buf_find(&e, nr)->lsp, &n);
	for (int i = 0; i < n; i++) p |= !strncmp(d[i].msg, "parse: ", 7), v |= !strncmp(d[i].msg, "version: ", 9);
	CHECK(p == parse && v == version);
}

/* buffer nr formatted whole: how many statements it kept */
static int kept(int nr)
{
	const Text *t = core_buf_find(&e, nr)->text;
	size_t a = 0, z = text_len(t), n;
	const char *r;
	return sqlfmt(t, &a, &z, &r, &n);
}

/* whether a buffer (the results) holds s */
static int shown(const char *s)
{
	char b[4096];
	for (int nr = 1; nr < 16; nr++) {
		const Buf *x = core_buf_find(&e, nr);
		if (x) b[text_read(x->text, 0, b, sizeof b - 1)] = 0;
		if (x && strstr(b, s)) return 1;
	}
	return 0;
}

int main(void)
{
	char dir[] = "/tmp/sqlfmt_dialectXXXXXX", conf[4096];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("p", 0700) && !mkdir("d", 0700) && !mkdir("m", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	snprintf(conf, sizeof conf, "p pg 127.0.0.1 u db\nd db2 127.0.0.1 u db\nm mssql 127.0.0.1 - db\ndir %s/p p\ndir %s/d d\n", dir, dir);
	put("homeros/sql", conf);
	put("p/a.sql", Q), put("d/a.sql", Q), put("m/a.sql", Q), put("a.sql", Q);
	const char *file[] = { "p/a.sql", "d/a.sql", "a.sql" };
	int nr[3], want[] = { 'p', 'd', 0 };
	for (int i = 0; i < 3; i++) {
		CHECK(!(i ? core_edit_file(&e, file[i], 0) : core_open(&e, file[i])));
		nr[i] = e.buf->nr;
		/* opened as T-SQL; its connection, read for the status line, gives the dialect */
		found(nr[i], 1, 1);
		sql_status(&e, e.buf);
		CHECK(sql_dialect(e.buf->text) == want[i]);
	}
	/* each in its own, at once (the open's check was T-SQL's) */
	found(nr[0], 0, 0), found(nr[1], 0, 0), found(nr[2], 1, 1);
	CHECK(kept(nr[0]) == 0 && kept(nr[1]) == 0 && kept(nr[2]) == 1);
	/* :Connect gives another, and the check follows it */
	CHECK(!sql_connect(&e, "m") && sql_dialect(e.buf->text) == 0);
	found(nr[2], 1, 1);
	CHECK(!sql_connect(&e, "p") && sql_dialect(e.buf->text) == 'p');
	found(nr[2], 0, 0);
	CHECK(kept(nr[2]) == 0);
	/* a Db2 for i connection runs nothing yet */
	CHECK(!core_buf_goto(&e, nr[1]));
	CHECK(sql_key(&e, KEY_F5) == 1);
	CHECK(shown("Db2 for i runs no queries yet"));
	core_free(&e);
	for (int i = 0; i < 3; i++) unlink(file[i]);
	unlink("m/a.sql"), unlink("homeros/sql");
	rmdir("p"), rmdir("d"), rmdir("m"), rmdir("homeros");
	CHECK(!chdir("/") && !rmdir(dir));
	puts("test_sqlfmt_dialect: ok");
	return 0;
}
