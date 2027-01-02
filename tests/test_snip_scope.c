/* What scope_names offers, held to what each server accepts: snip_scope.txt
   has random queries (nested, common table expressions, laterals, one
   name in many tables) with a place, and every column name and alias.column the
   server took there (src/snip/conform/scope.py).  Offered but refused is a
   wrong name; accepted but not offered a missing one.  And the window
   functions offered, held to snip_windows.txt: a query, a label, its place,
   its note and its SQL (no place: not offered). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "snip.h"
#include "sql.h"
#include "../src/snip/scope.h"

static char got[8192], aliases[1024], bad[16384], wins[1 << 16];
static void wrong(const char *sign, const char *w) { strcat(strcat(strcat(bad, sign), w), " "); }
static void names(void *ctx, const char *w, const char *kind, const char *menu, int pri, const char *body)
{
	(void)ctx, (void)pri;
	if (body) { size_t n = strlen(wins); CHECK((size_t)snprintf(wins + n, sizeof wins - n, "\n%d\t%s\t%s\t%s\n", pri, w, menu, body) < sizeof wins - n); }
	if (!strcmp(kind, "Column")) strcat(strcat(got, w), " ");
	else if (!strcmp(kind, "Alias") || !strcmp(kind, "Table")) strcat(strcat(aliases, w), " ");
}
/* word w (n bytes) is in the list of words */
static int in(const char *list, const char *w, size_t n)
{
	for (const char *p = list; (p = strstr(p, w)); p++)
		if ((p == list || p[-1] == ' ') && p[n] == ' ') return 1;
	return 0;
}
/* the names after pre typed at the place of query q */
static void ask(Editor *e, const char *head, const char *q, const char *pre)
{
	size_t at = strlen(head) + (size_t)(strchr(q, '|') - q), n = strlen(pre);
	char t[8192];
	snprintf(t, sizeof t, "%s%.*s%s%s\n", head, (int)(strchr(q, '|') - q), q, pre, strchr(q, '|') + 1);
	core_edit(e, 0, text_len(e->buf->text), t, strlen(t));
	*got = *aliases = *wins = 0, scope_index(e->buf), scope_names(e, at + n, at + n, names, NULL);
}

