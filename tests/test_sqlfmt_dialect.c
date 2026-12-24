/* A .sql buffer's dialect (sql_dialect: its connection's kind, from the
   connections file's dir lines or :Connect) goes to Bombus: two buffers
   with different connections, each formatted and checked in its own
   (Davy, 2026-12-04: T-SQL, PostgreSQL, Db2 for i).  `fetch first 1 rows
   only` parses in PostgreSQL and Db2 for i, not in T-SQL; `||` is newer
   T-SQL (a version finding) only in T-SQL; `::` and `limit` parse in
   PostgreSQL alone. */
#include <fcntl.h>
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
#include "sqlfmt.h"

static Editor e;
static const char Q[] = "select a || b from t fetch first 1 rows only\n", P[] = "select a::int from t limit 1\n";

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
	return sqlfmt(NULL, t, &a, &z, &r, &n);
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
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("p", 0700) && !mkdir("d", 0700) && !mkdir("m", 0700) && !mkdir("o", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	snprintf(conf, sizeof conf, "p pg 127.0.0.1 u db\nd db2 127.0.0.1 u db\nm mssql 127.0.0.1 - db\no oracle 127.0.0.1 u s\ndir %s/p p\ndir %s/d d\ndir %s/o o\n", dir, dir, dir);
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
	/* each in its own on the loop's next pass, not in the draw that asked
	   (the open's check was T-SQL's) */
	loop_once(0);
	found(nr[0], 0, 0), found(nr[1], 0, 0), found(nr[2], 1, 1);
	CHECK(kept(nr[0]) == 0 && kept(nr[1]) == 0 && kept(nr[2]) == 1);
	for (int i = 0; i < 2; i++) CHECK(!core_buf_goto(&e, nr[i]) && !core_edit(&e, 0, text_len(e.buf->text), P, sizeof P - 1));
	CHECK(kept(nr[0]) == 0 && kept(nr[1]) == 1);
	/* a selection's edit and the statements read the text in the
	   dialect: e'' and $$ are strings in PostgreSQL alone (in T-SQL the
	   first is unclosed, so nothing changes) */
	static const char E1[] = "select e'a\\'  b' ,x  ,y from t;\n", D[] = "do $$ begin perform 1; perform 2; end $$;\nselect 1;\n";
	const char *r;
	size_t a, z, n, (*u)[2];
	for (int i = 0; i < 3; i += 2) {
		CHECK(!core_buf_goto(&e, nr[i]) && !core_edit(&e, 0, text_len(e.buf->text), E1, sizeof E1 - 1));
		CHECK((a = 0, z = 21, sqlfmt(e.buf->path, e.buf->text, &a, &z, &r, &n)) >= 0);
		CHECK(i ? a == z && !n : a == 16 && z == 18 && n == 2 && !memcmp(r, ", ", 2));
		CHECK(!core_edit(&e, 0, text_len(e.buf->text), D, sizeof D - 1));
		n = sqlfmt_units(e.buf->path, e.buf->text, &u);
		CHECK(i ? n == 5 && u[0][0] == 0 && u[0][1] == 22 : n == 3 && u[0][0] == 12 && u[0][1] == 22 && u[2][0] == 42 && u[2][1] == 51);
		/* set name = value is PostgreSQL's; T-SQL keeps it as written
		   (Bombus a611a7f failed it in PostgreSQL too) */
		static const char S[] = "SET work_mem='64kB';\nset search_path = MySchema, public;\n";
		CHECK(!core_edit(&e, 0, text_len(e.buf->text), S, sizeof S - 1));
		CHECK((a = 0, z = sizeof S - 1, sqlfmt(e.buf->path, e.buf->text, &a, &z, &r, &n)) == (i ? 2 : 0));
		CHECK(i ? a == z : a == 0 && z == 3 && n == 3 && !memcmp(r, "set", 3));
		/* a SET line is recased whole, names after schema or to keep theirs
		   (4597cb1 left SERIALIZABLE and the like as typed) */
		static const char T[] = "SET TRANSACTION ISOLATION LEVEL SERIALIZABLE;\nSET ROLE MyRole;\n";
		CHECK(!core_edit(&e, 0, text_len(e.buf->text), T, sizeof T - 1));
		static const char W[] = "set transaction isolation level serializable;\nset role";
		CHECK(i || ((a = 0, z = sizeof T - 1, sqlfmt(e.buf->path, e.buf->text, &a, &z, &r, &n)) == 0 && a == 0 && z == sizeof W - 1 && n == z && !memcmp(r, W, n)));
	}
	CHECK(!core_edit(&e, 0, text_len(e.buf->text), Q, sizeof Q - 1));
	lsp_saved(e.buf->lsp);   /* checked at once, as on :w */
	/* :Connect gives another, and the check follows it */
	/* an SQL Server connection's T-SQL wins over a bombus.toml's dialect */
	put("bombus.toml", "dialect = \"pg\"\n");
	CHECK(!sql_connect(&e, "m") && sql_dialect(e.buf->text) == 't');
	found(nr[2], 1, 1);
	CHECK(!unlink("bombus.toml"));
	CHECK(!sql_connect(&e, "p") && sql_dialect(e.buf->text) == 'p');
	found(nr[2], 0, 0);
	CHECK(kept(nr[2]) == 0);
	/* a Db2 for i connection is dialed with a user and a password only */
	CHECK(!core_buf_goto(&e, nr[1]));
	CHECK(sql_key(&e, KEY_F5) == 1);
	CHECK(shown("Db2 for i needs a user and pass="));
	CHECK(fcntl(0, F_GETFD) != -1);   /* its close is of no descriptor: 0, the terminal's, stays open */
	/* Oracle's: Bombus has no dialect for it, so its text is not judged or changed */
	put("o/a.sql", Q);
	CHECK(!core_edit_file(&e, "o/a.sql", 0) && (sql_status(&e, e.buf), sql_dialect(e.buf->text) == 'o') && kept(e.buf->nr) == 0);
	loop_once(0);
	found(e.buf->nr, 0, 0);
	CHECK((a = 0, z = text_len(e.buf->text), sqlfmt(e.buf->path, e.buf->text, &a, &z, &r, &n)) == 0 && a == z && !n);
	/* :e! makes a new text: the dialect stays, with no status line between */
	CHECK(!core_buf_goto(&e, nr[0]) && !core_edit_file(&e, NULL, 1) && sql_dialect(e.buf->text) == 'p');
	/* a deleted buffer's dialect is no new buffer's, whatever its text's
	   address (the reviewer saw it with ASan's quarantine off) */
	CHECK(!core_buf_delete(&e, nr[0], 1));
	for (int i = 0; i < 40; i++) {
		CHECK(!core_edit_file(&e, "m/a.sql", 0) && !sql_dialect(e.buf->text));
		CHECK(!core_buf_delete(&e, e.buf->nr, 1));
	}
	/* F5 before a status line asked for the connection: checked in its dialect too */
	put("d/b.sql", Q);
	CHECK(!core_edit_file(&e, "d/b.sql", 0) && sql_key(&e, KEY_F5) == 1 && sql_dialect(e.buf->text) == 'd');
	loop_once(0);
	found(e.buf->nr, 0, 0);
	/* one deleted before its re-check is due is not checked */
	put("p/b.sql", Q);
	CHECK(!core_edit_file(&e, "p/b.sql", 0) && (sql_status(&e, e.buf), 1) && !core_buf_delete(&e, e.buf->nr, 1));
	loop_once(0);
	core_free(&e);
	for (int i = 0; i < 3; i++) unlink(file[i]);
	unlink("m/a.sql"), unlink("o/a.sql"), unlink("p/b.sql"), unlink("d/b.sql"), unlink("homeros/sql");
	rmdir("o"), rmdir("p"), rmdir("d"), rmdir("m"), rmdir("homeros");
	CHECK(!chdir("/") && !rmdir(dir));
	puts("test_sqlfmt_dialect: ok");
	return 0;
}
