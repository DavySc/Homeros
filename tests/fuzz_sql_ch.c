/* libFuzzer: any server bytes through package 22's ClickHouse answer
   parser.  Byte 0 picks a cut, byte 1 what was asked (a login, a
   statement, one cancelled; its plan, an editor's own query): the bytes
   parsed whole must give the same text, rows and state as the bytes parsed
   in two pieces. */
#include <stdlib.h>
#include <string.h>
#include "../src/sql/ch.h"

static int run(Ch *c, const uint8_t *d, size_t n, size_t cut, int how)
{
	static const int states[] = { CH_BUSY, CH_LOGIN, CH_CANCEL, CH_BUSY };
	*c = (Ch){ .l.net.fd = -1, .kill.net.fd = -1, .state = states[how & 3], .quiet = (how & 3) == 2, .brief = how >> 2 & 1, .plan = how >> 3 & 1, .pre = how >> 3 & 1 };
	int r = str_addz(&c->sql, "SELECT \xC3\xA9;") || (c->next = c->sql.n, str_add(&c->l.in, (const char *)d, cut)) || ch_parse(c);
	return r || str_add(&c->l.in, (const char *)d + cut, n - cut) || ch_parse(c);
}

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	if (n < 2) return 0;
	size_t cut = d[0] % (n - 1);
	Ch a, b;
	int ra = run(&a, d + 2, n - 2, 0, d[1]), rb = run(&b, d + 2, n - 2, cut, d[1]);
	if (ra != rb || a.state != b.state || strcmp(a.ver, b.ver) || strcmp(a.l.net.err, b.l.net.err) || (!ra && (a.out.n != b.out.n || (a.out.n && memcmp(a.out.s, b.out.s, a.out.n)) || a.rows != b.rows))) abort();
	ch_close(&a), ch_close(&b);
	return 0;
}
