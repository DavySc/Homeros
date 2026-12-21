/* Package 22: Db2 for i's client without a server (CI has none).  The
   main and the cancel's connections are socket pairs still in the clear;
   the replies are templates with no parameters. */
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "check.h"
#include "../src/sql/db2.h"

int main(void)
{
	int m[2], k[2];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, m) && !socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, k));
	/* a cancelled statement ends while the cancel's connection is still
	   open: no new query until it closes, or the cancel could hit that one
	   (PgCancel.tla's rule) */
	Db2 d = { .m.net.fd = m[0], .m.net.tls = 1, .kill.net.fd = k[0], .kill.net.tls = 1, .state = DB2_CANCEL, .quiet = 1, .ccsid = 37 };
	d.m.step = 6;   /* S_EXEC (db2.c) */
	char ok[40] = {0, 0, 0, 40};
	CHECK(!str_add(&d.m.in, ok, sizeof ok) && !db2_parse(&d));
	CHECK(d.state == DB2_CANCEL && db2_query(&d, "DELETE FROM T") == -1);
	CHECK(!db2_io(&d, 0) && d.state == DB2_CANCEL);
	close(k[1]);
	CHECK(!db2_io(&d, 0) && d.state == DB2_READY && !d.quiet && d.kill.net.fd == -1);
	d.m.net.tls = 0;   /* no TLS to say goodbye through */
	db2_close(&d);
	close(m[1]);
	return 0;
}
