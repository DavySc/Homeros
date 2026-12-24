/* A minimal Oracle client for one event loop, the fourth twin of tds.h,
   pg.h and db2.h: Oracle Net (TNS) and TTC as python-oracledb's thin mode
   speaks them, to Oracle Database 12.1 and later.  The caller polls
   o->net.fd (for writing too while ora_pending) and calls ora_io; rows and
   messages come out as text in o->out in the order the server sent them,
   with net.h's marks.  The server sends most types as it stores them,
   whatever a client asks for, so ora.c writes them as text itself; LOBs it
   converts, and what has no text of its own (JSON, XMLTYPE, objects) is
   asked for again through the server's own functions.  A
   PL/SQL block's DBMS_OUTPUT and a CREATE's compilation errors come after
   it, as messages.  TLS, unless the line says trust: then plain text, but
   on port 2484, Oracle's for TLS, TLS with any certificate. */
#ifndef SQL_ORA_H
#define SQL_ORA_H
#include <stdint.h>
#include "net.h"

typedef struct { uint8_t type, scale, wide; } OraCol;   /* ora.c's T_*; digits of a second; text in UTF-16, an object that is XML */

typedef struct {
	Net net;
	int state;           /* ORA_* below */
	Str in, msg, out;    /* packets from the server; their payload; text for the caller */
	size_t at;           /* parsed up to msg.s+at */
	char user[129], pass[257], service[129];
	int plain;           /* no TLS */
	uint32_t sdu;        /* the largest packet; 0 before the ACCEPT, whose length is 2 bytes */
	int field;           /* the TTC field version both speak */
	int late;            /* the server is 20c or later: an error has two more fields, whatever version we ask for (measured on 23.26) */
	uint8_t seq;         /* the last function call's number */
	int step;            /* what the reply being read answers: ora.c's S_* */
	int own;             /* whose query runs: ora.c's MINE, OUTPUT, ERRORS */
	Str sql;             /* the run's text, its statements one by one */
	size_t from, stop, next, src;   /* the one running: [from, stop); the text after it; its source, from a CREATE's PROCEDURE (0 none) */
	int query, dml, plsql;   /* its kind, by its first word */
	uint32_t cursor;     /* the query's cursor on the server, 0 none; closed with the next call */
	int ncol;            /* its columns */
	OraCol *col;
	int odd;             /* 1 one of them has no text of its own, 2 asked again with the server's */
	size_t *end, *was;   /* where each cell of row, of last ends */
	Str cell;            /* a value as it came */
	Str row, last;       /* the row being read; the one before, whose equal cells the server leaves out */
	uint8_t *sent; size_t nsent;   /* the bits of the columns the next row has, none: all */
	int dry;             /* the message at `at` is long: measured until it is whole, then read */
	uint64_t count;      /* rows changed */
	int more, warned, failed;   /* the reply: rows left, compiled with errors, ended in an error */
	uint32_t status;     /* end-of-call status: a transaction is open */
	int broke, reset;    /* the cancel's break is unanswered; 1 our reset sent, 2 the server's here */
	uint64_t rows, sets; /* rows rendered, result sets */
	int quiet;           /* read rows but render nothing (while cancelling) */
	char ver[16];        /* the server's version (the picker shows it) */
	char vfr[128], sess[128], csk[64];   /* the login's challenge: AUTH_VFR_DATA, AUTH_SESSKEY, AUTH_PBKDF2_CSK_SALT */
	long vgen, sder;     /* its PBKDF2 counts */
	uint32_t vtype;      /* the password verifier's type */
	uint8_t key[32];     /* the session key */
	int proved;          /* the server has it too */
} Ora;

/* the same numbers as TDS_* and PG_* for READY, BUSY, CANCEL and DEAD (db.h) */
enum { ORA_TLS, ORA_ACCEPT, ORA_LOGIN, ORA_READY, ORA_BUSY, ORA_CANCEL, ORA_DEAD };

int  ora_open(Ora *o, const char *host, int port, const char *user, const char *pass, const char *service, int trust);
int  ora_query(Ora *o, const char *sql);   /* its statements, cut as SQL*Plus cuts them */
int  ora_cancel(Ora *o);   /* only while a query runs; 0 otherwise */
int  ora_pending(const Ora *o);
int  ora_io(Ora *o, int readable);   /* -1: the connection is gone (o->net.err) */
int  ora_parse(Ora *o);    /* every whole packet in o->in (ora_io's; the fuzzer's) */
void ora_close(Ora *o);
/* a transaction is open: the server's word in its last reply */
static inline int ora_txn(const Ora *o) { return (o->status & 2) != 0; }
#endif
