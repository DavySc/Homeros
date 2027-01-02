#include "db.h"

int db_open(Db *d, int kind, const char *host, int port, const char *inst, const char *user, const char *pass, const char *db, int trust)
{
	d->pg = kind == DB_PG, d->db2 = kind == DB_DB2, d->ora = kind == DB_ORA, d->ch = kind == DB_CH;
	return d->ch ? ch_open(&d->c, host, port, user, pass, db, trust)
		: d->ora ? ora_open(&d->o, host, port, user, pass, db, trust)
		: d->db2 ? db2_open(&d->i, host, port, user, pass, db, trust)
		: d->pg ? pg_open(&d->g, host, port, user, pass, db, trust) : tds_open(&d->t, host, port, inst, user, pass, db, trust);
}
int db_query(Db *d, const char *sql) { return d->ch ? ch_query(&d->c, sql) : d->ora ? ora_query(&d->o, sql) : d->db2 ? db2_query(&d->i, sql) : d->pg ? pg_query(&d->g, sql) : tds_batch(&d->t, sql); }
int db_cancel(Db *d) { return d->ch ? ch_cancel(&d->c) : d->ora ? ora_cancel(&d->o) : d->db2 ? db2_cancel(&d->i) : d->pg ? pg_cancel(&d->g) : tds_cancel(&d->t); }
int db_pending(const Db *d) { return d->ch ? ch_pending(&d->c) : d->ora ? ora_pending(&d->o) : d->db2 ? db2_pending(&d->i) : d->pg ? pg_pending(&d->g) : tds_pending(&d->t); }
int db_io(Db *d, int readable) { return d->ch ? ch_io(&d->c, readable) : d->ora ? ora_io(&d->o, readable) : d->db2 ? db2_io(&d->i, readable) : d->pg ? pg_io(&d->g, readable) : tds_io(&d->t, readable); }
void db_close(Db *d) { if (d->ch) ch_close(&d->c); else if (d->ora) ora_close(&d->o); else if (d->db2) db2_close(&d->i); else if (d->pg) pg_close(&d->g); else tds_close(&d->t); }