int main(void)
{
	FILE *f = fopen("tests/snip_scope.txt", "r"), *w = fopen("tests/snip_words.txt", "r"), *v = fopen("tests/snip_windows.txt", "r"), *c;
	char dir[] = "/tmp/snip_scopeXXXXXX", *line = NULL;
	CHECK(f && v && mkdtemp(dir) && !chdir(dir) && !mkdir("homeros", 0700) && !mkdir("ms", 0700) && !mkdir("pg", 0700) && !mkdir("ora", 0700) && !mkdir("db2", 0700) && !mkdir("ch", 0700));
	setenv("XDG_CONFIG_HOME", dir, 1);
	/* the folders say the dialects; no server is asked */
	CHECK((c = fopen("homeros/sql", "w")) && !fchmod(fileno(c), 0600));
	fprintf(c, "p pg 127.0.0.1:1 me - pass=x\no oracle 127.0.0.1:1 me X pass=x\ni db2 127.0.0.1:1 me - pass=x\nc clickhouse 127.0.0.1:1 me - pass=x\ndir %s/pg p\ndir %s/ora o\ndir %s/db2 i\ndir %s/ch c\n", dir, dir, dir, dir);
	CHECK(!fclose(c));
	size_t cap = 0;
	int n = 0, nbad = 0;
	static Editor e;
	CHECK(!core_open(&e, "ms/q.sql"));
	while (getline(&line, &cap, f) > 0) {
		char *d = strtok(line, "\t"), *q = strtok(NULL, "\t"), *ok = strtok(NULL, "\n"), want[4096], path[32];
		*bad = 0;
		snprintf(want, sizeof want, "%s ", ok ? ok : "");
		snprintf(path, sizeof path, "%s/q.sql", d);
		core_edit_file(&e, path, 1), sql_status(&e, e.buf);
		const char *head = "create table t1 (a int, b int, c int);\ncreate table t2 (b int, d int);\ncreate table t3 (a int, e int);\ncreate table t4 (f int);\n";
		ask(&e, head, q, "");
		char all[sizeof aliases];
		strcpy(all, aliases);
		/* bare: what is offered is taken; what is taken bare is offered so */
		for (char *w = got, *z; (z = strchr(w, ' ')); w = z + 1) if (*z = 0, !in(want, w, strlen(w))) wrong("+", w); else *z = ' ';
		for (const char *w = want, *z; (z = strchr(w, ' ')); w = z + 1) {
			char x[64];
			snprintf(x, sizeof x, "%.*s", (int)(z - w), w);
			char *dot = strchr(x, '.'), k = dot ? dot[1] : *x;
			int one = 0;   /* offered as Q.name */
			for (const char *p = got; (p = strchr(p, '.')); p++) one |= p[1] == k && p[2] == ' ';
			/* (Oracle takes a name two tables of a MERGE have) */
			if (!dot) { if (k && !in(got, x, 1) && !(*d == 'o' && one)) wrong("-", x); continue; }
			/* a name two tables have is offered as Q.name, of one of them at least */
			if (!in(want, dot + 1, 1) && !one) wrong("-", x);
			*dot = 0;
			if (!in(all, x, strlen(x))) wrong("-", x);
		}
		/* after Q. exactly Q's columns there */
		static const char *const qs[] = { "t1", "t2", "t3", "t4", "x", "y", "z", "v", "w", "c1", "c2" };
		for (size_t i = 0; i < sizeof qs / sizeof *qs; i++) {
			char pre[8], x[64];
			snprintf(pre, sizeof pre, "%s.", qs[i]);
			ask(&e, head, q, pre);
			for (const char *k = "abcdefghpq"; *k; k++) {
				int has = in(got, (char[]){ *k, 0 }, 1), takes = (snprintf(x, sizeof x, "%s%c", pre, *k), in(want, x, strlen(x)));
				/* (Oracle looks on for x.a in the outer blocks when the nearest x has no a) */
				if (has != takes && !(*d == 'o' && *got && takes)) wrong(has ? "+" : "-", x);
			}
			if (in(all, qs[i], strlen(qs[i])) && !*got) wrong("+", qs[i]);
		}
		n++;
		if (*bad) nbad++, fprintf(stderr, "%s: %s\n  %s\n", d, q, bad);
	}
	int nw = 0;
	while (getline(&line, &cap, v) > 0) {
		char path[32], want[2048], *t[6];
		if (*line == '#') continue;
		t[0] = strtok(line, "\t"), t[1] = strtok(NULL, "\t"), t[2] = strtok(NULL, "\t\n"), t[3] = strtok(NULL, "\t"), t[4] = strtok(NULL, "\t"), t[5] = strtok(NULL, "\n");
		for (char *p = t[1]; (p = strstr(p, "\\n")); ) *p++ = ' ', *p++ = '\n';
		snprintf(path, sizeof path, "%s/q.sql", t[0]);
		core_edit_file(&e, path, 1), sql_status(&e, e.buf);
		ask(&e, "", t[1], "");
		snprintf(want, sizeof want, t[5] ? "\t%s\t%s\t%s\n" : "\t%s\t", t[2], t[4], t[5]);
		const char *at = strstr(wins, want);
		if (!at != !t[5] || (at && at[-1] != *t[3])) nbad++, fprintf(stderr, "%s: %s\n  %s: %s", t[0], t[1], t[5] ? "not offered so" : "offered", want), fprintf(stderr, "%s", wins);
		nw++;
	}
	CHECK(nw > 20);
	/* any name of up to four of these characters as scope_quote writes it is
	   one token, and is that name again when read back (the rest:
	   design/proofs/Quote.lean) */
	static const char ab[] = "aB1_]\"[ .$#'";
	static const char *const dirs[] = { "ms", "pg", "ora", "ch" };
	int nq = 0, base = sizeof ab - 1;
	*bad = 0;
	for (int k = 0; k < 4; k++) {
		char path[32];
		snprintf(path, sizeof path, "%s/q.sql", dirs[k]);
		core_edit_file(&e, path, 1), sql_status(&e, e.buf);
		int dia = scope_dialect(e.buf->text);
		for (int i = 1; i < base * base * base * base; i++) {
			char w[5], o[SCOPE_NAME], q[200];
			int m = 0;
			for (int x = i; x; x /= base) w[m++] = ab[x % base];
			w[m] = 0;
			const char *is = scope_quote(o, w, dia);
			size_t l = strlen(is);
			snprintf(q, sizeof q, "create table t (%s int);\nselect 1 from t x where |", is);
			ask(&e, "", q, "x.");
			/* (an unquoted name of Oracle's comes in the statement's small letters) */
			if ((dia == 'o' ? strncasecmp : strncmp)(got, is, l) || strcmp(got + l, " ")) if (strlen(bad) < 2000) wrong("\nquoted ", is), wrong("read ", got);
			nq++;
		}
	}
	/* a name too long for o is no name, one that fits is whole */
	for (size_t i = 1; i < SCOPE_NAME + 9; i++) {
		char n[SCOPE_NAME + 9], o[SCOPE_NAME];
		memset(n, 'a', i), n[i - 1] = ']', n[i] = 0;
		const char *q = scope_quote(o, n, 0);
		CHECK(i > SCOPE_NAME - 4 ? !*q : strlen(q) == i + 3);
		memset(n, ']', i);
		CHECK(2 * i > SCOPE_NAME - 3 ? !*scope_quote(o, n, 0) : strlen(scope_quote(o, n, 0)) == 2 * i + 2);
	}
	const char *plain = "_Ab$1";   /* no quotes where ClickHouse needs none */
	CHECK(scope_quote((char[SCOPE_NAME]){ 0 }, plain, 'c') == plain);
	CHECK(!*scope_quote((char[SCOPE_NAME]){ 0 }, "", 0));   /* the text of one longer than that */
	/* the words each server refused as a bare column are quoted
	   (reviews/pr-331-repro/kw.py tries every one) */
	for (int k = 0; k < 4; k++) {
		char b[32], o[SCOPE_NAME];
		int nk = 0;
		CHECK(w && fscanf(w, "%31s", b) == 1 && !strcmp(b, dirs[k]));
		while (fscanf(w, "%31s", b) == 1) {
			for (char *p = b; k == 2 && *p; p++) *p = (char)toupper((unsigned char)*p);
			if (scope_quote(o, b, "\0poc"[k]) == b) wrong("\nnot quoted: ", b);
			nk++;
			if (fgetc(w) == '\n') break;
		}
		CHECK(nk > (k < 3 ? 100 : 6));   /* ClickHouse refuses seven */
	}
	fclose(w);
	CHECK(!*bad || (fprintf(stderr, "%s\n", bad), 0));
	fprintf(stderr, "test_snip_scope: %d names in quotes read back\n", nq);
	free(line), fclose(f), fclose(v), core_free(&e);
	fprintf(stderr, "test_snip_scope: %d of %d queries differ from their server\n", nbad, n);
	CHECK(n > 0);
	return nbad != 0;
}
