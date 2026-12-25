/* Package 22: Db2 for i's client without a server (CI has none).  The
   main and the cancel's connections are socket pairs still in the clear;
   the replies are templates with no parameters. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "check.h"
#include "../src/sql/db2.h"

/* a reply with return code rc (100: the end of the rows) and one parameter cp, n bytes at v (none: cp 0) */
static int reply(Db2 *d, unsigned rc, unsigned cp, const char *v, size_t n)
{
	Str b = {0};
	size_t k = cp ? 6 + n : 0;
	int r = net_put(&b, 40 + k, 4) || str_add(&b, (char[30]){0}, 30) || net_put(&b, rc > 0, 2) || net_put(&b, rc, 4) || (cp && (net_put(&b, k, 4) || net_put(&b, cp, 2) || str_add(&b, v, n)))
		|| str_add(&d->m.in, b.s, b.n) || db2_parse(d, &d->m);
	str_free(&b);
	return r;
}

/* sql run, each statement answered at once: sql's end of each, as an @ in at */
static const char *cuts(Db2 *d, const char *sql)
{
	static char at[16384];
	CHECK(strlen(sql) < sizeof at && !db2_query(d, strcpy(at, sql)));
	while (d->state == DB2_BUSY) {
		size_t k = d->next;
		if (at[k - 1] == ';') at[k - 1] = '@';
		CHECK(!reply(d, 0, 0, NULL, 0));
	}
	return at;
}

