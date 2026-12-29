/* libFuzzer: texts decoded from the input as clause words and raw bytes, a
   query and its :Why condition (after a byte 255), through package 22's row
   counts (flow.c), and the input as their answer: the steps are inside the
   text and in order, a SELECT's first one says so, the notes are on lines of
   the text, in order and ended.  The text's preview too.  Both are, for SQL
   Server, queries alone in their brackets (alone). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "../src/sql/flow.h"
#include "tsql.h"

static const char *const tok[32] = {
	"select ", "from ", "where ", "and ", "or ", "group by ", "having ", "join ", "on ", "left ", "outer ", "cross ", "apply ",
	"with ", "as ", "union ", "case ", "end ", "between ", "distinct ", "order by ", "for ", "connect by ", "t", "t.a = 1 ", "(", ")", ",", ";", "'", "\n", "--",
};
static const char *const more[15] = { "update ", "delete ", "set ", "= ", "+= ", "output ", "option ", "returning ", "using ", "top ", "x.", "default ", "[a b] ", "trim(", "exec " };   /* bytes 240 on */

/* bytes of d up to n or a 255 into o; how many it took */
static size_t words(const uint8_t *d, size_t n, Str *o)
{
	size_t i = 0;
	for (; i < n && d[i] != 255; i++) if (d[i] < 32 ? str_addz(o, tok[d[i]]) : d[i] >= 240 ? str_addz(o, more[d[i] - 240]) : str_add(o, (const char *)d + i, 1)) abort();
	if (str_add(o, "", 1)) abort();
	return i < n ? i + 1 : i;
}

/* SQL Server's text q: outside brackets only its WITH, its brackets, UNION ALL,
   an OPTION and, of counts, each statement's last ;.  Text of the input that is
   in brackets is a part of a query or refused; a batch with a ')' too many
   runs nothing. */
static void alone(Str *q, int one)
{
	if (str_add(q, "", 1)) abort();
	q->n--;   /* the NUL stays behind it */
	Text *y = text_new(q->s, q->n);
	TsqlRd rd = { .t = y };
	int k, in = 0, sel = 0, opt = 0;   /* sel: a query in its brackets ended; opt: its OPTION too */
	size_t open = 0;
	if (!y) abort();
	for (size_t i = 0, e; (e = tsql_token(&rd, i, &k)) > i; i = e) if (k == TQ_PUNCT) in += (tsql_byte(&rd, i) == '(') - (tsql_byte(&rd, i) == ')');
	if (in < 0) { text_free(y); return; }
	for (size_t i = 0, e; (e = tsql_token(&rd, i, &k)) > i; i = e) {
		int c = k == TQ_PUNCT ? tsql_byte(&rd, i) : 0, w = !in && k != TQ_SPACE && k != TQ_COMMENT;
		if (rd.open || (c == ')' && !in)) abort();
		if (c == '(' && !in++) {
			open = i;
			if (sel && !opt) abort();
		} else if (c == ')' && !--in) sel |= !strncmp(q->s + open, "(select ", 8) && tsql_byte(&rd, i - 1) == '\n';
		else if (w && c == ';') { if (one || !sel) abort(); sel = opt = 0; }
		else if (w && sel) {
			if (!opt && e - i == 6 && !strncasecmp(q->s + i, "option", 6)) opt = 1;
			else if (!opt && !strncmp(q->s + i, "union all (select ", 18)) sel = 0, e = i + 10;
			else abort();
		}
	}
	if (in || (one && !sel)) abort();
	text_free(y);
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	static const char kinds[] = { 0, 'p', 'd', 'o' };
	Str s = { 0 }, w = { 0 };
	if (!n) return 0;
	size_t a = 1 + words(d + 1, n - 1, &s);
	words(d + a, n - a, &w);
	const char *why = w.s;
	size_t k = s.n - 1;
	s.s[k] = '\n';
	/* the input again behind the query: a read past its end finds bytes */
	if (str_add(&s, (const char *)d, n) || str_add(&s, "\n", 1)) abort();
	Text *t = text_new(s.s, s.n);
	Str q = { 0 }, v = { 0 }, x = { 0 };
	if (!t) abort();
	long nf = flow(t, 0, k, kinds[*d % 4], why, &q, &v);
	Str p = { 0 };
	int r = preview(t, 0, k, kinds[*d % 4], &p);
	if (r > 0 || r < -4 || (!r && !p.n)) abort();
	if (!r && *d % 4 == 0) alone(&p, 1);
	if (nf > 0 && *d % 4 == 0) alone(&q, 0);
	str_free(&p);
	const FlowStep *f = (const FlowStep *)v.s;
	if (nf == -2) v.n = q.n = 0, nf = 0;   /* a table variable: not counted */
	if (nf != (long)(v.n / sizeof *f) || !nf != !q.n) abort();
	for (long i = 0; i < nf; i++) if (!f[i].at || f[i].at > k || (i && f[i].at < f[i - 1].at) || (!i && !f[i].first)) abort();
	/* an answer of a row for each step, and the input's own bytes */
	Str ans = { 0 };
	for (long i = 0; i < nf; i++) str_addf(&ans, "\xff%ld\t%u\n", i, d[(size_t)i % n]);
	if (str_add(&ans, (const char *)d, n)) abort();
	if (nf > 0 && !flow_notes(t, &v, *why, ans.s, ans.n, &x)) {
		const FlowNote *o = (const FlowNote *)x.s;
		for (size_t i = 0; i < x.n / sizeof *o; i++)
			if (o[i].line >= text_lines(t) || (i && o[i].line < o[i - 1].line) || !memchr(o[i].s, 0, sizeof o[i].s)) abort();
	}
	str_free(&s), str_free(&w), str_free(&ans), str_free(&q), str_free(&v), str_free(&x);
	text_free(t);
	return 0;
}
