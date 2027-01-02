/* Package 22's clients against live servers (src/sql/README.md starts
   them; CI has them as services): cancel, transactions, refusals, then the
   value oracles tests/test_sql_tds.py, _pg.py and _ora.py, which check
   every type's text against the server's own, through this program's
   driver mode:
     test_sql run [-p|-d|-o] [-t] [-q] [-c ROWS] < batch
   runs the batch on SQL Server (sa on 127.0.0.1:1433, SQL_SA_PASSWORD) or
   with -p on PostgreSQL (postgres on 127.0.0.1:5432, SQL_PG_PASSWORD), or
   with -d on Db2 for i (SQL_DB2_HOST, SQL_DB2_USER, SQL_DB2_PASSWORD, with
   SQL_DB2_SCHEMA as the default schema: the only one the tests touch), or
   with -o on Oracle (SQL_ORA_USER or system on 127.0.0.1, SQL_ORA_PORT or 1521,
   service SQL_ORA_SERVICE or FREEPDB1, SQL_ORA_PASSWORD),
   prints the reply (rows and messages in order) on stdout and the times on
   stderr: login, first row, total (ms), rows.  -t trusts the server's own
   certificate; -q prints no rows; -c ROWS pauses 300 ms after ROWS rows,
   cancels, and reports how long the cancel took; -k MS cancels MS ms
   after the query went, rows or not (a statement the server is still
   working on), and reports the same.
     test_sql flow KIND < statements and :Why conditions in turn, each
   ended by a NUL: what flow() (flow.h) makes of each, its number of steps,
   a blank and its query, ended by a NUL: for tests/test_sql_flow.py.
   preview and over KIND: preview()'s and flow_over()'s, the same way.
     test_sql same KIND < a batch, then two queries in turn, each ended by a
   NUL: the batch run, then what same.h finds of each two there: 1 or 0 (or
   why not, below 0), the databases both ran on, those with rows, and what it
   shows, ended by a NUL; -o: what the data there says before them: for tests/test_sql_same.py. */
#include <fcntl.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "../src/sql/db.h"
#include "../src/sql/flow.h"
#include "../src/sql/same.h"
#ifdef _WIN32   /* src/sql/check.sh: the same test, built for Windows, under Wine */
#include <io.h>
#include <windows.h>
#else
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <signal.h>
#endif

#define WARN "Warning: compiled with errors\n"   /* Oracle's flag in a reply */
static const char *pass;
static double kill_at;   /* -k: when run() cancels (0: never) */
static double kill_took;

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

/* one poll loop until state is `until` or there are stop rows (0: no stop);
   nothing from the server for 30 s is a hang */
static int run(Db *d, int until, uint64_t stop)
{
	while (db_state(d) != until && db_state(d) != DB_DEAD && !(stop && db_rows(d) >= stop)) {
		Net *k = db_kill(d);
		double w = kill_at ? kill_at - now() : 0;   /* -k: the wait ends at the cancel's time */
		if (w < 0) w = 0;
#ifdef _WIN32   /* the sockets' events: every wake reads (net.h) */
		HANDLE h[2] = {(HANDLE)(INT_PTR)db_net(d)->fd, k ? (HANDLE)(INT_PTR)k->fd : NULL};
		DWORD got = WaitForMultipleObjects(h[1] ? 2 : 1, h, FALSE, kill_at ? (DWORD)w : 30000);
		if (got == WAIT_FAILED || (got == WAIT_TIMEOUT && !kill_at)) return -1;
		int in = 1;
#else
		struct pollfd p[2] = {{db_net(d)->fd, (short)(POLLIN | (db_pending(d) ? POLLOUT : 0)), 0}, {k ? k->fd : -1, (short)(POLLIN | (k && k->snd.n ? POLLOUT : 0)), 0}};
		int got = poll(p, 2, kill_at ? (int)w : 30000);
		if (got < 0 || (!got && !kill_at)) return -1;
		int in = p[0].revents & (POLLIN | POLLHUP | POLLERR);
#endif
		if (kill_at && now() >= kill_at) {   /* MS after the query went, rows come or not */
			kill_at = 0, kill_took = now();
			if (db_state(d) == DB_BUSY && db_cancel(d)) return -1;
		}
		if (db_io(d, in) < 0) return -1;
	}
	return db_state(d) == DB_DEAD ? -1 : 0;
}

static int login(Db *d, int pg, int trust)
{
	if (pg == DB_DB2) {   /* a shared IBM i: its host, user and the one schema the tests may touch */
		const char *h = getenv("SQL_DB2_HOST"), *u = getenv("SQL_DB2_USER"), *s = getenv("SQL_DB2_SCHEMA");
		if (!h || !u || !s || !*s) return fprintf(stderr, "test_sql: SQL_DB2_HOST, SQL_DB2_USER and SQL_DB2_SCHEMA are needed\n"), -1;
		return db_open(d, DB_DB2, h, 9471, NULL, u, pass, s, trust) || run(d, DB_READY, 0);
	}
	if (pg == DB_ORA) {
		const char *s = getenv("SQL_ORA_SERVICE"), *p = getenv("SQL_ORA_PORT"), *u = getenv("SQL_ORA_USER");
		return db_open(d, DB_ORA, "127.0.0.1", p ? atoi(p) : 1521, NULL, u ? u : "system", pass, s ? s : "FREEPDB1", trust) || run(d, DB_READY, 0);
	}
	return db_open(d, pg, "127.0.0.1", pg ? 5432 : 1433, NULL, pg ? "postgres" : "sa", pass, pg ? "postgres" : "master", trust) || run(d, DB_READY, 0);
}

/* the batch's reply in db_out(d), cancelled after stop rows if not 0 */
static int batch(Db *d, const char *sql, uint64_t stop)
{
	db_out(d)->n = 0;
	return db_query(d, sql) || run(d, DB_READY, stop) || (db_state(d) == DB_BUSY && (db_cancel(d) || run(d, DB_READY, 0)));
}
/* the reply's text with its marks (net.h) is want */
static int raw(Db *d, const char *sql, const char *want) { return !batch(d, sql, 0) && db_out(d)->s && !strcmp(db_out(d)->s, want); }
/* the reply's text without the layout's marks (net_plain) is want */
static int is(Db *d, const char *sql, const char *want)
{
	if (batch(d, sql, 0)) return 0;
	Str *o = db_out(d);
	if (o->s) o->s[o->n = net_plain(o->s, o->n)] = 0;
	return !strcmp(o->s ? o->s : "", want);
}

