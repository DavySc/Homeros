/* The comparison of two queries (src/sql/same.h, flow_over) on any text: the
   first bytes make two queries of SQL's words, the rest is both the server's
   answer about their tables and the answer to the databases.  For SQL Server
   a query taken is alone (it runs what stands behind one with no ; between):
   outside brackets a WITH as its grammar has it, the query's own brackets
   and an OPTION. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../src/sql/flow.h"
#include "../src/sql/same.h"
#include "tsql.h"

static const char *const tok[] = {
	"select ", "from ", "where ", "with ", "as ", "(", ")", ",", ";", "union ", "order by ", "option ", "top ", "into ", "for ", "update ", "t", "a", "dbo", ".", "[t]", "'", "\n", "--", "1 ", "'x' ", "recursive ", "offset ", "exec ", "= ", "set ", "'2026-01-05' ",
};

/* q's tokens outside brackets, () for one of those: a name as n; 0 when q has
   a ')' too many, a batch that runs nothing */
static int frame(const Str *q, Str *o)
{
	Text *y = text_new(q->s, q->n);
	TsqlRd r = { .t = y };
	int k, in = 0;
	if (!y) abort();
	for (size_t i = 0, e; (e = tsql_token(&r, i, &k)) > i; i = e) if (k == TQ_PUNCT) in += (tsql_byte(&r, i) == '(') - (tsql_byte(&r, i) == ')');
	if (in < 0) return text_free(y), 0;
	for (size_t i = 0, e; (e = tsql_token(&r, i, &k)) > i; i = e) {
		int c = k == TQ_PUNCT ? tsql_byte(&r, i) : 0;
		if (r.open || (c == ')' && !in)) abort();
		if (c == '(' && !in++) str_addz(o, "( ");
		else if (c == ')' && !--in) str_addz(o, ") ");
		else if (in || k == TQ_SPACE || k == TQ_COMMENT) continue;
		else {
			static const char *const w[] = { "with", "as", "select", "from", "option", "*", "," };
			size_t j = 0;
			while (j < 7 && (strlen(w[j]) != e - i || strncasecmp(q->s + i, w[j], e - i))) j++;
			str_addf(o, "%s ", j < 7 ? w[j] : k == TQ_WORD || k == TQ_IDENT ? "n" : k == TQ_VAR || k == TQ_STRING || k == TQ_NUMBER ? "v" : "?");
		}
	}
	if (in) abort();
	return text_free(y), 1;
}

static int past(const char **p, const char *w) { size_t n = strlen(w); return !strncmp(*p, w, n) && (*p += n, 1); }

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	Str q[2] = { 0 }, o = { 0 }, rest = { 0 }, show = { 0 };
	if (n < 2) return 0;
	int kind = *d & 1 ? 'p' : 0;
	size_t i = 1;
	for (int k = 0; k < 2; k++) {
		for (; i < n && d[i] != 255; i++) if (d[i] < 32 ? str_addz(&q[k], tok[d[i]]) : str_add(&q[k], (const char *)d + i, 1)) abort();
		i += i < n;
		if (str_add(&q[k], "", 1)) abort();
	}
	for (int k = 0; k < 2; k++) {
		FlowTable h = { "dbo", "t", 1, 0 };
		Text *t = text_new(q[k].s, q[k].n - 1);
		o.n = 0;
		int r = t ? flow_over(t, 0, q[k].n - 1, kind, "", &h, 1, 0, &o) : -1;
		if (r > 0 || r < -4) abort();
		show.n = 0;
		if (!r && !kind && frame(&o, &show)) {
			const char *p = show.s;
			if (past(&p, "with ")) do {
				if (!past(&p, "n ") && !past(&p, "v ") && !past(&p, "with ") && !past(&p, "as ") && !past(&p, "select ") && !past(&p, "from ") && !past(&p, "option ") && !past(&p, "* ") && !past(&p, "? ")) abort();   /* any one token, for the server to refuse */
				past(&p, "( ) ");
				if (!past(&p, "as ( ) ")) abort();
			} while (past(&p, ", "));
			if (past(&p, "select * from ( ) n ") || past(&p, "( ) ")) past(&p, "option ( ) ");
			if (*p) abort();
		}
		if (t) text_free(t);
	}
	/* rows of numbers and what is there, a table's name among them, columns of any type; then the same bytes as an answer */
	for (size_t j = i; j < n; j++) if (d[j] < 32 ? str_addf(&rest, "%s", (const char *const[]){ "\xff" "1\t1\t0\tdbo\tt\t1\n", "\xff" "1\t2\t0\tdbo\ta\t1\n", "\xff" "2\t1\t1\ta\tint not null\t0\n", "\xff" "2\t1\t2\tt\tvarchar(2)\t0\n", "\xff" "2\t2\t1\tb\tdate not null\t0\n", "\xff" "2\t2\t2\ta\tint\t0\n",
		"\xff" "3\t1\t1\t1\t\t0\n", "\xff" "3\t2\t1\t1\t\t0\n", "\xff" "4\t2\t5\t2\t1\t1\n", "\xff" "4\t1\t6\t1\t2\t2\n", "\xfe" "homeros_db\n", "\xff" "3\n", "\xfe" "a\tb\n", "\xff" "1\t2\n", "\xff" "1\t\xfdNULL\n", "\xfb\n",
		"\xff" "2\t1\t3\tz\t", "\xff" "2\t2\t3\tz\t", "\t0\n", "numeric(", "decimal(", "varchar(", "datetime2", "time", "bit(8)", "uuid", "jsonb", "timestamp", "0", "\t", " not null", "\xfc" }[d[j]]) : str_add(&rest, (const char *)d + j, 1)) abort();
	Same *m = same_new(kind, text_new(q[0].s, q[0].n - 1), text_new(q[1].s, q[1].n - 1), "DECLARE @a int = 3; ");
	int ran, some;
	o.n = show.n = 0;
	if (!m) abort();
	if (!same_ask(m, &o) && (o.n = 0, same_tables(m, &rest)) >= 0)
		for (int k = 0; k < 24; k++) if (same_db(m, k, &o)) abort();
	if (m && rest.n) {
		int r = same_judge(m, &rest, &show, &ran, &some);
		if (r < 0 || ran < 0 || some > ran || (r && !show.n)) abort();
	}
	same_free(m), str_free(&q[0]), str_free(&q[1]), str_free(&o), str_free(&rest), str_free(&show);
	return 0;
}
