/* One connection to SQL Server (tds.h), PostgreSQL (pg.h), Db2 for i
   (db2.h), Oracle (ora.h) or ClickHouse (ch.h) behind one interface, so the
   editor and the tests drive all five through one loop.  The clients' states have the same numbers
   (DB_* below). */
#ifndef SQL_DB_H
#define SQL_DB_H
#include "ch.h"
#include "db2.h"
#include "ora.h"
#include "pg.h"
#include "tds.h"

enum { DB_READY = TDS_READY, DB_BUSY = TDS_BUSY, DB_DEAD = TDS_DEAD };
_Static_assert((int)TDS_READY == (int)PG_READY && (int)TDS_BUSY == (int)PG_BUSY
	&& (int)TDS_CANCEL == (int)PG_CANCEL && (int)TDS_DEAD == (int)PG_DEAD, "the clients' states");
_Static_assert((int)TDS_READY == (int)DB2_READY && (int)TDS_BUSY == (int)DB2_BUSY
	&& (int)TDS_CANCEL == (int)DB2_CANCEL && (int)TDS_DEAD == (int)DB2_DEAD, "the clients' states");
_Static_assert((int)TDS_READY == (int)ORA_READY && (int)TDS_BUSY == (int)ORA_BUSY
	&& (int)TDS_CANCEL == (int)ORA_CANCEL && (int)TDS_DEAD == (int)ORA_DEAD, "the clients' states");
_Static_assert((int)TDS_READY == (int)CH_READY && (int)TDS_BUSY == (int)CH_BUSY
	&& (int)TDS_CANCEL == (int)CH_CANCEL && (int)TDS_DEAD == (int)CH_DEAD, "the clients' states");

/* the kinds db_open takes: 0 SQL Server, DB_PG, DB_DB2, DB_ORA, DB_CH */
enum { DB_TDS, DB_PG, DB_DB2, DB_ORA, DB_CH };
typedef struct { int pg, db2, ora, ch; union { Tds t; Pg g; Db2 i; Ora o; Ch c; }; } Db;

/* for DB_DB2, db is the default schema; for DB_ORA the service; inst is SQL Server's */
int  db_open(Db *d, int kind, const char *host, int port, const char *inst, const char *user, const char *pass, const char *db, int trust);
int  db_query(Db *d, const char *sql);
int  db_cancel(Db *d);
int  db_pending(const Db *d);
int  db_io(Db *d, int readable);
void db_close(Db *d);
static inline int db_state(const Db *d) { return d->ch ? d->c.state : d->ora ? d->o.state : d->db2 ? d->i.state : d->pg ? d->g.state : d->t.state; }
static inline uint64_t db_rows(const Db *d) { return d->ch ? d->c.rows : d->ora ? d->o.rows : d->db2 ? d->i.rows : d->pg ? d->g.rows : d->t.rows; }
static inline Str *db_out(Db *d) { return d->ch ? &d->c.out : d->ora ? &d->o.out : d->db2 ? &d->i.out : d->pg ? &d->g.out : &d->t.out; }
/* a transaction open: the server's word (TDS's ENVCHANGE, Postgres's
   ReadyForQuery T or E, the status that ends an Oracle call), never guessed from the text sent; Db2 for i runs
   with autocommit and no commitment control, so never; nor ClickHouse,
   whose BEGIN is an experiment one replicated server setup takes */
static inline int db_txn(const Db *d) { return d->ora ? ora_txn(&d->o) : d->db2 || d->ch ? 0 : d->pg ? d->g.txn == 'T' || d->g.txn == 'E' : d->t.txn != 0; }
/* the server's version from the login ("16.0", "17.2", "7.5"), "" before it */
static inline const char *db_ver(const Db *d) { return d->ch ? d->c.ver : d->ora ? d->o.ver : d->db2 ? d->i.ver : d->pg ? d->g.ver : d->t.ver; }
/* its fd is -1 between ClickHouse's runs, and another at the next (ch.h) */
static inline Net *db_net(Db *d) { return d->ch ? &d->c.l.net : d->ora ? &d->o.net : d->db2 ? &d->i.m.net : d->pg ? &d->g.net : &d->t.net; }
/* the cancel's own connection while it is open (Postgres's is done when
   the server closes it, pg.c; Db2's and ClickHouse's when its reply came), else NULL */
static inline Net *db_kill(Db *d) { return d->ch ? (d->c.kill.net.fd >= 0 ? &d->c.kill.net : NULL) : d->db2 ? (d->i.kill.net.fd >= 0 ? &d->i.kill.net : NULL) : d->pg && d->g.kill.fd >= 0 ? &d->g.kill : NULL; }
#endif