static int driver(int argc, char **argv)
{
	int pg = 0, trust = 0, quiet = 0;
	uint64_t stop = 0;
	double after = 0;
	for (int a = 2; a < argc; a++)
		if (!strcmp(argv[a], "-p")) pg = DB_PG;
		else if (!strcmp(argv[a], "-d")) pg = DB_DB2;
		else if (!strcmp(argv[a], "-o")) pg = DB_ORA;
		else if (!strcmp(argv[a], "-t")) trust = 1;
		else if (!strcmp(argv[a], "-q")) quiet = 1;
		else if (!strcmp(argv[a], "-c") && a + 1 < argc) stop = strtoull(argv[++a], NULL, 10);
		else if (!strcmp(argv[a], "-k") && a + 1 < argc) after = strtod(argv[++a], NULL);
	if (pg) pass = getenv(pg == DB_ORA ? "SQL_ORA_PASSWORD" : pg == DB_DB2 ? "SQL_DB2_PASSWORD" : "SQL_PG_PASSWORD");
#ifdef _WIN32   /* the oracles read the bytes the server sent */
	_setmode(0, _O_BINARY), _setmode(1, _O_BINARY);
#endif
	static char sql[1 << 20];
	sql[fread(sql, 1, sizeof sql - 1, stdin)] = 0;
	Db d;
	double t0 = now(), t1, first = 0;
	int r = !pass || login(&d, pg, trust);
	if (!r && !(t1 = now(), kill_at = after ? t1 + after : 0, r = db_query(&d, sql)))
		while (!r && db_state(&d) != DB_READY) {
			db_out(&d)->n = 0;
			r = run(&d, DB_READY, db_rows(&d) + 1);
			if (db_rows(&d) && !first) first = now();
			if (!quiet && db_out(&d)->n) fwrite(db_out(&d)->s, 1, net_plain(db_out(&d)->s, db_out(&d)->n), stdout);
			if (!r && stop && db_rows(&d) >= stop && db_state(&d) == DB_BUSY) {
				nanosleep(&(struct timespec){0, 300000000}, NULL);
				uint64_t at = db_rows(&d);
				double c0 = now();
				db_out(&d)->n = 0;
				r = db_cancel(&d) || run(&d, DB_READY, 0);
				fprintf(stderr, "cancel %.2f rows_after_cancel %llu\n", now() - c0, (unsigned long long)(db_rows(&d) - at));
				if (!quiet) fwrite(db_out(&d)->s, 1, net_plain(db_out(&d)->s, db_out(&d)->n), stdout);
			}
		}
	if (kill_took) fprintf(stderr, "cancel %.2f\n", now() - kill_took);
	if (r) fprintf(stderr, "test_sql: %s\n", pass ? db_net(&d)->err : "no password");
	else fprintf(stderr, "login %.2f first_row %.2f total %.2f rows %llu\n", t1 - t0, first ? first - t1 : 0, now() - t1, (unsigned long long)db_rows(&d));
	if (pass) db_close(&d);
	return r ? 1 : 0;
}

/* a server's password and a login to it, or a clear line why not */
static int up(Db *d, int pg)
{
	static const char *const srv[] = { [DB_TDS] = "SQL Server", [DB_PG] = "PostgreSQL", [DB_ORA] = "Oracle" };
	const char *env = pg == DB_ORA ? "SQL_ORA_PASSWORD" : pg ? "SQL_PG_PASSWORD" : "SQL_SA_PASSWORD";
	if (!(pass = getenv(env))) { fprintf(stderr, "test_sql: %s is not set: start the test servers as src/sql/README.md says\n", env); return 0; }
	if (!login(d, pg, 1)) return 1;
	fprintf(stderr, "test_sql: no %s on 127.0.0.1 (%s): start it as src/sql/README.md says\n", srv[pg], db_net(d)->err);
	db_close(d);
	return 0;
}

/* refusals: the server's reason for a wrong password, 50 times (it comes
   with the server's TLS close_notify, which once hid it in 5 of 40 logins);
   the test server's own certificate unless trusted */
static void refusals(int pg, const char *why)
{
	Db d;
	const char *good = pass;
	pass = "not the password";
	for (int i = 0; i < 50; i++) {
		CHECK(login(&d, pg, 1) && strstr(db_net(&d)->err, why));
		db_close(&d);
	}
	pass = good;
	for (int i = 0; i < 2; i++) {   /* twice: Windows's CAs are read once */
		CHECK(login(&d, pg, 0) && strstr(db_net(&d)->err, "certificate verify failed"));
		db_close(&d);
	}
}

/* SCRAM-SHA-256 without a server: pg_parse fed the server's messages for a
   client nonce of RFC 7677's example ("n=," since Postgres ignores the
   name; the expected proofs computed with Python's hashlib) */
static int scram(const char *server_first, const char *server_final, const char *proof)
{
	Pg p = { .net.fd = -1, .kill.fd = -1, .state = PG_AUTH };
	strcpy(p.nonce, "rOprNGfwEbeRWgbNEkqO"), strcpy(p.first, "n=,r=rOprNGfwEbeRWgbNEkqO"), strcpy(p.pass, "pencil");
	const char *m[2] = {server_first, server_final};
	for (int i = 0; i < 2 && p.state != PG_DEAD; i++) {
		size_t n = strlen(m[i]);
		char h[9] = {'R', 0, 0, (char)((n + 8) / 256), (char)(n + 8), 0, 0, 0, (char)(*m[i] == 'v' ? 12 : 11)};
		CHECK(!str_add(&p.in, h, 9) && !str_add(&p.in, m[i], n));
		pg_parse(&p);
		if (i == 0 && p.state != PG_DEAD) CHECK(p.net.snd.n > 5 && strstr(p.net.snd.s + 5, proof) && !p.pass[0]);
	}
	int ok = p.state != PG_DEAD;
	pg_close(&p);
	return ok;
}

#ifndef _WIN32   /* a socket pair stands in for the cancel connection; Windows's Net is an event */
/* Two cancels without a server, the second's connection closed first:
   the first's ReadyForQuery, come before its connection closed, must not
   end the second (racing for that order against a live server caught the
   plant here and missed it on CI) */
static void stale_ready(void)
{
	Pg p = { .net.fd = -1, .kill.fd = -1, .state = PG_CANCEL };
	for (int i = 0, s[2]; i < 2; i++) {
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, s) && !close(s[1]));   /* the server closed it */
		p.kill.fd = s[0];
		if (!i) CHECK(!str_add(&p.in, "Z\0\0\0\5I", 6) && !pg_parse(&p) && p.state == PG_CANCEL);
		CHECK(!pg_io(&p, 0) && p.kill.fd < 0 && p.state == (i ? PG_CANCEL : PG_READY));
		p.state = PG_CANCEL;
	}
	pg_close(&p);
}

/* A server without TLS answers SSLRequest with 'N': with trust the
   startup message goes in plain text (Davy's work server, 2026-12-02:
   "the server cannot encrypt"); 1 if it went */
static int no_tls(const char *answer, int trust)
{
	int s[2];
	char got[64];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, s) && write(s[1], answer, 1) == 1);
	Pg p = { .net.fd = s[0], .kill.fd = -1, .state = PG_SSL, .trust = trust };
	CHECK(!str_add(&p.start, "\0\3\0\0user\0\0", 10));
	int r = pg_io(&p, 1), ok = !r && p.state == PG_AUTH && !p.net.tls && read(s[1], got, sizeof got) == 14 && !memcmp(got + 4, "\0\3\0\0user", 8);
	CHECK(ok || (r && p.state == PG_DEAD && strstr(p.net.err, "trust on its line")));
	pg_close(&p);
	close(s[1]);
	return ok;
}

