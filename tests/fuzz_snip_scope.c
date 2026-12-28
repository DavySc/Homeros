/* scope_names at any place of any soup of SQL's words, in each dialect: no
   crash, no hang, and each name offered is one a query can hold (its
   tokens names and dots).  A byte is a word of the soup. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "sql.h"
#include "tsql.h"
#include "../src/snip/scope.h"

static const char *const words[] = {
	"select", "from", "where", "join", "on", "group by", "order by", "union all", "with", "as", "insert into", "values", "update", "set", "delete", "merge into", "using", "when matched then",
	"output", "returning", "(t).*", "::int", "into", "exec", "call", "create table", "create view", "create trigger", "create type", "alter table", "drop table", "declare", "begin", "end", "case", "else", "cross apply",
	"lateral", "pivot", "unpivot", "for", "in", "top", "distinct", "recursive", "references", "use", "go", "\n", ";", ";", ",", ",", ".", ".", "(", "(", "(", ")", ")", ")", "*", "*", "=", "::", "+", "[", "]", "\"", "'",
	"a", "b", "c", "t", "t", "u", "x", "inserted", "excluded", "@v", "@t table", "#t", "[a b]", "\"Q\"", "'s'", "1", "int", "--", "/*", "*/", "on conflict", "do", "table", "\xc3\xa9", "select * from t",
	"year(", "d date", "desc", "asc nulls first", "2", "sum(a) over (order by b)", "select a, b c, ", "$}", "count(*)"
};

static Editor e;
static void name(void *ctx, const char *w, const char *kind, const char *menu, int pri, const char *body)
{
	(void)ctx, (void)menu, (void)pri;
	if (body) {   /* a window function: each ( has its ) */
		Text *t = text_new(body, strlen(body));
		TsqlRd rd = { .t = t };
		int k, open = 0;
		for (size_t p = 0, z; (z = tsql_token(&rd, p, &k)) > p; p = z) {
			open += k == TQ_PUNCT ? (body[p] == '(') - (body[p] == ')') : 0;
			CHECK(open >= 0 || (fprintf(stderr, "CHECK body %s\n", body), 0));
		}
		CHECK(!open || (fprintf(stderr, "CHECK body %s\n", body), 0));
		text_free(t);
		return;
	}
	if (*kind == 'K' || *w == '@' || !strcmp(kind, "Parameter")) return;
	Text *t = text_new(w, strlen(w));
	TsqlRd rd = { .t = t };
	size_t p = 0, n = strlen(w);
	for (int k, part = 0; p < n; part = !part) {
		size_t z = tsql_token(&rd, p, &k);
		CHECK(z > p && (part ? w[p] == '.' && z == p + 1 : k == TQ_WORD || k == TQ_IDENT || k == TQ_VAR) || (fprintf(stderr, "CHECK name <%s> %s\n", w, kind), 0));
		p = z;
	}
	text_free(t);
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	static const char *const path[] = { "ms/q.sql", "pg/q.sql", "ora/q.sql", "db2/q.sql" };
	static int up;
	static Buf *b[4];
	if (!up++) {
		char dir[] = "/tmp/fuzz_scopeXXXXXX";
		FILE *c;
		CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700));
		setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
		CHECK((c = fopen("homeros/sql", "w")) && !fchmod(fileno(c), 0600));
		fprintf(c, "p pg 127.0.0.1:1 me - pass=x\no oracle 127.0.0.1:1 me X pass=x\ni db2 127.0.0.1:1 me - pass=x\ndir %s/pg p\ndir %s/ora o\ndir %s/db2 i\n", dir, dir, dir);
		CHECK(!fclose(c));
		CHECK(!mkdir("ms", 0700) && !mkdir("pg", 0700) && !mkdir("ora", 0700) && !mkdir("db2", 0700));
		CHECK(!core_open(&e, path[0]));
		for (int i = 0; i < 4; i++) core_edit_file(&e, path[i], 1), sql_status(&e, b[i] = e.buf);
	}
	if (n < 3) return 0;
	static Editor in;
	in = e, in.buf = b[d[0] % 4];   /* a switch by :e reads its file: 30 ms */
	static char t[1 << 14];
	size_t len = 0, at = 0, k = 2 + d[1] % (n - 2);   /* the place is after word k, or in it */
	for (size_t i = 2; i < n && len < sizeof t - 32; i++) {
		if (i == k) at = len;
		len += (size_t)snprintf(t + len, sizeof t - len, "%s%s", words[d[i] % (sizeof words / sizeof *words)], d[i] & 128 ? "" : " ");
	}
	if (d[1] & 128) at += 1;
	if (at > len) at = len;
	CHECK(!text_delete(in.buf->text, 0, text_len(in.buf->text)) && !text_insert(in.buf->text, 0, t, len));
	if (d[1] & 64) scope_index(in.buf);
	else scope_index(b[(d[0] + 1) % 4]);   /* another's: made again */
	scope_names(&in, at, at, name, NULL);
	size_t z = at;   /* and the word there being typed */
	while (z < len && (t[z] == '_' || ((t[z] | 32) >= 'a' && (t[z] | 32) <= 'z'))) z++;
	scope_names(&in, at, z, name, NULL);
	return 0;
}
