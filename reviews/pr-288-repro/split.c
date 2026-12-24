/* review of PR 288: the statements db2_query sends for a batch, each answered
   with an empty "ok" execute or prepare reply; one statement a line */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "../../src/sql/db2.h"
int main(int argc, char **argv)
{
	int sv[2];
	if (argc < 2 || socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, sv)) return 2;
	Db2 d = { .m.net.fd = sv[0], .kill.net.fd = -1, .state = DB2_READY, .ccsid = 37, .level = 16 };
	d.m.step = 3;
	int r = db2_query(&d, argv[1]), n = 0;
	for (int guard = 0; !r && guard < 50; guard++) {
		unsigned char b[65536];
		long k;
		while ((k = recv(sv[1], b, sizeof b, 0)) > 0)
			for (long o = 0; o + 40 <= k;) {   /* each request: its statement text (0x3831) */
				long len = b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3];
				for (long p = o + 40; p + 6 <= o + len;) {
					long ll = b[p] << 24 | b[p + 1] << 16 | b[p + 2] << 8 | b[p + 3];
					if ((b[p + 4] << 8 | b[p + 5]) == 0x3831) {
						printf("%d [", ++n);
						for (long q = p + 12; q + 1 < p + ll; q += 2) putchar(b[q + 1] == '\n' ? ' ' : b[q + 1]);
						printf("]\n");
					}
					p += ll;
				}
				o += len;
			}
		if (d.state != DB2_BUSY) break;
		char ok[40] = {0, 0, 0, 40};
		r = str_add(&d.m.in, ok, 40) || db2_parse(&d);
	}
	printf("state %s\n", d.state == DB2_READY ? "ready" : "other");
	d.m.net.fd = -1, db2_close(&d);
	return 0;
}
