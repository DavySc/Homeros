/* One connection to SQL Server (tds.h) or PostgreSQL (pg.h) behind one
   interface, so the editor and the tests drive both through one loop.
   The two clients' states have the same numbers (DB_* below). */
#ifndef SQL_DB_H
#define SQL_DB_H
#include "pg.h"
#include "tds.h"

enum { DB_READY = TDS_READY, DB_BUSY = TDS_BUSY, DB_DEAD = TDS_DEAD };
_Static_assert((int)TDS_READY == (int)PG_READY && (int)TDS_BUSY == (int)PG_BUSY
	&& (int)TDS_CANCEL == (int)PG_CANCEL && (int)TDS_DEAD == (int)PG_DEAD, "the clients' states");

typedef struct { int pg; union { Tds t; Pg g; }; } Db;

int  db_open(Db *d, int pg, const char *host, int port, const char *inst, const char *user, const char *pass, const char *db, int trust);
int  db_query(Db *d, const char *sql);
int  db_cancel(Db *d);
int  db_pending(const Db *d);
int  db_io(Db *d, int readable);
void db_close(Db *d);
static inline int db_state(const Db *d) { return d->pg ? d->g.state : d->t.state; }
static inline uint64_t db_rows(const Db *d) { return d->pg ? d->g.rows : d->t.rows; }
static inline Str *db_out(Db *d) { return d->pg ? &d->g.out : &d->t.out; }
/* a transaction open: the server's word (TDS's ENVCHANGE, Postgres's
   ReadyForQuery T or E), never guessed from the text sent */
static inline int db_txn(const Db *d) { return d->pg ? d->g.txn == 'T' || d->g.txn == 'E' : d->t.txn != 0; }
/* the server's version from the login ("16.0", "17.2"), "" before it */
static inline const char *db_ver(const Db *d) { return d->pg ? d->g.ver : d->t.ver; }
static inline Net *db_net(Db *d) { return d->pg ? &d->g.net : &d->t.net; }
/* Postgres's cancel connection while it is open (the cancel is done when
   the server closes it, pg.c), else NULL */
static inline Net *db_kill(Db *d) { return d->pg && d->g.kill.fd >= 0 ? &d->g.kill : NULL; }
#endif
