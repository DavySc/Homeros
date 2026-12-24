/* libFuzzer: any server bytes through package 22's Oracle reply parser.
   Byte 0 picks a cut, byte 1 the reply the client waits for (ora.c's S_*,
   a cancel) and whether the rest is whole packets or one reply's messages,
   byte 2 whose query runs.  In one piece they must give the same text,
   rows, sets and state as in two: packets that come in two reads, a reply
   the server cut into two packets.  The client's requests go to one end
   of a socket pair, drained here. */
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../../src/sql/ora.h"

static int sv[2] = {-1, -1};

static int part(Ora *o, const uint8_t *s, size_t n, int bare)
{
	char b[65536];
	int r = (bare && (net_put(&o->in, n + 10, 4) || net_put(&o->in, 6u << 24, 4) || net_put(&o->in, 0, 2))) || str_add(&o->in, (const char *)s, n) || ora_parse(o);
	while (recv(sv[1], b, sizeof b, MSG_DONTWAIT) > 0) {}
	return r;
}

static int run(Ora *o, const uint8_t *s, size_t n, size_t cut, int how, int own)
{
	/* a column of each type (ora.c's T_*), and text in UTF-16 */
	static const OraCol cols[] = { {1, 0, 0}, {2, 0, 0}, {12, 0, 0}, {180, 6, 0}, {181, 9, 0}, {182, 0, 0}, {183, 3, 0}, {100, 0, 0}, {101, 0, 0}, {11, 0, 0}, {208, 0, 0}, {23, 0, 0}, {8, 0, 0}, {1, 0, 1}, {0, 0, 0} };
	enum { N = sizeof cols / sizeof *cols };
	int step = how & 7;
	*o = (Ora){ .net.fd = sv[0], .plain = 1, .sdu = how & 32 ? 0 : 8192, .field = 8, .late = 1, .step = step, .own = own % 3, .proved = 1 };
	o->state = how & 32 ? ORA_ACCEPT : step < 5 ? ORA_LOGIN : how & 8 ? ORA_CANCEL : ORA_BUSY, o->quiet = o->broke = o->state == ORA_CANCEL;
	strcpy(o->user, "U"), strcpy(o->pass, "p"), strcpy(o->service, "S");
	int nc = own & 8 ? (own & 16 ? 0 : 1) : N;   /* the review's: also one column, and none yet (no describe) */
	if (nc) o->col = malloc(sizeof cols), o->end = calloc(N, sizeof *o->end), o->was = calloc(N, sizeof *o->was);
	o->ncol = nc;
	if ((nc && (!o->col || !o->end || !o->was)) || str_add(&o->sql, "SELECT 1 FROM dual;CREATE PROCEDURE p IS\nBEGIN x; END;\n/\nDELETE t", 66)) abort();
	o->sql.n = 65, o->src = 26, o->stop = 54, o->next = 56, o->plsql = own & 4;
	if (nc) memcpy(o->col, cols, sizeof cols);
	return (cut && part(o, s, cut, !(how & 16))) || part(o, s + cut, n - cut, !(how & 16));
}

int LLVMFuzzerTestOneInput(const uint8_t *s, size_t n)
{
	if (sv[0] < 0 && socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) abort();
	if (n < 4 || n > 4096) return 0;
	size_t cut = s[0] % (n - 3);
	int how = s[1], own = s[2];
	s += 3, n -= 3;
	Ora a, b;
	int ra = run(&a, s, n, 0, how, own), rb = run(&b, s, n, cut, how, own);
	if (ra != rb || (!ra && (a.out.n != b.out.n || (a.out.n && memcmp(a.out.s, b.out.s, a.out.n)) || a.rows != b.rows || a.sets != b.sets || a.state != b.state))) abort();
	a.net.fd = b.net.fd = -1;   /* the pair stays open for the next input */
	ora_close(&a), ora_close(&b);
	return 0;
}