/* no_tls through db_open, as sql.c opens a line: its trust reaches pg_io
   (PR 201's review); a listener of ours answers 'N'; 1 if the startup
   message came in plain text */
static int opened(int trust)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	socklen_t al = sizeof a;
	int l = socket(AF_INET, SOCK_STREAM, 0), c;
	char got[256];
	CHECK(l >= 0 && !bind(l, (struct sockaddr *)&a, al) && !getsockname(l, (struct sockaddr *)&a, &al) && !listen(l, 1));
	Db d = { 0 };
	CHECK(!db_open(&d, 1, "127.0.0.1", ntohs(a.sin_port), NULL, "postgres", "x", "postgres", trust) && (c = accept(l, NULL, NULL)) >= 0);
	CHECK(write(c, "N", 1) == 1);
	int ok = !run(&d, PG_AUTH, 0);
	long n = ok ? read(c, got, sizeof got - 1) : 0;
	CHECK(ok ? n >= 29 && !memcmp(got + 16, "user\0postgres", 13) : strstr(db_net(&d)->err, "trust on its line") != NULL);
	db_close(&d);
	close(c), close(l);
	return ok;
}

/* A SQL Browser of our own on port (0: a free one, in bport), in a child, as
   net_browse waits in place: it answers each CLNT_UCAST_INST for INST1,
   after ms, with SVR_RESP's byte first, a length of text's minus cut (cut
   < 0: the datagram ends early; > 0: bytes after the length) and text, or
   stays silent with no text, as a firewall that drops it; its pid */
static int bport;

static pid_t browser_up(const char *text, int cut, int first, int ms, int port)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) }, from;
	socklen_t al = sizeof a, fl = sizeof from;
	int u = socket(AF_INET, SOCK_DGRAM, 0);
	CHECK(u >= 0 && !bind(u, (struct sockaddr *)&a, al) && !getsockname(u, (struct sockaddr *)&a, &al));
	bport = ntohs(a.sin_port);
	pid_t parent = getpid(), pid = fork();
	if (!pid) {   /* gone with the test, also when a CHECK ends it (PR 210's review: an orphan kept 1434) */
		if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent) _exit(0);
		char q[64], r[2048];
		int n = text ? (int)strlen(text) : 0, len = n - (cut > 0 ? cut : 0);
		r[0] = (char)first, r[1] = (char)(len & 255), r[2] = (char)(len >> 8);
		if (text) memcpy(r + 3, text, (size_t)n);
		for (long k; (k = recvfrom(u, q, sizeof q, 0, (struct sockaddr *)&from, &fl)) >= 0;)
			if (text && k == 7 && !memcmp(q, "\4INST1", 7)) usleep((useconds_t)ms * 1000), sendto(u, r, (size_t)(3 + n + (cut < 0 ? cut : 0)), 0, (struct sockaddr *)&from, fl);
		_exit(0);
	}
	CHECK(pid > 0 && !close(u));
	return pid;
}

static void browser_down(pid_t pid) { CHECK(!kill(pid, SIGKILL) && waitpid(pid, NULL, 0) == pid); }

/* net_browse of INST1 at that Browser: the port, or -1 with err */
static int browse(const char *text, int cut, int first, char *err)
{
	pid_t pid = browser_up(text, cut, first, 0, 0);
	int port = net_browse("127.0.0.1", bport, "INST1", err, 256);
	browser_down(pid);
	return port;
}

static void quit(int sig) { (void)sig; }

