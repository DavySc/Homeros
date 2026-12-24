/* reviewer's: sql_dialect by Text pointer after a buffer is deleted or reloaded */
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
static void put(const char *path, const char *s) { FILE *f = fopen(path, "w"); CHECK(f && fputs(s, f) >= 0 && !fclose(f) && !chmod(path, 0600)); }
static int parse(void) { int n, p = 0; const LspDiag *d = lsp_diags(e.buf->lsp, &n); for (int i = 0; i < n; i++) p |= !strncmp(d[i].msg, "parse: ", 7); return p; }
int main(void)
{
	char dir[] = "/tmp/zzstaleXXXXXX", conf[4096], f[64];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("p", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	snprintf(conf, sizeof conf, "p pg 127.0.0.1 u db\ndir %s/p p\n", dir);
	put("homeros/sql", conf);
	put("p/a.sql", Q); put("a.sql", Q);
	CHECK(!core_open(&e, "p/a.sql"));
	int pnr = e.buf->nr;
	sql_status(&e, e.buf);
	printf("pg buffer: dialect %c, parse error %d\n", sql_dialect(e.buf->text) ? sql_dialect(e.buf->text) : '0', parse());
	/* reload it (:e!) */
	int r = core_edit_file(&e, "p/a.sql", 1);
	printf("after :e! (rc %d): dialect %c, parse error %d\n", r, sql_dialect(e.buf->text) ? sql_dialect(e.buf->text) : '0', parse());
	sql_status(&e, e.buf);
	printf("after :e! and a status line: dialect %c, parse error %d\n", sql_dialect(e.buf->text) ? sql_dialect(e.buf->text) : '0', parse());
	CHECK(!core_edit_file(&e, "a.sql", 0));
	sql_status(&e, e.buf);
	printf("T-SQL buffer: dialect %c, parse error %d\n", sql_dialect(e.buf->text) ? sql_dialect(e.buf->text) : '0', parse());
	CHECK(!core_buf_delete(&e, pnr, 1));
	int wrong = 0;
	for (int i = 0; i < 40; i++) {
		snprintf(f, sizeof f, "x%d.sql", i); put(f, Q);
		CHECK(!core_edit_file(&e, f, 0));
		sql_status(&e, e.buf);
		int d = sql_dialect(e.buf->text);
		if (d) { wrong++; printf("x%d.sql (no connection, after :bd of the pg buffer): dialect %c, parse error %d, kept on format: ", i, d, parse());
			size_t a = 0, z = text_len(e.buf->text), n; const char *rs; printf("%d\n", sqlfmt(e.buf->text, &a, &z, &rs, &n)); }
	}
	printf("%d of 40 new T-SQL buffers got the deleted buffer's dialect\n", wrong);
	return 0;
}
