/* PR 201 review probe: p201 <port> <trust 0|1> <sql>: logs in to PostgreSQL
   on 127.0.0.1:<port> as tests/test_sql.c does and prints the reply, whether
   the link is TLS, or the error.  Built by reviews/pr-153-repro/mk.sh. */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "db.h"
int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	Db d;
	const char *pass = getenv("SQL_PG_PASSWORD");
	int r = db_open(&d, 1, argc > 4 ? argv[4] : "127.0.0.1", atoi(argv[1]), "postgres", pass ? pass : "", "postgres", atoi(argv[2]));
	for (int sent = 0; !r && db_state(&d) != DB_DEAD;) {
		if (db_state(&d) == DB_READY) { if (sent) break; sent = 1; if (db_query(&d, argv[3])) break; }
		struct pollfd p = {db_net(&d)->fd, (short)(POLLIN | (db_pending(&d) ? POLLOUT : 0)), 0};
		if (poll(&p, 1, 5000) <= 0) { printf("timeout\n"); return 3; }
		if (db_io(&d, p.revents & (POLLIN | POLLHUP | POLLERR)) < 0) break;
	}
	if (r || db_state(&d) == DB_DEAD) { printf("REFUSED: %s\n", db_net(&d)->err); return 1; }
	printf("tls=%d\n", db_net(&d)->tls);
	fwrite(db_out(&d)->s, 1, db_out(&d)->n, stdout);
	return 0;
}
