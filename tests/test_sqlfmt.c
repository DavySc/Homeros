/* SQL formatting and checking (src/sqlfmt/: Bombus, built in).  Replays
   tests/test_sqlfmt.txt: texts with what the bombus command of the pinned
   commit printed for them (src/sqlfmt/record.py).  A range edits only its
   tokens' gaps, and the edit is trimmed to bytes that differ.  The
   findings come as diagnostics: over their word, with the extension's
   severities and the command's messages.  Then random token soup, where
   the result keeps every token (keywords may change case only) and, when
   no statement was kept as written, formatting it again changes nothing.
   A bombus.toml above the file sets the style, read again on every call;
   one with a mistake formats nothing and is an error at byte 0. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "text.h"
#include "sqlfmt.h"

static int kept;
static const char *path;   /* the file the texts are, NULL: none */

static void put(const char *file, const char *s)
{
	FILE *f = fopen(file, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}

/* the whole text formatted, applied */
static char *fmt(const char *src, size_t n, size_t a, size_t z, size_t *len)
{
	Text *t = text_new(src, n);
	CHECK(t);
	const char *r;
	size_t m;
	CHECK((kept = sqlfmt(path, t, &a, &z, &r, &m)) >= 0);
	CHECK(a <= z && z <= n);
	static char out[1 << 23];
	CHECK(n - (z - a) + m < sizeof out);
	/* the edit is as small as it can be */
	CHECK(!m || a == z || (r[0] != src[a] && r[m - 1] != src[z - 1]));
	memcpy(out, src, a);
	memcpy(out + a, r, m);
	memcpy(out + a + m, src + z, n - z);
	*len = n - (z - a) + m;
	text_free(t);
	return out;
}

/* a failing case's text, with control bytes as \xNN (a NUL would make
   grep in tools/planted.sh read the log as binary) */
static void show(const char *s, size_t n)
{
	for (size_t i = 0; i < n; i++)
		fprintf(stderr, (unsigned char)s[i] < 32 && s[i] != '\n' ? "\\x%02x" : "%c", (unsigned char)s[i]);
	fprintf(stderr, "\n---\n");
}

static int eq(const char *got, size_t n, const char *want) { return n == strlen(want) && !memcmp(got, want, n); }

/* the bytes outside spaces, tabs and line breaks, lower case */
static size_t squeeze(const char *s, size_t n, char *o)
{
	size_t k = 0;
	for (size_t i = 0; i < n; i++)
		if (!strchr(" \t\r\n", s[i])) o[k++] = s[i] >= 'A' && s[i] <= 'Z' ? (char)(s[i] + 32) : s[i];
	return k;
}

/* text s's findings hold one at byte a over [a, z), of severity sev,
   whose message starts with msg */
static void finding(const char *s, size_t n, size_t a, size_t z, int sev, const char *msg)
{
	Text *t = text_new(s, n);
	LspDiag *v;
	int nv = sqlfmt_check(path, t, &v), ok = 0;
	CHECK(t && nv >= 0);
	for (int i = 0; i < nv; i++) {
		ok |= v[i].a == a && v[i].z == z && v[i].fz == z && v[i].sev == sev && !strncmp(v[i].msg, msg, strlen(msg));
		free(v[i].msg);
	}
	free(v);
	text_free(t);
	if (!ok) fprintf(stderr, "no finding %zu-%zu %d \"%s\" in:\n", a, z, sev, msg), show(s, n);
	CHECK(ok);
}

static const char *const soup[] = {
	"select", "FROM", "where", "join", "Left", "on", "and", "or", "not", "group", "by", "order", "insert",
	"into", "values", "update", "set", "delete", "merge", "when", "then", "case", "else", "end", "begin",
	"if", "while", "return", "declare", "exec", "commit", "tran", "try", "catch", "create", "procedure",
	"as", "with", "union", "go", "x", "dbo.t", "NOCOUNT", "@x", "#t", "[a b]", "N'x'", "'a''b'", "1", ",",
	"(", ")", ";", ".", "=", "<>", "*=", ":", "-- c\n", "/* b */", "\n", "\n\n\n", "\r\n", "  ", "\t",
};

int main(void)
{
	FILE *f = fopen("tests/test_sqlfmt.txt", "rb");
	CHECK(f);
	static char rec[1 << 21];
	size_t rn = fread(rec, 1, sizeof rec, f), n, cases = 0;
	CHECK(rn < sizeof rec);
	fclose(f);
	for (char *p = strchr(rec, '\n') + 1, *e; p < rec + rn; cases++) {
		size_t in = strtoul(p, &e, 10), want = strtoul(e, &e, 10);
		const char *src = e + 1, *got = fmt(src, in, 0, in, &n);
		if (n != want || memcmp(got, src + in, n)) {
			fprintf(stderr, "case %zu:\n", cases);
			show(src, in), show(got, n), show(src + in, want);
			CHECK(0);
		}
		p = e + 1 + in + want;
	}
	CHECK(cases > 400);

	/* a range: only the second statement's gaps and words change */
	const char *two = "SELECT a,b FROM t\nSELECT c,d FROM u\n";
	const char *got = fmt(two, strlen(two), 18, strlen(two), &n);
	CHECK(eq(got, n, "SELECT a,b FROM t\nselect c, d from u\n"));
	got = fmt(two, strlen(two), 0, 18, &n);
	CHECK(eq(got, n, "select a, b from t\nSELECT c,d FROM u\n"));

	/* findings: lint a warning over its word, layout information, a
	   statement that does not parse an error, kept as written */
	const char *bad = "select MyCol from t where a=1 or b=2\nselect (\n";
	Text *t = text_new(bad, strlen(bad));
	LspDiag *v;
	int nv = sqlfmt_check(NULL, t, &v);
	CHECK(nv == 7 && v[0].a == 7 && v[0].z == 12 && v[0].fz == 12 && v[0].sev == 2);
	CHECK(!strcmp(v[0].msg, "caps: capitals in a name; fix: write the name in lowercase, where it is defined too"));
	CHECK(v[1].a == 26 && v[1].z == 27 && v[1].sev == 2 && !strncmp(v[1].msg, "or: ", 4));
	CHECK(v[2].a == 27 && v[2].z == 28 && v[2].sev == 3 && !strncmp(v[2].msg, "space: ", 7));
	CHECK(v[6].a == 37 && v[6].z == 43 && v[6].sev == 1 && !strncmp(v[6].msg, "parse: ", 7));
	for (int i = 0; i < nv; i++) free(v[i].msg);
	free(v);
	got = fmt(bad, strlen(bad), 0, strlen(bad), &n);
	CHECK(kept == 1 && eq(got, n, "select MyCol from t where a = 1 or b = 2\nselect (\n"));
	text_free(t);
	/* the extension's severities for the other rules (encoding an error,
	   newer T-SQL information); a word holds letters past ASCII and @;
	   the command's messages for indent and long lines */
	finding("select 1\0\n", 10, 8, 9, 1, "encoding: NUL bytes");
	const char *ver = "select 'a' || 'b', current_date\n";
	finding(ver, strlen(ver), 11, 12, 3, "version: || is new");
	finding(ver, strlen(ver), 19, 31, 3, "version: current_date is new");
	const char *word = "select M\xc3\xbf" "col, @MyVar from t\n";
	finding(word, strlen(word), 7, 13, 2, "caps: ");
	finding(word, strlen(word), 15, 21, 2, "caps: capitals in a variable name");
	const char *ind = "if 1 = 1\nbegin\n  select 1\nend\n";
	finding(ind, strlen(ind), 17, 23, 3, "indent: indented 2, should be 4: a statement in a block");
	static char lng[256];
	memcpy(lng, "select ", 7), memset(lng + 7, 'a', 194), lng[201] = '\n';
	finding(lng, 202, 0, 6, 2, "long: a line over 150 characters (201); fix: ");
	/* a set .. on without its ; ends there: the next statement is formatted
	   and its names keep their case (Bombus 0.5.0 and 0.5.1 read it as
	   the on's condition; PR 235's review) */
	const char *on = "set nocount on\n\nselect Abc,B from Tbl\n";
	got = fmt(on, strlen(on), 0, strlen(on), &n);
	CHECK(kept == 0 && eq(got, n, "set nocount on\n\nselect Abc, B from Tbl\n"));
	const char *proc = "create procedure p as\nset nocount on\nset identity_insert dbo.T on\n-- c\nupdate Tbl set Abc=1 where Kx=2\n";
	got = fmt(proc, strlen(proc), 0, strlen(proc), &n);
	CHECK(kept == 0 && eq(got, n, "create procedure p as\nset nocount on\nset identity_insert dbo.T on\n-- c\nupdate Tbl set Abc = 1 where Kx = 2\n"));
	/* a text whose result would grow past Bombus's limit is kept whole,
	   as one statement */
	static char grow[3019];
	size_t gn = 0;
	gn += (size_t)snprintf(grow + gn, sizeof grow - gn, "select 1\n");
	for (int i = 0; i < 300; i++) gn += (size_t)snprintf(grow + gn, sizeof grow - gn, "begin\n");
	gn += (size_t)snprintf(grow + gn, sizeof grow - gn, "select 1\n");
	for (int i = 0; i < 300; i++) gn += (size_t)snprintf(grow + gn, sizeof grow - gn, "end\n");
	got = fmt(grow, gn, 0, gn, &n);
	CHECK(gn == 3018 && kept == 1 && eq(got, n, grow));
	/* nested past Bombus's limit: an error, and the statement kept */
	static char deep[609];
	memcpy(deep, "select ", 7), memset(deep + 7, '(', 300), deep[307] = '1', memset(deep + 308, ')', 300);
	finding(deep, 608, 206, 207, 1, "depth: ");
	got = fmt(deep, 608, 0, 608, &n);
	CHECK(kept == 1 && eq(got, n, deep));

	/* one statement kept, though Bombus reports its parse problem twice */
	const char *open = "SELECT 1\nBEGIN\nSELECT 2\nSELECT 'x";
	got = fmt(open, strlen(open), 0, strlen(open), &n);
	CHECK(kept == 1 && eq(got, n, "select 1\nBEGIN\nselect 2\nSELECT 'x"));

	/* ClickHouse's source: no dialect of Bombus's, so nothing changes and
	   nothing is found, below any of its folders; next to it, as ever */
	char ch[] = "/tmp/sqlfmtXXXXXX", mk[400];
	const char *up = "SELECT 1\n";
	CHECK(mkdtemp(ch));
	snprintf(mk, sizeof mk, "mkdir -p %s/s/tests/queries && touch %s/s/tests/clickhouse-test %s/s/tests/queries/a.sql %s/a.sql", ch, ch, ch, ch);
	CHECK(!system(mk));
	/* 2: its path as typed in tests/, which names no folder of ClickHouse's */
	char p[128], back[1024];
	snprintf(p, sizeof p, "%s/s/tests", ch);
	CHECK(getcwd(back, sizeof back) && !chdir(p));
	for (int in = 0; in < 3; in++) {
		snprintf(p, sizeof p, in == 2 ? "queries/a.sql" : in ? "%s/s/tests/queries/a.sql" : "%s/a.sql", ch);
		path = p;
		got = fmt(up, strlen(up), 0, strlen(up), &n);
		CHECK(eq(got, n, in ? up : "select 1\n"));
		CHECK((t = text_new(up, strlen(up))) && (nv = sqlfmt_check(p, t, &v)) == !in);
		for (int i = 0; i < nv; i++) free(v[i].msg);
		free(v), text_free(t);
	}
	path = NULL;
	snprintf(mk, sizeof mk, "rm -r %s", ch);
	CHECK(!chdir(back) && !system(mk));

	/* the statements, each from its first token to its last */
	const char *three = "select 1;\nif 1 = 1 begin select 2 end\n";
	t = text_new(three, strlen(three));
	size_t (*u)[2], nu = sqlfmt_units(NULL, t, &u);
	CHECK(nu == 2 && u[0][0] == 0 && u[0][1] == 9 && u[1][0] == 25 && u[1][1] == 33);
	text_free(t);

	/* the nearest bombus.toml's style and severities, up from the file */
	char dir[] = "/tmp/test_sqlfmt-XXXXXX", sub[64], toml[64], file[80];
	CHECK(mkdtemp(dir));
	snprintf(sub, sizeof sub, "%s/sub", dir), snprintf(toml, sizeof toml, "%s/bombus.toml", dir), snprintf(file, sizeof file, "%s/q.sql", sub);
	CHECK(!mkdir(sub, 0700));
	put(toml, "keyword-case = \"upper\"\nlint.caps = \"error\"\n");
	path = file;
	const char *q = "select MyCol from t\n";
	got = fmt(q, strlen(q), 0, strlen(q), &n);
	CHECK(eq(got, n, "SELECT MyCol FROM t\n"));
	finding(q, strlen(q), 7, 12, 1, "caps: ");
	/* changed on disk: the next call reads it; a mistake keeps the text, as an error */
	put(toml, "keyword-case = \"loud\"\n");
	const char *wide = "select  MyCol from t\n";
	got = fmt(wide, strlen(wide), 0, strlen(wide), &n);
	CHECK(kept == 0 && eq(got, n, wide));
	char where[96];
	snprintf(where, sizeof where, "%s:1:16: config: keyword-case", toml);
	finding(q, strlen(q), 0, 0, 1, where);
	/* the statements need only the dialect: the mistake keeps them */
	t = text_new(three, strlen(three));
	CHECK(sqlfmt_units(path, t, &u) == 2);
	text_free(t);
	/* a text without a path reads none, not the current directory's */
	char cwd[4096];
	CHECK(getcwd(cwd, sizeof cwd) && !chdir(sub));
	put("bombus.toml", "keyword-case = \"upper\"\n");
	path = NULL;
	got = fmt(wide, strlen(wide), 0, strlen(wide), &n);
	CHECK(eq(got, n, "select MyCol from t\n"));
	CHECK(!unlink("bombus.toml") && !chdir(cwd));
	CHECK(!unlink(toml) && !rmdir(sub) && !rmdir(dir));

	static char src[4096], again[1 << 16], a[1 << 16], b[1 << 16];
	for (int round = 0; round < 3000; round++) {
		size_t sn = 0;
		for (unsigned k = rnd(80); k--; ) {
			const char *w = soup[rnd(sizeof soup / sizeof *soup)];
			size_t l = strlen(w);
			if (sn + l + 1 >= sizeof src) break;
			memcpy(src + sn, w, l), sn += l;
			if (rnd(4)) src[sn++] = ' ';
		}
		got = fmt(src, sn, 0, sn, &n);
		CHECK(squeeze(src, sn, a) == squeeze(got, n, b) && !memcmp(a, b, squeeze(src, sn, a)));
		if (kept) continue;
		memcpy(again, got, n);
		size_t m;
		const char *twice = fmt(again, n, 0, n, &m);
		if (m != n || memcmp(twice, again, n)) {
			fprintf(stderr, "not stable:\n%.*s\n---\n%.*s\n", (int)n, again, (int)m, twice);
			CHECK(0);
		}
	}
	return 0;
}
