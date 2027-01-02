/* A minimal ClickHouse client for one event loop, the twin of pg.h, over
   the HTTP interface: each statement is a POST, its answer
   TabSeparatedWithNames, whose cells are net.h's text already.  A run has
   one connection, closed at its end (the server drops an idle one after
   30 s), and between runs none: c->net.fd is -1 while CH_READY.  What must
   outlive a run (SET, USE, temporary tables) is in the server's session
   (session_id), which it keeps an hour after the last statement.  TLS, or
   plain text when the line says trust (8443: TLS, its certificate not
   checked). */
#ifndef SQL_CH_H
#define SQL_CH_H
#include <stdint.h>
#include "net.h"

typedef struct { Net net; Str in, req; } ChLink;   /* bytes come, opened; the request the handshake holds up */

typedef struct {
	ChLink l, kill;      /* the run's connection; a second one only to cancel */
	int state;           /* CH_* below */
	Str out, sql, body;  /* text for the caller; the run's statements; the answer's bytes not read yet */
	size_t next, from;   /* the statement after this one, this one's place in sql */
	size_t at;           /* parsed up to l.in.s+at */
	char host[256], user[256], pass[256], id[48], tag[32];   /* id: the session's; tag: what marks an error amid the rows */
	int port, trust;
	unsigned nq, was;    /* statements sent (the query id is id-nq), before the run */
	int phase, chunked, status, last;   /* the answer: PH_* of ch.c, its HTTP status; the server closes after it */
	size_t left;         /* bytes left of the chunk */
	int grid;            /* its rows: 1 names next, 2 rows; 0 another format's lines */
	int broke;           /* an error came amid the rows: body holds it */
	int plan, pipe;      /* sql.c's: 1 EXPLAIN (then, pipe, EXPLAIN PIPELINE), 2 EXPLAIN ANALYZE of what reads */
	int brief;           /* sql.c's, for its own queries: a set without rows and what a statement took are not shown */
	int pre;             /* the bytes put before the statement */
	int quiet;           /* cancelled: nothing more is shown */
	int again;           /* 1: a KILL found nothing; ch_io(c, 0) sends the next, which sql.c does after a pause (2: it will) */
	uint64_t rows, set, had;  /* rows rendered, this statement's, those before the run */
	double ms, read, bytes, wrote, whole;   /* X-ClickHouse-Summary; whole: the answer's rows, 0 when it was sent before the end, so what it took is not known */
	char ver[16];
} Ch;

enum { CH_LOGIN = 2, CH_READY, CH_BUSY, CH_CANCEL, CH_DEAD };

int  ch_open(Ch *c, const char *host, int port, const char *user, const char *pass, const char *db, int trust);
int  ch_query(Ch *c, const char *sql);
int  ch_cancel(Ch *c);   /* only while a query runs; 0 otherwise */
int  ch_pending(const Ch *c);
int  ch_io(Ch *c, int readable);   /* -1: the connection is gone (c->l.net.err), or the session */
int  ch_parse(Ch *c);    /* what is whole in c->l.in (ch_io's; the fuzzer's) */
void ch_close(Ch *c);
#endif
