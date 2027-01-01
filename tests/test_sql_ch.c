/* Package 22: ClickHouse's client without a server (src/sql/ch.c): the
   test answers each request itself, on a socket of this thread, with the
   bytes a 26.10 server sends.  tests/flow_sql_ch.txt has a real one. */
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "check.h"
#include "../src/sql/ch.h"

static Ch c;
static int lst, port, srv[2] = {-1, -1};   /* the run's connection, the cancel's */
static char req[8192];

/* everything the client can do now */
static void pump(void)
{
	for (int quiet = 0; quiet < 3; ) {
		struct pollfd p[] = {{c.l.net.fd, POLLIN, 0}, {c.kill.net.fd, POLLIN, 0}};
		int r = poll(p, 2, 5);
		quiet = r > 0 ? 0 : quiet + 1;
		ch_io(&c, r > 0);
		if (c.state == CH_READY || c.state == CH_DEAD) return;
	}
}

/* the next request on connection k: its text, whole */
static const char *asked(int k)
{
	char b;
	pump();
	if (srv[k] >= 0 && !recv(srv[k], &b, 1, MSG_PEEK | MSG_DONTWAIT)) close(srv[k]), srv[k] = -1;
	if (srv[k] < 0) CHECK((srv[k] = accept(lst, NULL, NULL)) >= 0 && !setsockopt(srv[k], IPPROTO_TCP, TCP_NODELAY, &(int){1}, sizeof(int)));
	size_t n = 0, want = 0;
	for (char *h; !want || n < want; ) {
		long g = recv(srv[k], req + n, sizeof req - 1 - n, 0);
		CHECK(g > 0);
		req[n += (size_t)g] = 0;
		if (!want && (h = strstr(req, "\r\n\r\n"))) want = (size_t)(h + 4 - req) + strtoul(strstr(req, "Content-Length: ") + 16, NULL, 10);
	}
	CHECK(n == want);
	return req;
}

#define FMT "X-ClickHouse-Format: TabSeparatedWithNames\r\n"
#define TAG "X-ClickHouse-Exception-Tag: abcdefghijklmnop\r\n"
#define TOOK(read, rows, wrote) "X-ClickHouse-Summary: {\"read_rows\":\"" read "\",\"read_bytes\":\"8\",\"written_rows\":\"" wrote "\",\"result_rows\":\"" rows "\",\"elapsed_ns\":\"1500000\"}\r\n"

/* an answer: its status, header lines, body in chunks of cut bytes; fin 0: the server closes with no last chunk */
static void answer(int k, int status, const char *head, const char *body, size_t n, size_t cut, int fin)
{
	Str s = {0};
	int bad = str_addf(&s, "HTTP/1.1 %d X\r\nTransfer-Encoding: chunked\r\n%s" TAG "\r\n", status, head);
	for (size_t i = 0; i < n; i += cut) {
		size_t m = n - i < cut ? n - i : cut;
		bad = bad || str_addf(&s, "%zX\r\n", m) || str_add(&s, body + i, m) || str_addz(&s, "\r\n");
	}
	CHECK(!bad && (!fin || !str_addz(&s, "0\r\n\r\n")));
	for (size_t i = 0; i < s.n; i += cut) {   /* the socket's pieces cut too */
		size_t m = s.n - i < cut ? s.n - i : cut;
		CHECK(send(srv[k], s.s + i, m, MSG_NOSIGNAL) == (long)m);
		if (cut < 64) ch_io(&c, 1);
	}
	if (!fin) close(srv[k]), srv[k] = -1;
	str_free(&s);
	pump();
}
#define ANSWER(status, head, body) answer(0, status, head, body, sizeof body - 1, 4096, 1)

static int out(const char *want)   /* the text so far, the query ids as #n */
{
	Str t = {0};
	CHECK(!str_add(&c.out, "", 1));
	for (const char *p = c.out.s; *p; ) {
		size_t k = strlen(c.id);
		int id = !strncmp(p, c.id, k);
		CHECK(!str_add(&t, id ? "#" : p, 1));
		p += id ? k + 1 : 1;
	}
	CHECK(!str_add(&t, "", 1));
	int same = !strcmp(t.s, want);
	if (!same) fprintf(stderr, "want: %s\n got: %s\n", want, t.s);
	str_free(&t), c.out.n = 0;
	return same;
}

