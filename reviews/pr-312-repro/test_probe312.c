/* PR 312 review probes: db2.c's CALL result sets over a socket pair; prints
   each request the client sends (function id, close's reuse byte) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "check.h"
#include "../src/sql/db2.h"

static int peer;
static int reply(Db2 *d, unsigned rc, unsigned cp, const char *v, size_t n)
{
	Str b = {0};
	size_t k = cp ? 6 + n : 0;
	int r = net_put(&b, 40 + k, 4) || str_add(&b, (char[30]){0}, 30) || net_put(&b, rc > 0, 2) || net_put(&b, rc, 4) || (cp && (net_put(&b, k, 4) || net_put(&b, cp, 2) || str_add(&b, v, n)))
		|| str_add(&d->m.in, b.s, b.n) || db2_parse(d, &d->m);
	str_free(&b);
	return r;
}
/* a reply of class cls */
static int replyc(Db2 *d, unsigned cls, unsigned rc, unsigned cp, const char *v, size_t n)
{
	Str b = {0};
	size_t k = cp ? 6 + n : 0;
	int r = net_put(&b, 40 + k, 4) || str_add(&b, (char[30]){0}, 30) || net_put(&b, cls, 2) || net_put(&b, rc, 4) || (cp && (net_put(&b, k, 4) || net_put(&b, cp, 2) || str_add(&b, v, n)))
		|| str_add(&d->m.in, b.s, b.n) || db2_parse(d, &d->m);
	str_free(&b);
	return r;
}
/* the requests sent since the last call */
static void sent(const char *what)
{
	static unsigned char b[1 << 16];
	ssize_t n = recv(peer, b, sizeof b, 0);
	printf("%-58s:", what);
	for (ssize_t i = 0; n > 0 && i + 40 <= n; ) {
		unsigned len = (unsigned)(b[i] << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]), fid = (unsigned)(b[i + 18] << 8 | b[i + 19]);
		printf(" %04X", fid);
		for (unsigned j = 40; j + 6 <= len; ) {
			unsigned pl = (unsigned)(b[i + j] << 24 | b[i + j + 1] << 16 | b[i + j + 2] << 8 | b[i + j + 3]), c = (unsigned)(b[i + j + 4] << 8 | b[i + j + 5]);
			if (c == 0x3810 || c == 0x3812) printf("(%04X=%02X)", c, b[i + j + pl - 1]);
			if (pl < 6) break;
			j += pl;
		}
		i += len;
	}
	printf("\n");
}
static void show(const Db2 *d)
{
	printf("    out:");
	for (size_t i = 0; i < d->out.n; i++) { unsigned char c = (unsigned char)d->out.s[i]; if (c >= 32 && c < 127) putchar(c); else printf("<%02X>", c); }
	printf("\n    state %d left %ld\n", d->state, d->left);
}

int main(void)
{
	int m[2];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, m));
	peer = m[1];
	Db2 d = { .m.net.fd = m[0], .kill.net.fd = -1, .state = DB2_READY, .ccsid = 37 };
	d.m.step = 3;
	char ca[136] = {[103] = 2, [131] = '\xF0', '\xF1', '\xF0', '\xF0', '\xC3'};
	/* the unit test's own format and row */
#include "fv.inc"
	/* 1: the server closes each set itself at its end (700): is the next opened, and with no close between? */
	CHECK(!db2_query(&d, "CALL P(); DELETE FROM A") && !reply(&d, 466, 0x3807, ca, sizeof ca)); sent("1 CALL sent, answered 2 sets");
	CHECK(!reply(&d, 0, 0x3812, fm, sizeof fm)); sent("1 set 1 described");
	CHECK(!replyc(&d, 2, 700, 0x380E, v, sizeof v)); sent("1 set 1 rows + 700");
	CHECK(!reply(&d, 0, 0x3812, fm, sizeof fm)); sent("1 set 2 described");
	CHECK(!replyc(&d, 2, 700, 0, NULL, 0)); sent("1 set 2 700");
	CHECK(!reply(&d, 0, 0, NULL, 0)); show(&d);
	/* 2: a cancel between the CALL going out and its answer: the sets stay unread; is anything closed? */
	d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P()")); sent("2 CALL sent");
	d.state = DB2_CANCEL;
	CHECK(!reply(&d, 466, 0x3807, ca, sizeof ca)); sent("2 answered 2 sets after a cancel"); show(&d);
	/* 3: a cancel while set 1 is read and the server closes it itself (700) */
	d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 466, 0x3807, ca, sizeof ca) && !reply(&d, 0, 0x3812, fm, sizeof fm)); sent("3 up to set 1's fetch");
	d.state = DB2_CANCEL;
	CHECK(!replyc(&d, 2, 700, 0x380E, v, sizeof v)); sent("3 cancel, then set 1 ends with 700"); show(&d);
	/* 4: SQLERRD(2) at its largest, every open refused */
	char big[136] = {[100] = 0x7F, '\xFF', '\xFF', '\xFF', [131] = '\xF0', '\xF1', '\xF0', '\xF0', '\xC3'};
	d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 466, 0x3807, big, sizeof big)); sent("4 2^31-1 sets"); show(&d);
	CHECK(!reply(&d, (unsigned)-501, 0, NULL, 0)); sent("4 open refused"); show(&d);
	/* 5: SQLERRD(2) negative */
	char neg[136] = {[100] = '\xFF', '\xFF', '\xFF', '\xFE', [131] = '\xF0', '\xF1', '\xF0', '\xF0', '\xC3'};
	d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 466, 0x3807, neg, sizeof neg)); sent("5 -2 sets"); show(&d);
	/* 6: a fetch of set 1 fails: set 2 still read? */
	d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 466, 0x3807, ca, sizeof ca) && !reply(&d, 0, 0x3812, fm, sizeof fm)); sent("6 up to set 1's fetch");
	CHECK(!reply(&d, (unsigned)-904, 0, NULL, 0)); sent("6 set 1's fetch fails"); show(&d);
	CHECK(!reply(&d, 0, 0x3812, fm, sizeof fm) && !reply(&d, 100, 0, NULL, 0)); sent("6 set 2 read"); show(&d);
	/* 7: an open answered without a format and without an error */
	d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P(); DELETE FROM A") && !reply(&d, 466, 0x3807, ca, sizeof ca) && !reply(&d, 0, 0, NULL, 0)); sent("7 open answered with no format"); show(&d);
	CHECK(!reply(&d, 0, 0, NULL, 0)); show(&d);
	/* 8: a warning other than 466 with sets */
	d.out.n = 0;
	CHECK(!db2_query(&d, "CALL P()") && !reply(&d, 462, 0x3807, ca, sizeof ca)); sent("8 warning 462 and 2 sets"); show(&d);
	CHECK(!reply(&d, (unsigned)-501, 0, NULL, 0));
	/* 9: a CALL in a block, a CALL after a label or in braces: not seen as CALLs */
	static const char *const q[] = {"BEGIN CALL P(); END", "{CALL P()}", "  \n-- c\ncAlL P()", "CALLS P()", "(CALL P())"};
	for (int i = 0; i < 5; i++) {
		CHECK(!db2_query(&d, q[i])); printf("%s -> call %d ", q[i], d.call); sent("9");
		d.state = DB2_READY; d.m.step = 3;
	}
	return 0;
}