static void browser(void)
{
	char err[256], big[400];
	const char *ok = "ServerName;DB1;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;tcp;49731;;";
	CHECK(browse(ok, 0, 5, err) == 49731);
	/* named pipes only (a number elsewhere is no port); a port too big, with
	   letters after it, under a key that only starts with tcp; the port
	   after the length (not ended there) */
	CHECK(browse("ServerName;4242;InstanceName;INST1;IsClustered;No;Version;16.0.1000.6;np;\\\\DB1\\p;;", 0, 5, err) < 0 && strstr(err, "takes no TCP connections"));
	CHECK(browse("ServerName;DB1;tcp;65536;;", 0, 5, err) < 0 && browse("ServerName;DB1;tcp;1433x;;", 0, 5, err) < 0 && browse("ServerName;DB1;tcpx;1433;;", 0, 5, err) < 0);
	CHECK(browse("ServerName;DB1;tcp;1433;;", 10, 5, err) < 0 && strstr(err, "takes no TCP connections"));
	/* cut short; not SVR_RESP; a length past 255 (its high byte) */
	CHECK(browse(ok, -1, 5, err) < 0 && strstr(err, "did not answer") && browse(ok, 0, 6, err) < 0 && strstr(err, "did not answer"));
	snprintf(big, sizeof big, "ServerName;DB1;Version;%0300d;tcp;49731;;", 0);
	CHECK(browse(big, 0, 5, err) == 49731);
	/* a name past MC-SQLR's 32 bytes is refused before anything is sent */
	CHECK(net_browse("127.0.0.1", bport, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", err, sizeof err) < 0 && strstr(err, "at most 32 bytes"));
	CHECK(net_browse("127.0.0.1", bport, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", err, sizeof err) < 0 && strstr(err, "at most 32 bytes"));
	CHECK(net_browse("127.0.0.1", bport, "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", err, sizeof err) < 0 && strstr(err, "did not answer"));   /* 32: asked */
	/* silence: about a second (README.md), then given up */
	struct timespec t0, t1;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	CHECK(browse(NULL, 0, 5, err) < 0 && strstr(err, "did not answer for INST1"));
	clock_gettime(CLOCK_MONOTONIC, &t1);
	CHECK((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000 >= 900);
	/* a child that ends during the wait (the loop's SIGCHLD, no SA_RESTART)
	   does not end it: the answer at 300 ms is read */
	struct sigaction sa = { .sa_handler = quit }, old;
	CHECK(!sigaction(SIGCHLD, &sa, &old));
	pid_t late = browser_up(ok, 0, 5, 300, 0), brief = fork();
	if (!brief) usleep(100000), _exit(0);
	CHECK(net_browse("127.0.0.1", bport, "INST1", err, sizeof err) == 49731);
	browser_down(late);
	CHECK(waitpid(brief, NULL, 0) == brief);
	/* nor starts the second again: a silent Browser, a child ending at 500 ms */
	late = browser_up(NULL, 0, 5, 0, 0), brief = fork();
	if (!brief) usleep(500000), _exit(0);
	clock_gettime(CLOCK_MONOTONIC, &t0);
	CHECK(net_browse("127.0.0.1", bport, "INST1", err, sizeof err) < 0);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	CHECK((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000 < 1400);
	browser_down(late);
	CHECK(waitpid(brief, NULL, 0) == brief && !sigaction(SIGCHLD, &old, NULL));
}

/* A login through the Browser's answer: its port, not the one given; a
   port with nothing behind it refused; a failed browse closes nothing */
static void named(const char *pw)
{
	Db d = { 0 };
	pid_t b = browser_up("ServerName;DB1;InstanceName;INST1;tcp;1433;;", 0, 5, 0, 1434);
	CHECK(!tds_open(&d.t, "127.0.0.1", 1, "INST1", "sa", pw, "master", 1) && !run(&d, TDS_READY, 0));
	db_close(&d);
	browser_down(b);
	b = browser_up("ServerName;DB1;InstanceName;INST1;tcp;1;;", 0, 5, 0, 1434);
	CHECK((tds_open(&d.t, "127.0.0.1", 1433, "INST1", "sa", pw, "master", 1) || run(&d, TDS_READY, 0)) && strstr(d.t.net.err, "refused"));
	db_close(&d);
	browser_down(b);
	b = browser_up("ServerName;DB1;np;x;;", 0, 5, 0, 1434);
	CHECK(tds_open(&d.t, "127.0.0.1", 1433, "INST1", "sa", pw, "master", 1) && strstr(d.t.net.err, "takes no TCP"));
	db_close(&d);
	browser_down(b);
	CHECK(fcntl(0, F_GETFD) >= 0);   /* stdin still open */
}
#endif

/* Our own cancel without a server: the reply's tokens in one order every
   run (a live server's timing decided whether it sent the 3980 or a lone
   final DONE first, and the plants were missed 4 of 4 and 1 of 4 times) */
static void cancel_tokens(void)
{
	static const char done[] = "\xFD\0\0\0\0\0\0\0\0\0\0\0\0", attn[] = "\xFD\x20\0\0\0\0\0\0\0\0\0\0\0";
	/* 3980 "The request failed to run because the batch is aborted",
	   from aborting a procedure; message, server and procedure names empty */
	static const char err[] = "\xAA\x0E\0\x8C\x0F\0\0\1\x10\0\0\0\0\1\0\0\0";
	Tds t = { .net.fd = -1, .state = TDS_CANCEL, .quiet = 1 };
	/* a final DONE without the attention bit ends no cancel (SqlRun.tla's "firstdone") */
	CHECK(!str_add(&t.msg, done, 13) && !tds_parse(&t) && t.state == TDS_CANCEL);
	CHECK(!str_add(&t.msg, err, 17) && !str_add(&t.msg, attn, 13) && (t.eom = 1) && !tds_parse(&t));
	CHECK(t.state == TDS_READY && !t.quiet && !t.out.n);
	tds_close(&t);
}

#ifndef _WIN32   /* the raw socket is Windows's event handle there (net.h) */
/* A refused login's reason and the server's close_notify in one read: the
   reason comes first, the close is the next read's.  An in-process TLS
   server writes both before the client reads (against a live server it
   depended on whether they arrived together: train 27 missed the plant) */
static void close_notify(void)
{
	int l = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	socklen_t al = sizeof a;
	CHECK(l >= 0 && !bind(l, (struct sockaddr *)&a, al) && !listen(l, 1) && !getsockname(l, (struct sockaddr *)&a, &al));
	Net c;
	CHECK(!net_open(&c, "127.0.0.1", ntohs(a.sin_port), 1));
	int f = accept(l, NULL, NULL);
	CHECK(f >= 0 && !fcntl(f, F_SETFL, O_NONBLOCK));   /* one thread: the server never waits */
	/* a throwaway P-256 key and self-signed certificate (the client trusts) */
	EVP_PKEY *k = EVP_EC_gen("P-256");
	X509 *x = X509_new();
	SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
	CHECK(k && x && ctx && X509_set_pubkey(x, k) && X509_gmtime_adj(X509_getm_notBefore(x), 0) && X509_gmtime_adj(X509_getm_notAfter(x), 60)
		&& X509_sign(x, k, EVP_sha256()) && SSL_CTX_use_certificate(ctx, x) == 1 && SSL_CTX_use_PrivateKey(ctx, k) == 1);
	SSL_CTX_set_num_tickets(ctx, 0);   /* nothing of the server's is on its way when it corks */
	SSL *sv = SSL_new(ctx);
	CHECK(sv && SSL_set_fd(sv, f));
	SSL_set_accept_state(sv);
	Str out = {0}, in = {0};
	int done = 0;
	for (int i = 0; i < 1000 && !(done && SSL_is_init_finished(sv)); i++) {
		char b[16384];
		ssize_t n = recv(c.fd, b, sizeof b, MSG_DONTWAIT);
		out.n = 0;
		if (!done) CHECK((done = net_shake(&c, b, n > 0 ? (size_t)n : 0, &out)) >= 0);
		CHECK(send(c.fd, out.s, out.n, 0) == (ssize_t)out.n);
		SSL_do_handshake(sv);
	}
	c.tls = 1;
	/* corked: both records leave as one segment, so they arrive together */
	CHECK(SSL_is_init_finished(sv) && !setsockopt(f, IPPROTO_TCP, TCP_CORK, &(int){1}, sizeof(int)) && SSL_write(sv, "reason", 6) == 6 && SSL_shutdown(sv) >= 0
		&& !setsockopt(f, IPPROTO_TCP, TCP_CORK, &(int){0}, sizeof(int)));
	CHECK(poll(&(struct pollfd){c.fd, POLLIN, 0}, 1, 1000) == 1);
	CHECK(!net_read(&c, &in) && in.n == 6 && !memcmp(in.s, "reason", 6));
	SSL_free(sv), SSL_CTX_free(ctx), X509_free(x), EVP_PKEY_free(k), close(f), close(l);
	CHECK(poll(&(struct pollfd){c.fd, POLLIN, 0}, 1, 1000) == 1 && net_read(&c, &in) && strstr(c.err, "closed"));
	str_free(&out), str_free(&in), net_close(&c);
}
#endif

static int flows(int kind, char what)   /* flow, preview or over */
{
	static char b[1 << 20];
	size_t n = fread(b, 1, sizeof b - 1, stdin);
	for (char *q = b, *why; q < b + n; q = why + strlen(why) + 1) {
		size_t m = strlen(q);
		why = q + m + 1;
		Text *t = text_new(q, m);
		Str o = {0}, v = {0};
		long k = what == 'p' ? preview(t, 0, m, kind, &o) : what == 'o' ? flow_over(t, 0, m, kind, "", NULL, 0, 0, &o) : flow(t, 0, m, kind, why, &o, &v);
		printf("%ld %.*s%c", k, (int)o.n, o.n ? o.s : "", 0);
		text_free(t), str_free(&o), str_free(&v);
	}
	return 0;
}

static int sames(int kind, int own)
{
	static char b[1 << 20];
	size_t n = fread(b, 1, sizeof b - 1, stdin);
	Db d;
	pass = getenv(kind ? "SQL_PG_PASSWORD" : "SQL_SA_PASSWORD");
	if (!pass || login(&d, kind ? DB_PG : DB_TDS, 1) || batch(&d, b, 0)) return 1;
	if (memchr(db_out(&d)->s, NET_ERR[0], db_out(&d)->n)) fputs(db_out(&d)->s, stderr);
	for (char *q = b + strlen(b) + 1, *w; q < b + n; q = w + strlen(w) + 1) {
		w = q + strlen(q) + 1;
		Same *m = same_new(kind, text_new(q, strlen(q)), text_new(w, strlen(w)), "");
		Str t = {0}, o = {0}, show = {0};
		int ran = 0, some = 0, r = same_ask(m, &t);
		if (!r) r = batch(&d, t.s, 0) ? -9 : same_tables(m, db_out(&d));
		if (r > 0) {
			for (int i = r = 0; i < SAME_DBS && !r; i++) t.n = 0, r = same_db(m, i, &t) || batch(&d, t.s, 0) || str_add(&o, db_out(&d)->s, db_out(&d)->n) ? -9 : 0;
			if (!r) r = same_judge(m, &o, &show, &ran, &some);
			if (!ran && o.n) str_addz(&show, o.s);
		}
		if (own) {
			Str x = {0};
			int a, b;
			t.n = o.n = 0;
			if (same_db(m, -1, &t) || batch(&d, t.s, 0) || str_add(&o, db_out(&d)->s, db_out(&d)->n)) return 1;
			int k = same_judge(m, &o, &x, &a, &b);
			printf("%d ", k || a ? k : -1), str_free(&x);
		}
		printf("%d %d %d\n%.*s%c", r, ran, some, (int)show.n, show.n ? show.s : "", 0);
		same_free(m), str_free(&t), str_free(&o), str_free(&show);
	}
	db_close(&d);
	return 0;
}

static void oracle(const char *py, const char *argv0)
{
#ifdef _WIN32   /* src/sql/check.sh runs them with this program under Wine */
	return (void)py, (void)argv0;
#endif
	char cmd[4096];
	snprintf(cmd, sizeof cmd, "python3 %s %s %s", py, argv0, getenv("SEED") ? getenv("SEED") : "1");
	CHECK(!system(cmd));
}

#ifndef _WIN32
/* a login to Oracle through a relay that changes the byte at `at` from the
   first of AUTH_SVR_RESPONSE, the server's proof (0: its name; 22: its
   value's third digit): why it was refused, in err */
static void relayed(int at, char *err, size_t n)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) }, to = a;
	socklen_t al = sizeof a;
	int l = socket(AF_INET, SOCK_STREAM, 0);
	CHECK(l >= 0 && !bind(l, (struct sockaddr *)&a, al) && !getsockname(l, (struct sockaddr *)&a, &al) && !listen(l, 1));
	pid_t parent = getpid(), pid = fork();
	if (!pid) {
		static char b[65536];
		to.sin_port = htons(1521);
		int s = socket(AF_INET, SOCK_STREAM, 0), c = accept(l, NULL, NULL);
		if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent || connect(s, (struct sockaddr *)&to, sizeof to)) _exit(1);
		for (;;) {
			struct pollfd p[2] = {{s, POLLIN, 0}, {c, POLLIN, 0}};
			poll(p, 2, -1);
			int i = !p[0].revents;
			long k = read(p[i].fd, b, sizeof b - 1);
			if (k <= 0) _exit(0);
			for (long j = 0; !i && j + 22 < k; j++)
				if (!memcmp(b + j, "AUTH_SVR_RESPONSE", 17)) b[j + at] = b[j + at] == '0' ? '1' : '0';
			if (write(p[!i].fd, b, (size_t)k) != k) _exit(0);
		}
	}
	Db d;
	CHECK(pid > 0 && (db_open(&d, DB_ORA, "127.0.0.1", ntohs(a.sin_port), NULL, "system", pass, "FREEPDB1", 1) || run(&d, DB_READY, 0)));
	snprintf(err, n, "%s", db_net(&d)->err);
	db_close(&d), browser_down(pid), close(l);
}
#endif

static int cursors(Db *d)   /* open in the session on the server */
{
	CHECK(!batch(d, "select a.value from v$mystat a join v$statname b using (statistic#) where b.name = 'opened cursors current'", 0));
	return atoi(strstr(db_out(d)->s, NET_ROW) + strlen(NET_ROW));
}

/* Oracle: its replies' text, a run cut into statements, blocks and their
   output, compile errors, places, cancels, transactions, refusals */
static int oracle_db(const char *argv0)
{
	Db d;
	if (!up(&d, DB_ORA)) return 1;
	batch(&d, "drop table hora_t purge", 0);   /* a run that failed or was stopped leaves it */
	CHECK(raw(&d, "select 1 a, null b, '\U0001F600é' c from dual; select 1/0 x from dual;\nselect 2 b from dual", NET_HEAD "A\tB\tC\n" NET_ROW "1\t" NET_NULL "\t\U0001F600é\n" NET_END
		NET_HEAD "X\n" NET_ERR "ORA-01476: divisor is equal to zero (at character 47)" NET_ERR "\n" NET_END NET_HEAD "B\n" NET_ROW "2\n" NET_END));
	CHECK(is(&d, "select 'a' || chr(9) || 'b' \"a\tb\" from dual", "a\\tb\na\\tb\n"));
	/* the cut: a ; in a string, a quoted string, a name and comments; a
	   block to its line of only /, none run again; WITH FUNCTION */
	CHECK(is(&d, "select ';' a from dual; -- ; \n/* ; */ select q'[it's;]' b, nq'!;'!' c, 1 \";\" from dual;\n/\nselect 4/2 d from dual", "A\n;\nB\tC\t;\nit's;\t;'\t1\nD\n2\n"));
	CHECK(is(&d, "begin null; end;\n/\nwith function f return number is begin return 7; end; select f from dual\n  /  \nselect 1 a from dual", "F\n7\nA\n1\n"));
	CHECK(is(&d, "begin raise_application_error(-20001, 'a' || utl_raw.cast_to_varchar2('F9FAFBFC') || 'b'); end;",
		"ORA-20001: a\xef\xbf\xbd\xef\xbf\xbd\xef\xbf\xbd" "b\nORA-06512: at line 1\n"));   /* the marks' own bytes in a message */
	/* DBMS_OUTPUT after the block that printed, a message's text as it is */
	CHECK(raw(&d, "begin dbms_output.put_line('a' || chr(9) || 'é'); dbms_output.put_line(''); end;", NET_END "a\té\n\n"));
	/* a CREATE's errors at their places in the run, a trigger's lines
	   counted from its body; a block's own at its first line */
	CHECK(is(&d, "select 'é' a from dual;\ncreate or replace procedure hora_p is\nbegin\n  hnope;\nend;\n/\ndrop procedure hora_p",
		"A\né\n" WARN "PLS-00201: identifier 'HNOPE' must be declared (at character 71)\nPL/SQL: Statement ignored (at character 71)\n"));
	CHECK(!batch(&d, "create or replace procedure hora_p is begin if 1 then end;\n/\ndrop procedure hora_p", 0) && strstr(db_out(&d)->s, "one of the following: (at character 55)\n\n"));   /* of several lines: on its first */
	CHECK(is(&d, "create table hora_t (a number, l long);\ncreate or replace trigger \"hora t\" before insert on hora_t\nfor each row begin\n  hnope; end;\n/\n",
		WARN "PLS-00201: identifier 'HNOPE' must be declared (at character 121)\nPL/SQL: Statement ignored (at character 121)\n"));
	CHECK(is(&d, "drop trigger \"hora t\"; begin\n  hnope; end;", "ORA-06550: line 2, column 3: (at character 32)\nPLS-00201: identifier 'HNOPE' must be declared\nORA-06550: line 2, column 3:\nPL/SQL: Statement ignored\n"));
	/* a package's body, a schema, IF NOT EXISTS; one compiled again and a
	   view, whose errors the reply only flags */
	CHECK(is(&d, "create or replace package hora_k is procedure p; end;\n/\ncreate or replace package body hora_k is procedure p is begin hnope; end; end;\n/\ndrop package hora_k",
		WARN "PLS-00201: identifier 'HNOPE' must be declared (at character 119)\nPL/SQL: Statement ignored (at character 119)\n"));
	CHECK(is(&d, "alter session set current_schema = outln;\ncreate or replace procedure system.hora_p is begin hnope; end;\n/\nalter session set current_schema = system",
		WARN "PLS-00201: identifier 'HNOPE' must be declared (at character 94)\nPL/SQL: Statement ignored (at character 94)\n"));
	CHECK(is(&d, "drop procedure hora_p;\ncreate procedure if not exists hora_p is begin hnope; end;\n/\n", WARN "PLS-00201: identifier 'HNOPE' must be declared (at character 71)\nPL/SQL: Statement ignored (at character 71)\n"));
	CHECK(raw(&d, "alter procedure hora_p compile; drop procedure hora_p", NET_END NET_ERR "Warning: compiled with errors" NET_ERR "\n" NET_END));
	CHECK(is(&d, "create or replace force view hora_v as select nope from nosuch; drop view hora_v", WARN));
	/* CALL's output; no count after a failure; no place in a query asked again */
	CHECK(is(&d, "call dbms_output.put_line('called')", "called\n") && !batch(&d, "insert into hora_t values ('x', 1)", 0) && strstr(db_out(&d)->s, "ORA-01722") && !strstr(db_out(&d)->s, "affected"));
	CHECK(is(&d, "select json('{}') j, 1/0 x from dual", "J\tX\nORA-01476: divisor is equal to zero\n"));
	/* rows changed, and a transaction as the server says */
	CHECK(!db_txn(&d) && is(&d, "insert into hora_t values (1, 'long'); insert into hora_t select 2, null from dual connect by level < 3", "(1 row affected)\n(2 rows affected)\n") && db_txn(&d));
	CHECK(is(&d, "select * from hora_t order by a; rollback", "A\tL\n1\tlong\n2\tNULL\n2\tNULL\n") && !db_txn(&d));
	CHECK(!batch(&d, "drop table hora_t purge", 0));
	/* equal cells the server leaves out; more rows than one fetch; a value past one packet */
	CHECK(is(&d, "select count(*) n from (select level l from dual connect by level < 4)", "N\n3\n"));
	CHECK(!batch(&d, "select 'same' s, mod(level, 2) m, rpad('y', 4000, 'y') y from dual connect by level < 2501", 0) && db_out(&d)->n > 2500 * 4007 && !memcmp(db_out(&d)->s + db_out(&d)->n - 4008 - strlen(NET_ROW NET_END), NET_ROW "same\t0\tyyy", 10));
	/* what has no text of its own: the server's */
	CHECK(is(&d, "select json('{\"a\":1}') j, xmltype('<a>1</a>') x, sys.odcinumberlist(3) o, 1 n from dual", "J\tX\tO\tN\n{\"a\":1}\t<a>1</a>\t<object><ODCINUMBERLIST><NUMBER>3</NUMBER></ODCINUMBERLIST></object>\t1\n"));
	CHECK(is(&d, "select xmltype('<a>1</a>') x from dual; select sys.odcinumberlist(3) o from dual", "X\n<a>1</a>\nO\n<object><ODCINUMBERLIST><NUMBER>3</NUMBER></ODCINUMBERLIST></object>\n"));
	/* a zone's offset over the years -1 and 1, and a region, shown in UTC */
	CHECK(is(&d, "select timestamp '0001-01-01 00:00:00 +14:00' a, timestamp '0001-01-01 04:00:00 +00:00' at time zone '-05:00' b, timestamp '2026-07-01 12:00:00 Europe/Amsterdam' c from dual",
		"A\tB\tC\n0001-01-01 00:00:00.000000000 +14:00\t-0001-12-31 23:00:00.000000000 -05:00\t2026-07-01 10:00:00.000000000 +00:00\n"));
	/* an offset over a day's end, in Oracle's own calendar: 10 days left out in 1582, a leap day in 1500 and in -4 */
	CHECK(is(&d, "select timestamp '1582-10-15 01:00:00 +02:00' a, timestamp '1582-10-04 23:00:00 -02:00' b, timestamp '1500-02-29 23:00:00 -02:00' c, to_timestamp_tz('-0004-03-01 01 +02', 'SYYYY-MM-DD HH24 TZH') d, timestamp '1501-03-01 01:00:00 +02:00' e from dual",
		"A\tB\tC\tD\tE\n1582-10-15 01:00:00.000000000 +02:00\t1582-10-04 23:00:00.000000000 -02:00\t1500-02-29 23:00:00.000000000 -02:00\t-0004-03-01 01:00:00.000000000 +02:00\t1501-03-01 01:00:00.000000000 +02:00\n"));
	/* a statement around the short form's 252 bytes, and past one packet;
	   each cursor closed by the next call */
	static char big[80000];
	int open = cursors(&d);
	for (int i = 0; i < 8; i++) {
		int n = snprintf(big, sizeof big, "%*s", i < 7 ? 250 + i : 79000, "from dual");
		memcpy(big, "select 1 a", 10);
		CHECK(n > 249 && is(&d, big, "A\n1\n"));
	}
	CHECK(cursors(&d) < open + 4);
	/* cancels: one while nothing runs sends nothing; amid the rows, a
	   procedure and one whose reply is all here, unread (OraCancel.tla);
	   none shows an error or ends the next run */
	CHECK(!db_cancel(&d) && db_state(&d) == DB_READY && !db_pending(&d));
	for (int i = 0; i < 20; i++) {
		db_out(&d)->n = 0;
		CHECK(!db_query(&d, i & 1 ? "select 1 a from dual" : "begin null; end;") && !db_io(&d, 0) && !nanosleep(&(struct timespec){0, i * 1000000L}, NULL));
		CHECK(!db_cancel(&d) && !run(&d, DB_READY, 0) && !db_out(&d)->n && is(&d, "select 2 b from dual", "B\n2\n"));
	}
	CHECK(!batch(&d, "select level l from dual connect by level < 3000000; select 1 a from dual", 1000) && !strstr(db_out(&d)->s, "ORA-") && !strstr(db_out(&d)->s, "\xFE" "A") && d.o.rows < 100000);
	db_out(&d)->n = 0, kill_at = now() + 100;
	CHECK(!db_query(&d, "begin loop null; end loop; end;") && !run(&d, DB_READY, 0) && !db_out(&d)->n && is(&d, "select 2 b from dual", "B\n2\n"));
	CHECK(!*d.o.pass);   /* the password is not kept past the login */
	/* a user who has 11g's verifier only (of "hora 11", its salt the bytes 0 to 9) */
	batch(&d, "drop user hora11", 0);
	CHECK(is(&d, "create user hora11 identified by values 'S:F4ED4D2770B791DC4905A6569732ED5EF023719C00010203040506070809'; grant create session to hora11", ""));
	db_close(&d);
	CHECK(!db_open(&d, DB_ORA, "127.0.0.1", 1521, NULL, "hora11", "hora 11", "FREEPDB1", 1) && !run(&d, DB_READY, 0) && is(&d, "select user u from dual", "U\nHORA11\n"));
	db_close(&d);
#ifndef _WIN32   /* a server that does not know the password: a wrong proof, none */
	char err[256];
	relayed(22, err, sizeof err);
	CHECK(strstr(err, "the server's proof is wrong"));
	relayed(0, err, sizeof err);
	CHECK(strstr(err, "gave no proof"));
#endif
	/* refusals: once a password, as the server locks an account after ten */
	const char *good = pass;
	pass = "not the password";
	CHECK(login(&d, DB_ORA, 1) && strstr(db_net(&d)->err, "ORA-01017"));
	db_close(&d), pass = good;
	CHECK(login(&d, DB_ORA, 0) && strstr(db_net(&d)->err, "trust on its line"));   /* TLS to a listener without */
	db_close(&d);
	CHECK((db_open(&d, DB_ORA, "127.0.0.1", 1521, NULL, "system", pass, "nosuch", 1) || run(&d, DB_READY, 0)) && strstr(db_net(&d)->err, "ORA-12514") && strstr(db_net(&d)->err, "nosuch"));
	db_close(&d);
	CHECK(db_open(&d, DB_ORA, "127.0.0.1", 1521, NULL, "system", pass, "a)(b", 1) && strstr(db_net(&d)->err, "no name"));
	db_close(&d);
	CHECK(!db_open(&d, DB_ORA, "127.0.0.1", 1521, NULL, "sys", pass, "FREEPDB1", 1) && !run(&d, DB_READY, 0) && is(&d, "select sys_context('userenv', 'isdba') d from dual", "D\nTRUE\n"));
	db_close(&d);
	oracle("tests/test_sql_ora.py", argv0);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc > 2 && (!strcmp(argv[1], "flow") || !strcmp(argv[1], "preview") || !strcmp(argv[1], "over"))) return flows(*argv[2] == '0' ? 0 : *argv[2], *argv[1]);
	if (argc > 2 && !strcmp(argv[1], "same")) return sames(*argv[2] == '0' ? 0 : *argv[2], argc > 3 && !strcmp(argv[3], "-o"));
	if (argc > 1) return pass = getenv("SQL_SA_PASSWORD"), driver(argc, argv);
	Db d;
	if (!up(&d, 0)) return 1;
	CHECK(d.t.pkt == 4096 && !d.t.login.s);   /* LOGIN7, with the password, not kept */
	/* a child the editor starts does not hold the session open, and a
	   read never blocks the editor (the review of PR 133; on Windows,
	   WSAEventSelect makes the socket non-blocking, and nothing reads it back) */
#ifdef _WIN32
	DWORD f;
	CHECK(GetHandleInformation((HANDLE)(INT_PTR)db_net(&d)->sock, &f) && !(f & HANDLE_FLAG_INHERIT));
#else
	CHECK(fcntl(db_net(&d)->fd, F_GETFD) & FD_CLOEXEC && fcntl(db_net(&d)->fd, F_GETFL) & O_NONBLOCK);
#endif
	/* SSMS's session options */
	CHECK(is(&d, "select @@options o", "o\n5496\n(1 row affected)\n"));
	/* text in both directions: outside the BMP, and Latin-1 */
	CHECK(is(&d, "select N'\U0001F600é' x", "x\n\U0001F600é\n(1 row affected)\n"));
	/* a message's text as it is; a value's escaped, one per cell */
	CHECK(is(&d, "print 'a' + char(9) + 'b' + char(10) + 'c'; select 'a' + char(9) + 'b' + char(10) + 'c' x", "a\tb\nc\nx\na\\tb\\nc\n(1 row affected)\n"));
	/* a column name escaped as a value is */
	CHECK(is(&d, "select 1 as [a\tb]", "a\\tb\n1\n(1 row affected)\n"));
	/* the layout's marks: the names, each row, a NULL, an error, each statement's end */
	CHECK(raw(&d, "select 1 a, null b; select 1/0 x; print 'hi'", NET_HEAD "a\tb\n" NET_ROW "1\t" NET_NULL "\n" NET_END "(1 row affected)\n"
		NET_HEAD "x\n" NET_ERR "Msg 8134, Level 16, State 1, Line 1\nDivide by zero error encountered." NET_ERR "\n" NET_END "hi\n" NET_END));
	/* a cancel while no batch runs sends nothing */
	CHECK(!db_cancel(&d) && db_state(&d) == DB_READY && !db_pending(&d));
	/* a cancel after the batch's last DONE was sent: the server still sends
	   DONE_ATTN, which must end this run, not the next (SqlRun.tla's
	   "firstdone").  The batch is sent and its whole reply waits unread
	   before the cancel goes, so the DONE_ATTN comes in a later read (sent
	   together, the plant was caught 0 of 1 times) */
	db_out(&d)->n = 0;
	CHECK(!db_query(&d, "select 1 as one") && !db_io(&d, 0) && !nanosleep(&(struct timespec){0, 200000000}, NULL));
	CHECK(db_state(&d) == DB_BUSY && !db_cancel(&d) && !run(&d, DB_READY, 0));
	CHECK(is(&d, "select 2 as two", "two\n2\n(1 row affected)\n"));
	/* a cancelled result reads on to the server's DONE_ATTN and shows no
	   error of its own; the connection then runs the next batch */
	CHECK(!batch(&d, "select top 2000000 a.object_id from sys.all_objects a, sys.all_objects b", 1000));
	CHECK(db_state(&d) == DB_READY && !strstr(db_out(&d)->s, "Msg") && d.t.rows >= 1000 && d.t.rows < 2000000);
	CHECK(is(&d, "select 1 as one", "one\n1\n(1 row affected)\n"));
	/* a batch ending in EXEC ends with DONEPROC, not DONE (the review of
	   PR 133); cancelling a running procedure */
	CHECK(is(&d, "exec sp_executesql N'select 1 a'", "a\n1\n(1 row affected)\n"));
	CHECK(!batch(&d, "exec sp_executesql N'select top 2000000 a.object_id from sys.all_objects a, sys.all_objects b'", 1000));
	CHECK(db_state(&d) == DB_READY && !strstr(db_out(&d)->s, "Msg") && d.t.rows < 2000000);
	CHECK(is(&d, "select 1 as one", "one\n1\n(1 row affected)\n"));
	/* a transaction's descriptor comes from the server and goes back with each batch */
	CHECK(!batch(&d, "begin tran", 0) && d.t.txn);
	CHECK(is(&d, "select @@trancount n", "n\n1\n(1 row affected)\n"));
	CHECK(!batch(&d, "rollback", 0) && !d.t.txn);
	db_close(&d);
	refusals(0, "Login failed for user 'sa'");
	/* nothing listens on port 1: the refusal is reported, not waited on */
	CHECK((tds_open(&d.t, "127.0.0.1", 1, NULL, "sa", pass, "master", 1) || run(&d, TDS_READY, 0)) && strstr(d.t.net.err, "refused"));
	tds_close(&d.t);
#ifndef _WIN32   /* the Windows login is Windows's */
	CHECK(tds_open(&d.t, "127.0.0.1", 1433, NULL, NULL, NULL, "master", 1) && strstr(d.t.net.err, "needs Windows"));
	tds_close(&d.t);
#endif
	oracle("tests/test_sql_tds.py", argv[0]);

	if (!up(&d, 1)) return 1;
	/* text in both directions; a message's text as it is, a value's escaped */
	CHECK(is(&d, "select '\U0001F600é' x", "x\n\U0001F600é\n(SELECT 1)\n"));
	CHECK(is(&d, "do $$ begin raise notice 'a\tb'; end $$; select E'a\\tb' x", "NOTICE 00000: a\\tb\n(DO)\nx\na\\tb\n(SELECT 1)\n"));
	CHECK(raw(&d, "select 1 a, null b; select nope", NET_HEAD "a\tb\n" NET_ROW "1\t" NET_NULL "\n" NET_END "(SELECT 1)\n"
		NET_ERR "ERROR 42703: column \"nope\" does not exist (at character 28)" NET_ERR "\n"));
	/* a cancel while no query runs sends nothing */
	CHECK(!db_cancel(&d) && db_state(&d) == DB_READY && !db_pending(&d));
	/* a cancelled query shows no error of its own (57014 is ours); the
	   connection then runs the next */
	CHECK(!batch(&d, "select g from generate_series(1, 20000000) g", 1000));
	CHECK(db_state(&d) == DB_READY && !strstr(db_out(&d)->s, "ERROR") && d.g.rows >= 1000 && d.g.rows < 20000000);
	CHECK(is(&d, "select 1 as one", "one\n1\n(SELECT 1)\n"));
	/* a cancel is done once the server closes its connection, so the next
	   query is never the one cancelled (the review of PR 133: 16 of 20
	   were); the reply waits unread 20 ms, as there */
	for (int i = 0; i < 20; i++) {
		db_out(&d)->n = 0;
		CHECK(!db_query(&d, "select 1") && !db_io(&d, 0) && !nanosleep(&(struct timespec){0, 20000000}, NULL));
		CHECK(!db_cancel(&d) && !run(&d, DB_READY, 0));
		CHECK(is(&d, "select pg_sleep(0.05), 2 x", "pg_sleep\tx\n\t2\n(SELECT 1)\n"));
	}
	/* the transaction state comes from the server's ReadyForQuery */
	CHECK(!batch(&d, "begin", 0) && d.g.txn == 'T');
	CHECK(!batch(&d, "select 1/0", 0) && d.g.txn == 'E' && strstr(db_out(&d)->s, "ERROR 22012: division by zero"));
	CHECK(!batch(&d, "rollback", 0) && d.g.txn == 'I');
	/* the server's error 57014 when no cancel of ours runs (a timeout) is shown */
	CHECK(!batch(&d, "set statement_timeout = 10; select pg_sleep(1)", 0) && strstr(db_out(&d)->s, "ERROR 57014"));
	CHECK(!batch(&d, "set statement_timeout = 0", 0));
	/* a column name escaped as a value is */
	CHECK(is(&d, "select 1 as \"a\tb\"", "a\\tb\n1\n(SELECT 1)\n"));
	CHECK(!d.g.pass[0]);   /* the password is not kept past the login */
	db_close(&d);
	refusals(1, "password authentication failed for user \"postgres\"");
	/* SCRAM: the right proof is sent and the server's checked; a wrong
	   server signature and a nonce that does not extend ours refused */
	const char *sf = "r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,s=W22ZaJ0SNY7soEsUEjb6gQ==,i=4096";
#ifndef _WIN32
	stale_ready();
	close_notify();
	/* only trust takes 'N' (a relay could answer it: PR 201's review); no other answer */
	CHECK(no_tls("N", 1) && !no_tls("N", 0) && !no_tls("E", 1));
	CHECK(opened(1) && !opened(0));
	browser();
	named(getenv("SQL_SA_PASSWORD"));
#endif
	cancel_tokens();
	const char *pf = "c=biws,r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,p=qvT2SWdEH5Q06albL+hjSYuUhCG7VndFyzIb7CK4n9k=";
	CHECK(scram(sf, "v=3HO6Qt1M4MKJrmlKaoOqLAI0/0TV0HZe7J9H3MBtSOg=", pf));
	CHECK(!scram(sf, "v=3HO6Qt1M4MKJrmlKaoOqLAI0/0TV0HZe7J9H3MBtSOh=", pf));
	CHECK(!scram("r=xOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,s=W22ZaJ0SNY7soEsUEjb6gQ==,i=4096", "v=3HO6Qt1M4MKJrmlKaoOqLAI0/0TV0HZe7J9H3MBtSOg=", pf));
	CHECK(!scram(sf, sf, pf));   /* a second server-first: one PBKDF2 a login, not one a message (PR 229's review) */
	/* at most 100000 rounds, pgjdbc's default (proofs from Python's hashlib) */
	CHECK(scram("r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,s=W22ZaJ0SNY7soEsUEjb6gQ==,i=100000", "v=/MpoEGUB6BxYH7to5fxCGe79oNmYEdklbFEMZTcTEDI=",
		"c=biws,r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,p=RkQfrr7InCFRmhEitjRlXg/zlxNBkUKUSG7CJ6X8WP4="));
	CHECK(!scram("r=rOprNGfwEbeRWgbNEkqO%hvYDpWUa2RaTCAfuxFIlj)hNlF$k0,s=W22ZaJ0SNY7soEsUEjb6gQ==,i=100001", "v=/MpoEGUB6BxYH7to5fxCGe79oNmYEdklbFEMZTcTEDI=", pf));
#ifndef _WIN32   /* Windows trusts its ROOT store, not SSL_CERT_FILE; the name check is the same code */
	/* the host name: with the test server's own certificate trusted, a
	   checked login to 127.0.0.1 still fails, on the name */
	char ca[] = "/tmp/sql_caXXXXXX", cmd[512];
	int fd = mkstemp(ca);
	snprintf(cmd, sizeof cmd, "openssl s_client -starttls postgres -connect 127.0.0.1:5432 </dev/null 2>/dev/null | sed -n '/BEGIN CERT/,/END CERT/p' > %s", ca);
	CHECK(fd >= 0 && !close(fd) && !system(cmd));
	setenv("SSL_CERT_FILE", ca, 1);
	CHECK(login(&d, 1, 0) && strstr(db_net(&d)->err, "mismatch"));
	db_close(&d);
	unsetenv("SSL_CERT_FILE");
	unlink(ca);
#endif
	oracle("tests/test_sql_pg.py", argv[0]);
	oracle("tests/test_sql_flow.py", argv[0]);
	oracle("tests/test_sql_same.py", argv[0]);
	if (oracle_db(argv[0])) return 1;
#ifdef _WIN32   /* winpass.sh's summary line */
	fprintf(stderr, "test_sql: the servers: login, text, cancel, transactions, refusals\n");
#endif
	return 0;
}