static void login(const char *db)
{
	CHECK(!ch_open(&c, "127.0.0.1", port, "davy", "p w", db, 1));
	const char *q = asked(0);
	CHECK(strstr(q, "X-ClickHouse-User: davy\r\nX-ClickHouse-Key: p w\r\n") && strstr(q, "\r\n\r\nSELECT version() FORMAT TSV") && !strstr(q, "session_check") && c.state == CH_LOGIN);
	ANSWER(200, "", "26.10.4.207\n");
}

/* the statements ch_query cuts sql into, each answered at once with nothing, each ended by @ */
static int cuts(const char *sql, const char *want)
{
	Str t = {0};
	CHECK(!ch_query(&c, sql));
	while (c.state == CH_BUSY) {
		CHECK(!str_addf(&t, "%s@", strstr(asked(0), "\r\n\r\n") + 4));
		ANSWER(200, "", "");
	}
	int same = !strcmp(t.n ? t.s : "", want);
	if (!same) fprintf(stderr, "want: %s\n got: %s\n", want, t.n ? t.s : "");
	str_free(&t), c.out.n = 0;
	return same;
}

int main(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	socklen_t an = sizeof a;
	alarm(60);   /* a request that never comes */
	lst = socket(AF_INET, SOCK_STREAM, 0);
	CHECK(lst >= 0 && !bind(lst, (struct sockaddr *)&a, sizeof a) && !listen(lst, 4) && !getsockname(lst, (struct sockaddr *)&a, &an));
	port = ntohs(a.sin_port);

	/* the login: the version, then the line's database as the session's; its connection closed */
	login("a`b\\c");
	CHECK(strstr(asked(0), "\r\n\r\nUSE `a\\`b\\\\c`") && strstr(req, "session_id=homeros-") && strstr(req, "session_timeout=3600&session_check=1"));
	ANSWER(200, "", "");
	CHECK(c.state == CH_READY && c.l.net.fd == -1 && !strcmp(c.ver, "26.10.4.207") && !c.out.n);

	/* two statements, one connection, one session, a query id each; names,
	   rows, NULL, escapes, a String that is not UTF-8 with a byte of the
	   layout's marks; what it took.  The same at every cut */
	static const char rows[] = "a\tb\n1\tx\\ty\\\\z\n\\N\t\xFF" "A\\'\\b\\f\\n\xC3\xA9\n\\\\N\t[\\'q\\']\n";
	for (size_t cut = 1; cut < 90; cut += cut < 40 ? 1 : 49) {
		CHECK(!ch_query(&c, "SELECT 1; INSERT INTO t VALUES (';')") && c.state == CH_BUSY && ch_query(&c, "SELECT 9") == -1);
		CHECK(strstr(asked(0), "default_format=TabSeparatedWithNames") && strstr(req, "\r\n\r\nSELECT 1"));
		answer(0, 200, FMT TOOK("3", "3", "0"), rows, sizeof rows - 1, cut, 1);
		CHECK(strstr(asked(0), "INSERT INTO t VALUES (';')") && c.state == CH_BUSY);
		ANSWER(200, TOOK("0", "2", "2"), "");
		char want[400];
		snprintf(want, sizeof want, NET_HEAD "a\tb\n" NET_ROW "1\tx\\ty\\\\z\n" NET_ROW NET_NULL "\t\xEF\xBF\xBD" "A'\b\f\\n\xC3\xA9\n" NET_ROW "\\\\N\t['q']\n"
			NET_END "(1.5 ms, 3 rows and 8 bytes read, query #%u)\n" NET_END "(2 rows written, 1.5 ms, query #%u)\n", c.nq - 1, c.nq);
		CHECK(out(want) && c.state == CH_READY);
	}
	CHECK(c.rows == 3 * 41);

	/* another format's text as it is, a last line without its break; a long
	   answer, whose header came before its end: what it took is not told */
	CHECK(!ch_query(&c, "SELECT 1 FORMAT Vertical") && asked(0));
	ANSWER(200, "X-ClickHouse-Format: Vertical\r\n" TOOK("9", "1", "0"), "Row 1:\na\\b: \xFE");
	char w[600];
	snprintf(w, sizeof w, "Row 1:\na\\b: \xEF\xBF\xBD\n" NET_END "(1.5 ms, 9 rows and 8 bytes read, query #%u)\n", c.nq);
	CHECK(out(w));
	CHECK(!ch_query(&c, "SELECT 1 FORMAT Vertical") && asked(0));
	ANSWER(200, "X-ClickHouse-Format: Vertical\r\n" TOOK("9", "0", "0"), "Row 1:\n");
	snprintf(w, sizeof w, "Row 1:\n" NET_END "(query #%u)\n", c.nq);
	CHECK(out(w) && c.rows == 3 * 41);   /* lines of text are no rows */
	CHECK(!ch_query(&c, "SELECT 1") && asked(0));
	ANSWER(200, FMT TOOK("9", "0", "0"), "a\n1\n");
	snprintf(w, sizeof w, NET_HEAD "a\n" NET_ROW "1\n" NET_END "(query #%u)\n", c.nq);
	CHECK(out(w));

	/* an error: its version cut, its place counted in the run's characters; the next statement runs */
	CHECK(!ch_query(&c, "SELECT '\xC3\xA9';\nSELECT '\xC3\xA9' FRM t; SELECT 2") && asked(0));
	ANSWER(200, "", "");
	CHECK(asked(0));
	ANSWER(400, "", "Code: 62. DB::Exception: Syntax error: failed at position 13 (FRM): FRM t.\nExpected (SYNTAX_ERROR) (version 26.10.4.207)\n");
	c.out.s[c.out.n] = 0;
	CHECK(strstr(c.out.s, NET_ERR "Code: 62. DB::Exception: Syntax error: failed at position 13 (FRM): FRM t.\\nExpected (SYNTAX_ERROR) (at character 24)" NET_ERR "\n" NET_END) && c.state == CH_BUSY);
	CHECK(strstr(asked(0), "\r\n\r\nSELECT 2"));
	ANSWER(200, "", "");
	CHECK(c.state == CH_READY);
	c.out.n = 0;

	/* an error amid the rows, after which the server closes: the row it cut
	   short, the error, and the next statement on a new connection; the same at every cut */
	static const char mid[] = "a\n1\n2\r\n__exception__\r\nabcdefghijklmnop\r\nCode: 395. DB::Exception: no\n it is. (THROW) (version 26.10.4.207)\n72 abcdefghijklmnop\r\n__exception__\r\n";
	for (size_t cut = 1; cut < 60; cut++) {
		CHECK(!ch_query(&c, "SELECT 1; SELECT 2") && asked(0));
		answer(0, 200, FMT TOOK("9", "0", "0"), mid, sizeof mid - 1, cut, cut % 2);
		snprintf(w, sizeof w, NET_HEAD "a\n" NET_ROW "1\n" NET_ROW "2\n" NET_ERR "Code: 395. DB::Exception: no\\n it is. (THROW)" NET_ERR "\n" NET_END "(query #%u)\n", c.nq - 1);
		CHECK(strstr(asked(0), "\r\n\r\nSELECT 2") && out(w));
		ANSWER(200, "", "");
		CHECK(c.state == CH_READY);
		c.out.n = 0;
	}
	/* a row that ends in \r without the mark after it is a row */
	CHECK(!ch_query(&c, "SELECT 1 FORMAT Raw") && asked(0));
	ANSWER(200, "", "x\r\n__exception__\r\nabcdefghijklmnoq\r\n");
	CHECK(c.out.n && !strncmp(c.out.s, "x\r\n__exception__\r\nabcdefghijklmnoq\r\n" NET_END, 36 + sizeof NET_END - 1));
	c.out.n = 0;

	/* statements cut as ClickHouse's Lexer.cpp reads them */
	CHECK(cuts("; -- a;\n/* b; /* c; */ d; */ SELECT ';', \";\", `;`; # e;\n#!f;\nSELECT 'a\\';' || 'b'';', a-1, a#b;SELECT $x$ ; $y$; $x$, $1;// g;\nSELECT 4 -- h;",
		"SELECT ';', \";\", `;`@SELECT 'a\\';' || 'b'';', a-1, a#b@SELECT $x$ ; $y$; $x$, $1@SELECT 4 -- h;@"));
	CHECK(cuts("-- nothing;", "") && cuts("SELECT 'open;", "SELECT 'open;@") && cuts("SELECT a$b$;SELECT 1$b$", "SELECT a$b$@SELECT 1$b$@") && cuts("SELECT $a;", "SELECT $a@"));

	/* SPC l: what reads, its plan and its pipeline, in text; no pipeline when the plan failed; SPC L */
	c.plan = 1;
	CHECK(cuts("SET a = 1; SELECT 1; with x as (select 1) select 2; DROP TABLE t", "EXPLAIN indexes = 1 SELECT 1@EXPLAIN PIPELINE SELECT 1@EXPLAIN indexes = 1 with x as (select 1) select 2@EXPLAIN PIPELINE with x as (select 1) select 2@"));
	CHECK(!ch_query(&c, "SET a = 1") && c.state == CH_READY && out("no SELECT here to explain\n"));
	CHECK(!ch_query(&c, "SELECT x") && strstr(asked(0), "default_format=TSVRaw"));
	ANSWER(400, "", "Code: 62. DB::Exception: failed at position 28 (x)");
	CHECK(c.state == CH_READY && out(NET_ERR "Code: 62. DB::Exception: failed at position 28 (x) (at character 8)" NET_ERR "\n" NET_END "\n"));
	c.plan = 2;
	CHECK(cuts("SET a = 1; (SELECT 1)", "SET a = 1@EXPLAIN ANALYZE (SELECT 1)@"));
	c.plan = 0;

	/* the editor's own queries (K): sets without rows left out, or none said */
	c.brief = 1;
	CHECK(!ch_query(&c, "SELECT 1; SELECT 2") && asked(0));
	ANSWER(200, FMT, "a\n");
	CHECK(!c.out.n && asked(0));
	answer(0, 200, FMT, "b\n7\n", 4, 1, 1);
	CHECK(out(NET_HEAD "b\n" NET_ROW "7\n" NET_END));
	CHECK(!ch_query(&c, "SELECT 1") && asked(0));
	ANSWER(200, FMT, "a\n");
	CHECK(out("nothing here has that name\n"));
	CHECK(!ch_query(&c, "SELECT 1") && asked(0));   /* one refused says only why */
	ANSWER(403, "", "Code: 497. DB::Exception: no");
	CHECK(out(NET_ERR "Code: 497. DB::Exception: no" NET_ERR "\n"));
	c.brief = 0;

	/* a cancel: KILL QUERY for this statement on a connection of its own; one
	   that found nothing is sent again, one that found it is not; the
	   statement's error is not shown, and no statement after it runs */
	CHECK(!ch_query(&c, "SELECT 1; SELECT 2") && asked(0) && !ch_cancel(&c) && c.state == CH_CANCEL);
	snprintf(w, sizeof w, "\r\n\r\nKILL QUERY WHERE query_id = '%s-%u' ASYNC FORMAT TSV", c.id, c.nq);
	CHECK(strstr(asked(1), w) && !strstr(req, "session_id"));
	/* (after the caller's pause, ch_io(c, 0), not at each of its wakes) */
	static const char nothing[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n";
	CHECK(send(srv[1], nothing, sizeof nothing - 1, 0) == sizeof nothing - 1);
	while (!c.again) CHECK(poll(&(struct pollfd){c.kill.net.fd, POLLIN, 0}, 1, 5000) == 1 && !ch_io(&c, 1));
	c.again = 2;   /* the caller's timer runs: no wake starts it anew */
	CHECK(!ch_io(&c, 1) && c.again == 2 && !poll(&(struct pollfd){srv[1], POLLIN, 0}, 1, 50));
	CHECK(strstr(asked(1), w) && c.state == CH_CANCEL);
	answer(1, 200, "", "waiting\tx\n", 10, 9, 1);
	CHECK(c.state == CH_CANCEL && c.kill.net.fd == -1);
	ANSWER(200, FMT, "a\n1\n\r\n__exception__\r\nabcdefghijklmnop\r\nCode: 394. DB::Exception: Query was cancelled.\n5 abcdefghijklmnop\r\n__exception__\r\n");
	CHECK(c.state == CH_READY && !c.quiet && !c.out.n && c.l.net.fd == -1);
	/* the answer ends first: the cancel's connection goes with it */
	CHECK(!ch_query(&c, "SELECT 1") && asked(0) && !ch_cancel(&c) && asked(1));
	ANSWER(200, FMT, "a\n1\n");
	CHECK(c.state == CH_READY && c.kill.net.fd == -1 && !c.out.n && !ch_cancel(&c) && cuts("SELECT 3", "SELECT 3@"));

	/* it ends within the pause: nothing is left to kill */
	CHECK(!ch_query(&c, "SELECT 1") && asked(0) && !ch_cancel(&c) && asked(1) && send(srv[1], nothing, sizeof nothing - 1, 0) == sizeof nothing - 1);
	while (!c.again) CHECK(poll(&(struct pollfd){c.kill.net.fd, POLLIN, 0}, 1, 5000) == 1 && !ch_io(&c, 1));
	ANSWER(200, FMT, "a\n1\n");
	CHECK(c.state == CH_READY && !ch_io(&c, 0) && c.kill.net.fd == -1);

	/* under SPC l: its plan came all the same, the pipeline is not asked for */
	c.plan = 1;
	CHECK(!ch_query(&c, "SELECT 1") && asked(0) && !ch_cancel(&c) && asked(1));
	ANSWER(200, "", "ReadFromStorage\n");
	CHECK(c.state == CH_READY && !c.out.n);
	c.plan = 0;

	/* the session gone (the server restarted): no statement goes on in a new one; the next login is another's */
	CHECK(!ch_query(&c, "INSERT INTO t VALUES (1); SELECT 2") && strstr(asked(0), "session_check=1"));
	ANSWER(500, "", "Code: 372. DB::Exception: Session homeros-1 not found. (SESSION_NOT_FOUND) (version 26.10.4.207)\n");
	CHECK(c.state == CH_DEAD && !strcmp(c.l.net.err, "Code: 372. DB::Exception: Session homeros-1 not found. (SESSION_NOT_FOUND)"));
	ch_close(&c);
	login("");

	/* the connection lost amid an answer; a port that is not HTTP's; a login refused */
	CHECK(!ch_query(&c, "SELECT 1") && asked(0));
	answer(0, 200, FMT, "a\n1\n", 4, 9, 0);
	CHECK(c.state == CH_DEAD && strstr(c.l.net.err, "closed"));
	ch_close(&c);
	CHECK(!ch_open(&c, "127.0.0.1", port, NULL, "", "", 1) && strstr(asked(0), "X-ClickHouse-User: default\r\nContent-Length"));
	CHECK(send(srv[0], "HTTP/1.0 400 Bad Request\r\n\r\nPort 9000", 37, 0) == 37);
	pump();
	CHECK(c.state == CH_DEAD && strstr(c.l.net.err, "8123"));
	ch_close(&c);
	/* a line where a chunk's size belongs, with none */
	login("");
	CHECK(!ch_query(&c, "SELECT 1") && asked(0));
	static const char tab[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n\t\r\n4\r\n";
	CHECK(send(srv[0], tab, sizeof tab - 1, 0) == sizeof tab - 1);
	pump();
	CHECK(c.state == CH_DEAD && strstr(c.l.net.err, "chunk"));
	ch_close(&c);
	CHECK(!ch_open(&c, "127.0.0.1", port, "x", "", "", 1) && asked(0));
	ANSWER(403, "", "Code: 516. DB::Exception: x: Authentication failed. (AUTHENTICATION_FAILED) (version 26.10.4.207)\n");
	CHECK(c.state == CH_DEAD && !strcmp(c.l.net.err, "Code: 516. DB::Exception: x: Authentication failed. (AUTHENTICATION_FAILED)"));
	ch_close(&c);
	/* an IPv6 host's name in the header (the connection is there already:
	   not every machine has IPv6) */
	login("");
	CHECK(!ch_query(&c, "SELECT 1; SELECT 2") && strstr(asked(0), "\r\nHost: 127.0.0.1\r\n") && strcpy(c.host, "::1"));
	ANSWER(200, "", "");
	CHECK(strstr(asked(0), "\r\nHost: [::1]\r\n"));
	ch_close(&c);
	/* a proxy's answer with a length instead of chunks, its header in small
	   letters, and a last one before it closes */
	login("");
	CHECK(c.state == CH_READY && !ch_query(&c, "SELECT 1; SELECT 2") && asked(0));
	static const char len[] = "HTTP/1.1 200 OK\r\ncontent-length: 4\r\nconnection: close\r\n" FMT "\r\na\n1\n";
	CHECK(send(srv[0], len, sizeof len - 1, 0) == sizeof len - 1 && strstr(asked(0), "SELECT 2"));
	ANSWER(200, "", "");
	CHECK(c.state == CH_READY && c.out.n && !strncmp(c.out.s, NET_HEAD "a\n" NET_ROW "1\n" NET_END, 8));
	ch_close(&c);
	for (int i = 0; i < 2; i++) if (srv[i] >= 0) close(srv[i]);
	close(lst);
	return 0;
}
