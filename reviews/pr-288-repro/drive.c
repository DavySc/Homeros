/* review of PR 288: replies from a file through db2_parse, as tests/fuzz_sql_db2.c
   starts it (byte 1 of the file: the step), the client's text on stdout */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "../../src/sql/db2.h"
int main(int argc, char **argv)
{
	static unsigned char b[1 << 20];
	FILE *f = fopen(argv[1], "rb");
	size_t n = f ? fread(b, 1, sizeof b, f) : 0;
	int sv[2];
	if (argc < 2 || n < 2 || socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv)) return 2;
	int step = b[1] % 6;
	Db2 d = { .m.net.fd = sv[0], .kill.net.fd = -1, .state = step < 3 ? DB2_LOGIN : DB2_BUSY, .ccsid = 37, .level = 16 };
	d.m.step = step < 3 ? step : step + 1;
	strcpy(d.user, "U"), strcpy(d.pass, "p"), strcpy(d.schema, "S");
	const char *sql = argc > 2 ? argv[2] : "VALUES 1";
	str_add(&d.sql, sql, strlen(sql) + 1), d.sql.n--;
	str_add(&d.m.in, (char *)b + 2, n - 2);
	int r = db2_parse(&d);
	fwrite(d.out.s, 1, d.out.n, stdout);
	fflush(stdout);
	fprintf(stderr, "r %d state %d rows %llu err %s\n", r, d.state, (unsigned long long)d.rows, d.m.net.err);
	d.m.net.fd = -1, db2_close(&d);
	return 0;
}
