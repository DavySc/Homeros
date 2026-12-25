/* A minimal Db2 for i client for one event loop, the third twin of tds.h
   and pg.h: the IBM i database host server (as-database, TLS from the
   first byte, port 9471), SHA-1 password substitute (QPWDLVL 2 and 3),
   SQL naming with one default schema, autocommit (*NONE).  The caller
   polls d->net.fd (for writing too while db2_pending) and, while a
   cancel's connection is open (d->kill.net.fd >= 0), that one too; then
   calls db2_io; rows (each value as the server's own text) and messages
   come out as text in d->out in the order the server sent them, with
   net.h's marks.  The host server takes one statement a request:
   db2_query splits the text on ; outside strings, delimited names,
   comments, BEGIN ... END bodies and IF, CASE and the loops, and runs the
   statements in turn, those after an error too. */
#ifndef SQL_DB2_H
#define SQL_DB2_H
#include <stdint.h>
#include "net.h"

/* one connection's login: the main one, and a cancel's own */
typedef struct {
	Net net;
	Str in;            /* bytes from the server (opened) */
	size_t at;         /* parsed up to in.s+at */
	int step;          /* db2.c's S_* */
	uint8_t cseed[8];  /* our random seed */
	uint32_t corr;     /* the next request's correlation id */
} Db2Link;

typedef struct Db2Col Db2Col;

typedef struct {
	Db2Link m, kill;      /* the connection; a second one only to cancel */
	int state;            /* DB2_* below */
	Str out, sql;         /* text for the caller; the statements being run */
	size_t from, next;    /* the statement running starts at from in sql, the next at next */
	char host[256], user[11], schema[129];   /* where a cancel goes; the login; the default schema ("" none) */
	char pass[257];       /* kept for a cancel's own login (the host server has no cancel key) */
	int port, trust;
	uint16_t ccsid;       /* the server job's CCSID: its messages and names */
	uint8_t job[26];      /* the server job (name, user, number) in that CCSID, for a cancel */
	int level;            /* the server's functional level */
	uint64_t rows, sets;  /* rows rendered, result sets */
	int quiet;            /* parse rows but render nothing (while cancelling) */
	int ready;            /* the query ended while the cancel's connection was still open */
	int dml, call;        /* the statement running says how many rows it changed; is a CALL */
	long left;            /* the CALL's result sets not read to their end yet */
	int ncol;             /* the open cursor's columns */
	Db2Col *col;          /* their formats */
	uint32_t block;       /* rows a fetch asks for */
	char ver[16];         /* the server's release, "7.5" (the picker shows it) */
} Db2;

/* the same numbers as TDS_* and PG_* for READY, BUSY, CANCEL and DEAD (db.h) */
enum { DB2_TLS, DB2_SEED, DB2_LOGIN, DB2_READY, DB2_BUSY, DB2_CANCEL, DB2_DEAD };

int  db2_open(Db2 *d, const char *host, int port, const char *user, const char *pass, const char *schema, int trust);
int  db2_query(Db2 *d, const char *sql);
int  db2_cancel(Db2 *d);   /* only while a query runs; 0 otherwise */
int  db2_pending(const Db2 *d);
int  db2_io(Db2 *d, int readable);   /* -1: the connection is gone (d->m.net.err) */
int  db2_parse(Db2 *d, Db2Link *l);   /* every whole reply in l->in (db2_io's; the fuzzer's) */
void db2_close(Db2 *d);
#endif
