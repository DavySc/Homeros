/* Review PR 289, finding 3: a describe answered with only the call's end
   (message 4, no error, no message 16) is taken as described: ended()
   asks for the rows, and a row then read with no columns goes through
   o->end, which is NULL (keep(), a CREATE's compilation errors).  The
   client waits for the describe of its all_errors query, the state after
   a CREATE PROCEDURE that compiled with errors. */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "../../src/sql/ora.h"
static void data(Ora *o, const unsigned char *m, size_t n)
{
	net_put(&o->in, n + 10, 4), net_put(&o->in, 6u << 24, 4), net_put(&o->in, 0, 2), str_add(&o->in, (const char *)m, n);
}
int main(void)
{
	int sv[2];
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	Ora o = { .net.fd = sv[0], .plain = 1, .sdu = 8192, .field = 8, .late = 1, .step = 5 /* S_DESCRIBE */, .own = 2 /* ERRORS */, .state = ORA_BUSY, .proved = 1 };
	str_add(&o.sql, "CREATE PROCEDURE p IS BEGIN x; END;", 36), o.sql.n = 35, o.stop = 35, o.src = 7;
	unsigned char end[33] = { 4 }, row[] = { 7 };   /* the call's end: every field 0 */
	data(&o, end, sizeof end);
	int r = ora_parse(&o);
	printf("ora_parse %d, step %d (6: rows awaited), ncol %d\n", r, o.step, o.ncol);
	fflush(stdout);
	data(&o, row, sizeof row);
	printf("ora_parse %d\n", ora_parse(&o));
	return 0;
}
