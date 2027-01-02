/* Package 22: the bytes that go to SQL Server (src/sql/tds_send.c), without
   a server.  The first batch is written out; the sums are of the bytes
   tds.c's own send_msg gave for these messages before tds_send.c replaced
   it (run on both, 2027-01-01).  Nothing is connected: what is sent waits
   in snd, and the flush fails; the last part has a socket, and memory that
   runs out. */
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "check.h"
#include "../src/sql/tds.h"

#ifdef __SANITIZE_ADDRESS__
#define REAL __interceptor_realloc
#else
#define REAL __libc_realloc   /* make mcdc's build */
#endif
void *REAL(void *p, size_t n);
static long left = -1;   /* reallocs until the one that fails, -1: none does */
void *realloc(void *p, size_t n) { return left >= 0 && !left-- ? NULL : REAL(p, n); }

static uint32_t sum(Tds *t, uint32_t h)
{
	h = str_hash(h, t->net.snd.s, t->net.snd.n);
	str_free(&t->net.snd);
	return h;
}

int main(void)
{
	static const char one[] = "\1\1\0\x22\0\0\1\0" "\x16\0\0\0\x12\0\0\0\2\0" "\x88\x77\x66\x55\x44\x33\x22\x11" "\1\0\0\0" "x\0\xE9\0";
	static const struct { uint32_t size, batch, login; } want[] = {{512, 1951715922u, 1994807624u}, {4096, 3947770268u, 861017873u}, {32767, 3022991350u, 306363619u}};
	static const char *const part[] = {"select 1\n", "é", "€", "😀", "\xC3", "\xED\xA0\x80", "\xFF"};
	Tds t = {.pkt = 4096, .state = TDS_READY, .txn = 0x1122334455667788, .net.fd = -1};
	tds_batch(&t, "x\xC3\xA9");
	CHECK(t.net.snd.n == sizeof one - 1 && !memcmp(t.net.snd.s, one, sizeof one - 1));
	str_free(&t.net.snd);
	for (size_t i = 0; i < 3; i++) {
		size_t room = want[i].size - 8;
		uint32_t b = STR_HASH0, l = STR_HASH0;
		t.pkt = want[i].size;
		/* lengths around the ends of the first three packets */
		for (size_t n = room / 2 - 13; n < 3 * room / 2; n += n % (room / 2) == room / 2 - 9 ? room / 2 - 4 : 1) {
			Str s = {0};
			for (size_t k = 0; s.n < n; k++) CHECK(!str_addz(&s, k % 5 ? "a" : part[k / 5 % 7]));
			t.state = TDS_READY;
			tds_batch(&t, s.s);
			b = sum(&t, b);
			str_free(&s);
		}
		char *m = malloc(4 * room);
		CHECK(m);
		for (size_t k = 0; k < 4 * room; k++) m[k] = (char)rnd(256);
		for (size_t n = 0; n < 4 * room; n += n % room > 2 && n % room < room - 2 ? room - 2 - n % room : 1) {
			tds_send(&t, n % 2 ? 0x10 : 0x12, m, n);
			l = sum(&t, l);
		}
		free(m);
		CHECK(b == want[i].batch && l == want[i].login);
	}
	/* the k-th allocation of a batch of one packet and a bit fails, until none
	   does: no batch is called sent that is not, and none is sent unless the
	   connection is ready */
	char sql[401], got[2000];
	memset(sql, 'x', 400), sql[400] = 0;
	t.pkt = 512;
	int fd[2], k = 0;
	for (int r = -1; r; k++) {
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd));
		t.net.fd = fd[0], t.state = TDS_READY, left = k;
		r = tds_batch(&t, sql);
		left = -1;
		ssize_t n = recv(fd[1], got, sizeof got, MSG_DONTWAIT);
		CHECK(r ? r == -1 && t.state == TDS_READY && n < 0 : t.state == TDS_BUSY && n == 22 + 800 + 16 && got[513] == 1);
		CHECK(r || (tds_batch(&t, sql) == -1 && !t.net.snd.n && recv(fd[1], got, sizeof got, MSG_DONTWAIT) < 0));
		str_free(&t.net.snd);
		close(fd[0]), close(fd[1]);
	}
	CHECK(k > 3);
	printf("test_sql_send: ok\n");
	return 0;
}
