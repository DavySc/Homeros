/* What goes to SQL Server, apart from the login: a request and its packets.
   Proved down to machine code (design/proofs/c, Tds.lean): the server gets
   the batch's characters, every one, in the transaction that is open. */
#include "tds.h"
#include <string.h>
#include "uni.h"

/* As packets of the agreed size, each sealed as one TLS record (SQL Server
   closes the connection when a header is sealed alone, measured), sent as
   far as the socket takes them (net_send) */
int tds_send(Tds *t, uint8_t type, const char *s, size_t n)
{
	size_t room = t->pkt - 8, k;
	char p[32768];
	memset(p, 0, 8), p[0] = (char)type;
	do {
		k = n < room ? n : room;
		p[1] = k == n, p[2] = (char)((k + 8) / 256), p[3] = (char)(k + 8), p[6]++;
		memcpy(p + 8, s, k);
		if (net_send(&t->net, p, k + 8)) return -1;
		s += k, n -= k;
	} while (n);
	t->eom = 0;
	return net_flush(&t->net);
}

int tds_le(Str *b, uint64_t v, size_t n)
{
	char s[8];
	for (size_t i = 0; i < n; i++) s[i] = (char)(v >> (8 * i));
	return str_add(b, s, n);
}

int tds_utf16(Str *b, const char *z)
{
	const unsigned char *s = (const unsigned char *)z;
	size_t n = strlen(z);
	unsigned short w[2];
	for (size_t i = 0; i < n; i += uni_len(s, n, i))
		for (int m = uni_put16(w, uni_cp(s, n, i)), x = 0; x < m; x++)
			if (tds_le(b, w[x], 2)) return -1;
	return 0;
}

int tds_batch(Tds *t, const char *sql)
{
	if (t->state != TDS_READY) return -1;
	Str b = {0};   /* ALL_HEADERS: the transaction descriptor, one request outstanding */
	int r = tds_le(&b, 22, 4) || tds_le(&b, 18, 4) || tds_le(&b, 2, 2) || tds_le(&b, t->txn, 8) || tds_le(&b, 1, 4)
		|| tds_utf16(&b, sql) || tds_send(t, 0x01, b.s, b.n);
	str_free(&b);
	if (!r) t->state = TDS_BUSY;
	return r ? -1 : 0;
}
