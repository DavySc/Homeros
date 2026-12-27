/* libFuzzer: any server bytes through package 22's Db2 for i reply
   parser.  Byte 0 picks a cut, byte 1 the reply the client waits for (a
   login step, a prepare, a fetch, an execute); the rest are replies.  The
   bytes parsed whole must give the same text, rows, sets and state as the
   bytes parsed in two pieces (a reply waits until all of it has arrived).
   The client's requests go to one end of a socket pair, drained here. */
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../src/sql/db2.h"

static int sv[2] = {-1, -1};

static void drain(void)
{
	char b[65536];
	while (recv(sv[1], b, sizeof b, MSG_DONTWAIT) > 0) {}
}

static int run(Db2 *d, const uint8_t *s, size_t n, size_t cut, int step)
{
	*d = (Db2){ .m.net.fd = sv[0], .kill.net.fd = -1, .state = step < 3 ? DB2_LOGIN : DB2_BUSY, .ccsid = 37, .level = 16 };
	d->m.step = step < 3 ? step : step + 1;   /* S_SEED, S_START, S_ATTR; S_PREP, S_FETCH, S_EXEC (db2.c) */
	strcpy(d->user, "U"), strcpy(d->pass, "p"), strcpy(d->schema, "S");
	int r = str_add(&d->sql, "VALUES 1;DELETE FROM S.T;CALL P();SELECT 2", 43) || (d->sql.n--, 0);
	r = r || str_add(&d->m.in, (const char *)s, cut) || db2_parse(d, &d->m);
	drain();
	r = r || str_add(&d->m.in, (const char *)s + cut, n - cut) || db2_parse(d, &d->m);
	drain();
	return r;
}

int LLVMFuzzerTestOneInput(const uint8_t *s, size_t n)
{
	if (sv[0] < 0 && socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) abort();
	if (n < 2) return 0;
	size_t cut = s[0] % (n - 1);
	int step = s[1] % 6;
	s += 2, n -= 2;
	Db2 a, b;
	int ra = run(&a, s, n, 0, step), rb = run(&b, s, n, cut, step);
	if (ra != rb || (!ra && (a.out.n != b.out.n || (a.out.n && memcmp(a.out.s, b.out.s, a.out.n)) || a.rows != b.rows || a.sets != b.sets || a.state != b.state))) abort();
	a.m.net.fd = b.m.net.fd = -1;   /* the pair stays open for the next input */
	db2_close(&a), db2_close(&b);
	return 0;
}
