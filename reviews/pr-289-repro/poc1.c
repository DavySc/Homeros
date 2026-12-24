/* Review PR 289, finding 1: a server's message 21 (the columns' bits)
   before any describe frees o->sent through realloc(p, 0), and ora_close
   frees it again.  Two DATA packets a listener may send in place of its
   ACCEPT: no login is needed. */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "../../src/sql/ora.h"
int main(void)
{
	int sv[2];
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	Ora o = { .net.fd = sv[0], .plain = 1, .state = ORA_ACCEPT };
	/* message 6 (a row header) with one byte of bits, then message 21 */
	static const unsigned char m[] = { 6, 0, 0,0,0,0, 1,1, 0, 0xFF, 0,   21, 0 };
	net_put(&o.in, sizeof m + 10, 2), net_put(&o.in, 0, 2), net_put(&o.in, 6u << 24, 4), net_put(&o.in, 0, 2);
	str_add(&o.in, (const char *)m, sizeof m);
	int r = ora_parse(&o);
	printf("ora_parse %d (%s)\n", r, o.net.err);
	o.net.fd = -1;
	ora_close(&o);
	puts("closed");
	return 0;
}