int main(void)
{
	int m[2], k[2];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, m) && !socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, k));
	/* a cancelled statement ends while the cancel's connection is still
	   open: no new query until it closes, or the cancel could hit that one
	   (PgCancel.tla's rule) */
	Db2 d = { .m.net.fd = m[0], .m.net.tls = 1, .kill.net.fd = k[0], .kill.net.tls = 1, .state = DB2_CANCEL, .quiet = 1, .ccsid = 37 };
	d.m.step = 6;   /* S_EXEC (db2.c) */
	CHECK(!reply(&d, 0, 0, NULL, 0));
	CHECK(d.state == DB2_CANCEL && db2_query(&d, "DELETE FROM T") == -1);
	CHECK(!db2_io(&d, 0) && d.state == DB2_CANCEL);
	close(k[1]);
	CHECK(!db2_io(&d, 0) && d.state == DB2_READY && !d.quiet && d.kill.net.fd == -1);
	d.m.net.tls = 0;   /* no TLS to talk through from here */
	/* an empty statement does not end the batch: two statements, two replies */
	CHECK(!db2_query(&d, "DELETE FROM T;;\n-- a note\n;\nDELETE FROM U;") && !reply(&d, 0, 0, NULL, 0));
	CHECK(d.state == DB2_BUSY && !reply(&d, 0, 0, NULL, 0) && d.state == DB2_READY);
	/* a script cut where a real Db2's parser has its statements end (db2split.sql) */
	char all[16384], *p;
	FILE *f0 = fopen("tests/db2split.sql", "r");
	CHECK(f0);
	size_t an = fread(all, 1, sizeof all - 1, f0);
	fclose(f0);
	all[an] = 0;
	CHECK(an < sizeof all - 1 && (p = strstr(all, "CREATE")));
	char *was = strdup(p);
	CHECK(was);
	for (char *q = p; (q = strstr(q, "\n@\n")); ) q[1] = ';';
	CHECK(!strcmp(cuts(&d, p), was));
	free(was);
	/* what no Db2 takes as a statement goes out whole all the same, or its
	   second DELETE would run whatever the IF says; a label Db2 for i takes
	   and Db2 for Linux does not; no last ; and no END */
	static const char *const one[] = {
		"IF 1 = 0 THEN DELETE FROM A; DELETE FROM B; END IF@ SELECT 1 FROM T@", "WHILE A > 0 DO DELETE FROM A; DELETE FROM B; END WHILE@DELETE FROM C",
		"FOR V AS SELECT A FROM T DO DELETE FROM A; DELETE FROM B; END FOR@", "CASE A WHEN 1 THEN DELETE FROM A; ELSE DELETE FROM B; END CASE@DELETE FROM C@",
		"L1: LOOP DELETE FROM A; LEAVE L1; END LOOP L1@DELETE FROM C@", "\"L 1\" : /* a */ BEGIN NOT ATOMIC END@DELETE FROM C@",
		"BEGIN WHILE X <> ARR[I] DO SET I = 1; END WHILE; DELETE FROM A; END@", "BEGIN WHILE X < 1. DO SET I = 1; END WHILE; DELETE FROM A; END@",
		"BEGIN IF O. CASE = 1 THEN BEGIN DELETE FROM A; END; END IF; DELETE FROM B; END@", "BEGIN SET X = CASE WHEN A = 1 THEN BEGIN ELSE IF END; END@ DELETE FROM B@", "SELECT BEGIN FROM T@ DELETE FROM U@", "VALUES 1@ -- the end; of it\n", "BEGIN IF A = 1 THEN DELETE FROM A; END; DELETE FROM B; ",
	};
	for (size_t i = 0; i < sizeof one / sizeof *one; i++) {
		char t[160];
		for (p = strcpy(t, one[i]); (p = strchr(p, '@')); ) *p = ';';
		CHECK(!strcmp(cuts(&d, t), one[i]));
	}
	/* no statement starts with an END: a cut that leaves one, or a stray one, runs nothing at all */
	d.out.n = 0;
	CHECK(!db2_query(&d, "DELETE FROM A;\nBEGIN END; END IF; DELETE FROM B") && d.state == DB2_READY && !strcmp(d.out.s, NET_ERR "Nothing was run: no BEGIN, IF, CASE or loop is open here for this END (at character 27)" NET_ERR "\n"));
	/* a SELECT in parentheses is prepared for its rows, not executed */
	CHECK(!db2_query(&d, "(SELECT 1 FROM T) UNION (SELECT 2 FROM T)") && d.m.step == 4 && !reply(&d, 0, 0, NULL, 0) && d.state == DB2_READY);
	/* a CHAR(5) in CCSID 1208 that is no UTF-8: no byte of it is a mark (net.h) */
	const char f[64] = {[7] = 1, [16 + 2] = 452 >> 8, 452 & 255, [16 + 7] = 5, [16 + 12] = 1208 >> 8, (char)(1208 & 255)};
	const char v[25] = {[7] = 1, [9] = 1, [19] = 5, 'a', '\xFF', 'b', '\xFC', 'c'};
	d.out.n = 0;
	CHECK(!db2_query(&d, "SELECT A FROM T") && !reply(&d, 0, 0x3812, f, sizeof f) && !reply(&d, 100, 0x380E, v, sizeof v));
	const char want[] = NET_HEAD "\n" NET_ROW "a\xEF\xBF\xBD" "b\xEF\xBF\xBD" "c\n" NET_END;
	CHECK(d.out.n == sizeof want - 1 && !memcmp(d.out.s, want, sizeof want - 1));
	/* a CALL's result sets (SQLERRD(2) counts them; its warning 466 is not shown): each opened, fetched and ended
	   in turn, then the next statement; one that does not open ends them; a cancel opens none; an UPDATE has none */
	char ca[136] = {[103] = 2, [131] = '\xF0', '\xF1', '\xF0', '\xF0', '\xC3'};
	d.out.n = 0;
	CHECK(!db2_query(&d, "/* c */ call P(); DELETE FROM A") && !reply(&d, 466, 0x3807, ca, sizeof ca) && !d.out.n && d.left == 2);
	CHECK(!reply(&d, 0, 0x3812, f, sizeof f) && !reply(&d, 0, 0x380E, v, sizeof v) && d.left == 2 && !reply(&d, 100, 0, NULL, 0) && d.left == 1);
	CHECK(!reply(&d, 0, 0x3812, f, sizeof f) && !reply(&d, 100, 0, NULL, 0) && !d.left && d.state == DB2_BUSY && d.dml && !reply(&d, 0, 0, NULL, 0) && d.state == DB2_READY);
	const char sets[] = NET_HEAD "\n" NET_ROW "a\xEF\xBF\xBD" "b\xEF\xBF\xBD" "c\n" NET_END NET_HEAD "\n" NET_END NET_END;
	CHECK(d.out.n == sizeof sets - 1 && !memcmp(d.out.s, sets, sizeof sets - 1));
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 466, 0x3807, ca, sizeof ca) && !reply(&d, (unsigned)-501, 0x3807, ca, sizeof ca) && d.state == DB2_READY);
	CHECK(!db2_query(&d, "CALL P()") && (d.state = DB2_CANCEL) && !reply(&d, 466, 0x3807, ca, sizeof ca) && d.state == DB2_READY);
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 466, 0x3807, ca, sizeof ca) && !reply(&d, 0, 0x3812, f, sizeof f) && (d.state = DB2_CANCEL) && !reply(&d, 0, 0x380E, v, sizeof v) && d.state == DB2_READY);
	d.out.n = 0;
	CHECK(!db2_query(&d, "UPDATE A SET B = 1") && !reply(&d, 466, 0x3807, ca, sizeof ca) && d.state == DB2_READY && d.out.n && strstr(d.out.s, "0100C"));
	ca[103] = 0, d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 462, 0x3807, ca, sizeof ca) && d.state == DB2_READY && strstr(d.out.s, "0100C"));   /* any other warning is */
	/* a CHAR(1) in each EBCDIC table, at a byte where they differ */
	static const struct { int ccsid; char b; const char *t; } eb[] = {{37, '\x43', "\xC3\xA4"}, {1140, '\x9F', "\xE2\x82\xAC"}, {273, '\xC0', "\xC3\xA4"}};
	for (int i = 0; i < 3; i++) {
		const char c[64] = {[7] = 1, [16 + 2] = 452 >> 8, 452 & 255, [16 + 7] = 1, [16 + 12] = (char)(eb[i].ccsid >> 8), (char)eb[i].ccsid};
		const char w[21] = {[7] = 1, [9] = 1, [19] = 1, eb[i].b};
		char t[32];
		snprintf(t, sizeof t, NET_HEAD "\n" NET_ROW "%s\n" NET_END, eb[i].t);
		d.out.n = 0;
		CHECK(!db2_query(&d, "SELECT A FROM T") && !reply(&d, 0, 0x3812, c, sizeof c) && !reply(&d, 100, 0x380E, w, sizeof w));
		CHECK(d.out.n == strlen(t) && !memcmp(d.out.s, t, d.out.n));
	}
	/* the fuzzer's recorded SELECT (an IBM i 7.5's replies after two bytes for the fuzzer): each value's text */
	char rec[2048];
	FILE *g = fopen("tests/fuzz_sql_db2/select", "rb");
	CHECK(g);
	size_t rn = fread(rec, 1, sizeof rec, g);
	fclose(g);
	d.out.n = 0;
	CHECK(rn > 2 && !db2_query(&d, "SELECT 1") && !str_add(&d.m.in, rec + 2, rn - 2) && !db2_parse(&d, &d.m));
	const char row[] = NET_ROW "-12.50\tab\t" NET_NULL "\t3.14159\t-98.7\t1\t1.5E0\t2026-12-21\t0102\t\xC3\xA4\n" NET_END;
	CHECK(d.out.n > sizeof row && !memcmp(d.out.s + d.out.n - (sizeof row - 1), row, sizeof row - 1));
	db2_close(&d);
	close(m[1]);
	return 0;
}
