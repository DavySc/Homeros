/* Review PR 289, finding 2: the columns' bits kept from a result of few
   columns are read for a later result of many: row() reads o->sent past
   its end.  The fuzzer's own setting (15 columns, a reply's rows awaited),
   then: message 7 (a row), message 21 (2 bytes of bits), message 16 (a describe of 4000
   columns), message 7 (a row). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include "../../src/sql/ora.h"
static Str m;
static void b(unsigned v) { net_put(&m, v, 1); }
int main(void)
{
	int sv[2];
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	Ora o = { .net.fd = sv[0], .plain = 1, .sdu = 8192, .field = 8, .late = 1, .step = 6 /* S_ROWS */, .state = ORA_BUSY, .proved = 1, .ncol = 15 };
	o.col = calloc(15, sizeof *o.col), o.end = calloc(15, sizeof *o.end), o.was = calloc(15, sizeof *o.was);
	for (int i = 0; i < 15; i++) o.col[i].type = 1;
	b(7); for (int i = 0; i < 15; i++) b(0);  /* a row of the first result, all NULL: later rows have one before them */
	b(21), b(0), b(0), b(0);                 /* the bits: no column sent */
	b(16), b(0), b(0), b(2), b(0x0F), b(0xA0), b(0);   /* describe: 4000 columns */
	for (int i = 0; i < 4000; i++) {
		b(1), b(0), b(0), b(0);              /* VARCHAR, flags, scale */
		b(1), b(10);                         /* its size */
		b(0), b(0), b(0), b(0), b(0);        /* 2 skipped, an OID, 1 skipped, the charset */
		b(0), b(0), b(0), b(0), b(0);        /* form, 2 skipped, 2 raw */
		b(1), b(1), b(1), b('C');            /* its name */
		b(0), b(0), b(0), b(0);              /* schema, type name, 1 skipped, flags */
	}
	b(0), b(0), b(0), b(0), b(0), b(0);
	b(7);                                    /* a row */
	Str p = {0};
	net_put(&p, m.n + 10, 4), net_put(&p, 6u << 24, 4), net_put(&p, 0, 2), str_add(&p, m.s, m.n);
	str_add(&o.in, p.s, p.n);
	int r = ora_parse(&o);
	printf("ora_parse %d (%s) ncol %d nsent %zu\n", r, o.net.err, o.ncol, o.nsent);
	return 0;
}
