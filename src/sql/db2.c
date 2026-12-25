/* The IBM i database host server's datastream (as-database, server ID
   0xE004): no public specification, so the working reference was JTOpen's
   source (IPL-1.0), read but not copied; every layout here was then
   checked against an IBM i 7.5 (2026-12-21, src/sql/README.md).  Each
   request and reply carries its length, so whole replies only, as pg.c.
   One request with a reply is outstanding at a time (link->step says
   which); requests without a reply (create RPB, close cursor) go just
   before the next one. */
#include "db2.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include "run.h"
#include "uni.h"
#include "ccsid.inc"

struct Db2Col { uint16_t type, scale, prec, ccsid; uint32_t len; };

/* a link's step: the reply it waits for */
enum { S_SEED, S_START, S_ATTR, S_IDLE, S_PREP, S_FETCH, S_EXEC, S_KILL };

enum { SERVER = 0xE004, RPB = 1 };
/* the operation result bitmap: what a reply carries */
#define O_DATA 0x80000000u
#define O_MSG 0x60000000u   /* message id and first-level text */
#define O_FORMAT 0x08000000u
#define O_ROWS 0x04000000u
#define O_SQLCA 0x02000000u
#define O_ATTRS 0x01000000u
/* a reply larger than this is refused (a block of rows is about 32 KB) */
enum { MAXREPLY = 64 << 20 };

static int dead(Db2 *d, const char *why)
{
	if (why) snprintf(d->m.net.err, sizeof d->m.net.err, "%s", why);
	d->state = DB2_DEAD;
	return -1;
}

/* ---- requests */

typedef struct { Str b; int n; } Par;   /* parameters and their count */
static int par(Par *p, int cp, const void *s, size_t n)
{
	p->n++;
	return net_put(&p->b, 6 + n, 4) || net_put(&p->b, (unsigned)cp, 2) || (n && str_add(&p->b, s, n));
}
static int p8(Par *p, int cp, unsigned v) { char s[1] = {(char)v}; return par(p, cp, s, 1); }
static int p16(Par *p, int cp, unsigned v) { char s[2] = {(char)(v >> 8), (char)v}; return par(p, cp, s, 2); }
static int p32(Par *p, int cp, uint32_t v) { char s[4] = {(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v}; return par(p, cp, s, 4); }
/* a string: CCSID, length (2 bytes, or 4 if wide), bytes */
static int pstr(Par *p, int cp, unsigned ccsid, const void *s, size_t n, int wide)
{
	p->n++;
	return net_put(&p->b, 6 + 2 + (wide ? 4 : 2) + n, 4) || net_put(&p->b, (unsigned)cp, 2) || net_put(&p->b, ccsid, 2)
		|| net_put(&p->b, n, wide ? 4 : 2) || (n && str_add(&p->b, s, n));
}

/* header (20 bytes), template (20), parameters; sent as one TLS record */
static int request(Db2Link *l, unsigned fid, unsigned rpb, uint32_t ors, Par *p)
{
	Str b = {0};
	int r = net_put(&b, 40 + p->b.n, 4) || net_put(&b, 0, 2) || net_put(&b, SERVER, 2) || net_put(&b, 0, 4) || net_put(&b, ++l->corr, 4)
		|| net_put(&b, 20, 2) || net_put(&b, fid, 2) || net_put(&b, ors, 4) || net_put(&b, 0, 4) || net_put(&b, rpb, 2) || net_put(&b, rpb, 2)
		|| net_put(&b, 0, 2) || net_put(&b, rpb, 2) || net_put(&b, 0, 2) || net_put(&b, (unsigned)p->n, 2)
		|| (p->b.n && str_add(&b, p->b.s, p->b.n)) || net_send(&l->net, b.s, b.n);
	str_free(&b), str_free(&p->b), *p = (Par){0};
	return r;
}

/* ASCII to CCSID 37 (names: users, schemas, the client's level); -1 for a byte 37 lacks */
static int ebcdic(const char *s, uint8_t *o, size_t n)
{
	for (size_t i = 0; i < n; i++) {
		int b = 255;
		while (b >= 0 && ccsid37[b] != (unsigned char)s[i]) b--;
		if (b < 0 || !s[i]) return -1;
		o[i] = (uint8_t)b;
	}
	return 0;
}

/* ---- login: random seeds, the start-server request with the SHA-1
   password substitute, then the SQL attributes */

static int seed(Db2Link *l)
{
	char b[28] = {0, 0, 0, 28, 1, 0, (char)(SERVER >> 8), (char)SERVER & 0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 0x70, 0x01};   /* client attribute 1: SHA-1 */
	if (RAND_bytes(l->cseed, 8) != 1) return -1;
	memcpy(b + 20, l->cseed, 8);
	l->step = S_SEED;
	return net_send(&l->net, b, 28) || net_flush(&l->net);
}

/* the user (10 characters, blank padded) and the password as UTF-16BE,
   trailing blanks off the password, as the host server hashes them */
static int u16be(Str *b, const char *s, size_t n)
{
	const unsigned char *u = (const unsigned char *)s;
	for (size_t i = 0; i < n; i += uni_len(u, n, i)) {
		unsigned short w[2];
		for (int m = uni_put16(w, uni_cp(u, n, i)), k = 0; k < m; k++)
			if (net_put(b, w[k], 2)) return -1;
	}
	return 0;
}

static int start(Db2 *d, Db2Link *l, const uint8_t *sseed)
{
	char uid[11];
	snprintf(uid, sizeof uid, "%-10s", d->user);
	size_t pn = strlen(d->pass);
	while (pn && d->pass[pn - 1] == ' ') pn--;
	Str t = {0}, s = {0};
	uint8_t tok[20], sub[20], e[10];
	int r = u16be(&t, uid, 10) || u16be(&t, d->pass, pn);
	if (!r) SHA1((unsigned char *)t.s, t.n, tok);
	r = r || str_add(&s, (char *)tok, 20) || str_add(&s, (char *)sseed, 8) || str_add(&s, (char *)l->cseed, 8) || u16be(&s, uid, 10) || net_put(&s, 1, 8);
	if (!r) SHA1((unsigned char *)s.s, s.n, sub);
	OPENSSL_cleanse(t.s, t.n), OPENSSL_cleanse(s.s, s.n), OPENSSL_cleanse(tok, sizeof tok);
	str_free(&t), str_free(&s);
	if (r || ebcdic(uid, e, 10)) return -1;
	/* header with client attribute 2 (job information back), template:
	   password substitute (3), send reply; then the substitute and the user */
	Str b = {0};
	r = net_put(&b, 20 + 2 + 26 + 16, 4) || net_put(&b, 0x0200, 2) || net_put(&b, SERVER, 2) || net_put(&b, 0, 8) || net_put(&b, 2, 2) || net_put(&b, 0x7002, 2)
		|| net_put(&b, 0x0301, 2) || net_put(&b, 26, 4) || net_put(&b, 0x1105, 2) || str_add(&b, (char *)sub, 20)
		|| net_put(&b, 16, 4) || net_put(&b, 0x1104, 2) || str_add(&b, (char *)e, 10) || net_send(&l->net, b.s, b.n) || net_flush(&l->net);
	str_free(&b);
	l->step = S_START;
	return r;
}

/* SQL naming, the default schema, ISO dates and times, '.', autocommit
   with no commitment control, statement text as UTF-16 (CCSID 1200), no
   compression, character data as the server stores it (we convert) */
static int attrs(Db2 *d, Db2Link *l)
{
	uint8_t sch[128];
	size_t sn = strlen(d->schema);
	Par p = {0};
	int r = p16(&p, 0x3801, 1200)
		|| par(&p, 0x3802, "\x00\x25\xF2\xF9\xF2\xF4", 6)                              /* language feature 2924, English */
		|| par(&p, 0x3803, "\x00\x25\xE5\xF7\xD9\xF2\xD4\xF0\xF1\x40\x40\x40", 12)    /* client level "V7R2M01   " */
		|| p8(&p, 0x3805, 0xF0) || p16(&p, 0x3806, 1) || p8(&p, 0x3824, 0xE8) || p16(&p, 0x380E, 0)
		|| p16(&p, 0x3807, 5) || p16(&p, 0x3809, 2) || p16(&p, 0x380B, 0) || p16(&p, 0x380C, 0) || p16(&p, 0x3823, 0)
		|| (sn && (ebcdic(d->schema, sch, sn) || pstr(&p, 0x380F, 37, sch, sn, 0)))
		|| p16(&p, 0x3812, 1) || p8(&p, 0x3821, 0xF2) || p32(&p, 0x3822, 32768) || p16(&p, 0x3811, 1)
		|| p32(&p, 0x3825, 0xF6000000)   /* ROWID, true autocommit, long names, BOOLEAN, several SQLCAs */
		|| par(&p, 0x3827, "\x00\x1F\x00\x1F\x00\x00", 6) || p8(&p, 0x3828, 0) || p8(&p, 0x383F, 0xE8);
	if (r) { str_free(&p.b); return -1; }
	l->step = S_ATTR;
	return request(l, 0x1F80, 0, O_DATA | O_ATTRS | O_MSG | O_SQLCA, &p) || net_flush(&l->net);
}

/* ---- text */

/* n bytes in CCSID ccsid as text (net_cp's raw); FOR BIT DATA (65535)
   and the CCSIDs not known here as hex */
static int text(Str *o, unsigned ccsid, const uint8_t *s, size_t n, int raw)
{
	const unsigned short *t = ccsid == 37 ? ccsid37 : ccsid == 1140 ? ccsid1140 : ccsid == 273 ? ccsid273 : NULL;
	if (t) {
		for (size_t i = 0; i < n; i++)
			if (net_cp(o, t[s[i]], raw)) return -1;
		return 0;
	}
	if (ccsid == 1208) {   /* decoded: Db2 may hold bytes that are no UTF-8, which would read as net.h's marks */
		for (size_t i = 0; i < n; i += uni_len(s, n, i))
			if (net_cp(o, uni_cp(s, n, i), raw)) return -1;
		return 0;
	}
	if (ccsid == 1200 || ccsid == 13488) return net_u16(o, s, n, 1, raw);
	if (ccsid == 819 || ccsid == 367) {
		for (size_t i = 0; i < n; i++)
			if (net_cp(o, s[i], raw)) return -1;
		return 0;
	}
	for (size_t i = 0; i < n; i++)
		if (str_addf(o, "%02X", s[i])) return -1;
	return 0;
}

/* digits[0..nd) with scale of them after the point, as the server's
   VARCHAR of a DECIMAL or NUMERIC: no leading zeros, none before the
   point either (".50", "-.050"; measured), "0" for a zero with no scale */
static int decimal(Str *o, const char *dg, int nd, int neg, int scale)
{
	int w = nd - scale, i = 0;
	while (i < w && dg[i] == '0') i++;
	int zero = 1;
	for (int k = 0; k < nd; k++) zero &= dg[k] == '0';
	if (neg && !zero && str_add(o, "-", 1)) return -1;
	if (i < w && str_add(o, dg + i, (size_t)(w - i))) return -1;
	if (!scale) return i == w && str_add(o, "0", 1);
	return str_add(o, ".", 1) || str_add(o, dg + (w > 0 ? w : 0), (size_t)(nd - (w > 0 ? w : 0)));
}

/* a densely packed decimal declet: three digits */
static void declet(unsigned b, char *d3)
{
#define B(i) ((b >> (i)) & 1)
	unsigned h, t, u;
	if (!B(3)) h = b >> 7 & 7, t = b >> 4 & 7, u = b & 7;
	else switch (b >> 1 & 3) {
	case 0: h = b >> 7 & 7, t = b >> 4 & 7, u = 8 + B(0); break;
	case 1: h = b >> 7 & 7, t = 8 + B(4), u = B(6) << 2 | B(5) << 1 | B(0); break;
	case 2: h = 8 + B(7), t = b >> 4 & 7, u = B(9) << 2 | B(8) << 1 | B(0); break;
	default: switch (b >> 5 & 3) {
		case 0: h = 8 + B(7), t = 8 + B(4), u = B(9) << 2 | B(8) << 1 | B(0); break;
		case 1: h = 8 + B(7), t = B(9) << 2 | B(8) << 1 | B(4), u = 8 + B(0); break;
		case 2: h = b >> 7 & 7, t = 8 + B(4), u = 8 + B(0); break;
		default: h = 8 + B(7), t = 8 + B(4), u = 8 + B(0); break;
		}
	}
#undef B
	d3[0] = (char)('0' + h), d3[1] = (char)('0' + t), d3[2] = (char)('0' + u);
}

/* w bits from bit lo (0 the lowest) of the n big-endian bytes at s */
static unsigned field(const uint8_t *s, int n, int lo, int w)
{
	unsigned v = 0;
	for (int k = lo + w - 1; k >= lo; k--) v = v << 1 | (s[n - 1 - k / 8] >> (k % 8) & 1);
	return v;
}

/* DECFLOAT(16) (8 bytes) or DECFLOAT(34) (16): IEEE 754-2008 decimal with
   a DPD coefficient, as the to-scientific-string of the decimal
   arithmetic specification */
static int decfloat(Str *o, const uint8_t *s, int n)
{
	int bits = n * 8, ec = n == 8 ? 8 : 12, nd = n == 8 ? 5 : 11, bias = n == 8 ? 398 : 6176;
	int neg = s[0] >> 7;
	unsigned g = field(s, n, bits - 6, 5), msd, em;
	if (g >> 3 == 3) {
		if ((g >> 1 & 3) == 3)   /* as the server writes them (measured) */
			return (neg && !(g & 1) && str_add(o, "-", 1)) || str_add(o, g & 1 ? (s[0] & 2 ? "SNAN" : "NAN") : "INFINITY", g & 1 ? (s[0] & 2 ? 4 : 3) : 8);
		msd = 8 + (g & 1), em = g >> 1 & 3;
	} else msd = g & 7, em = g >> 3;
	int e = (int)(em << ec | field(s, n, bits - 6 - ec, ec)) - bias;
	char dg[40];
	int k = 0;
	dg[k++] = (char)('0' + msd);
	for (int i = nd - 1; i >= 0; i--) declet(field(s, n, 10 * i, 10), dg + k), k += 3;
	int i = 0;
	while (i < k - 1 && dg[i] == '0') i++;
	const char *c = dg + i;
	int cn = k - i, ae = e + cn - 1;
	if (neg && str_add(o, "-", 1)) return -1;
	if (e <= 0 && ae >= -6) {
		if (!e) return str_add(o, c, (size_t)cn);
		int p = cn + e;
		if (p > 0) return str_add(o, c, (size_t)p) || str_add(o, ".", 1) || str_add(o, c + p, (size_t)(cn - p));
		if (str_add(o, "0.", 2)) return -1;
		for (int z = 0; z < -p; z++)
			if (str_add(o, "0", 1)) return -1;
		return str_add(o, c, (size_t)cn);
	}
	return str_add(o, c, 1) || (cn > 1 && (str_add(o, ".", 1) || str_add(o, c + 1, (size_t)(cn - 1)))) || str_addf(o, "E%s%d", ae > 0 ? "+" : "", ae);
}

/* a DOUBLE (a REAL widened) as the server's VARCHAR of it: 17
   significant digits less trailing zeros, d.dddE-x ("1.5E0", "0E0",
   "3.3333333333333331E-1"; measured) */
static int dbl(Str *o, double v)
{
	char b[40];
	snprintf(b, sizeof b, "%.16E", v);
	char *e = strchr(b, 'E');
	if (!e) return str_add(o, b, strlen(b));   /* inf, nan: no DOUBLE holds them */
	char *z = e;
	while (z[-1] == '0') z--;
	if (z[-1] == '.') z--;
	return str_add(o, b, (size_t)(z - b)) || str_addf(o, "E%d", atoi(e + 1));
}

/* one value of column c at s (c->len bytes) as the server's own text */
static int value(Str *o, const Db2Col *c, const uint8_t *s)
{
	uint32_t n = c->len;
	switch (c->type & 0xFFFE) {
	case 384: case 388: case 392: case 452: return text(o, c->ccsid, s, n, 0);   /* DATE, TIME, TIMESTAMP, CHAR */
	case 448: case 456: case 908: case 904: {   /* VARCHAR, LONG VARCHAR, VARBINARY, ROWID: a 2-byte length */
		uint32_t k = n >= 2 ? (uint32_t)net_be(s, 2) : 0;
		if (k > n - 2) k = n >= 2 ? n - 2 : 0;
		return text(o, (c->type & 0xFFFE) == 448 || (c->type & 0xFFFE) == 456 ? c->ccsid : 65535, s + 2, k, 0);
	}
	case 912: return text(o, 65535, s, n, 0);   /* BINARY */
	case 464: case 472: {   /* VARGRAPHIC: a length in characters */
		uint32_t k = n >= 2 ? 2 * (uint32_t)net_be(s, 2) : 0;
		if (k > n - 2) k = n >= 2 ? n - 2 : 0;
		return c->ccsid == 1200 || c->ccsid == 13488 ? net_u16(o, s + 2, k, 1, 0) : text(o, 65535, s + 2, k, 0);
	}
	case 468: return c->ccsid == 1200 || c->ccsid == 13488 ? net_u16(o, s, n, 1, 0) : text(o, 65535, s, n, 0);   /* GRAPHIC */
	case 404: case 408: case 412: {   /* BLOB, CLOB, DBCLOB below the LOB threshold: a 4-byte length */
		uint32_t k = n >= 4 ? (uint32_t)net_be(s, 4) : 0;
		int t = c->type & 0xFFFE;
		if (t == 412) k *= 2;
		if (k > n - 4) k = n >= 4 ? n - 4 : 0;
		return t == 412 ? net_u16(o, s + 4, k, 1, 0) : text(o, t == 404 ? 65535 : c->ccsid, s + 4, k, 0);
	}
	case 500: return n == 2 ? str_addf(o, "%d", (int16_t)net_be(s, 2)) : -1;
	case 496: return n == 4 ? str_addf(o, "%ld", (long)(int32_t)net_be(s, 4)) : -1;
	case 492: return n == 8 ? str_addf(o, "%lld", (long long)(int64_t)net_be(s, 8)) : -1;
	case 480: {   /* REAL, DOUBLE */
		if (n == 4) { uint32_t u = (uint32_t)net_be(s, 4); float f; memcpy(&f, &u, 4); return dbl(o, (double)f); }
		if (n == 8) { uint64_t u = net_be(s, 8); double v; memcpy(&v, &u, 8); return dbl(o, v); }
		return -1;
	}
	case 484: {   /* DECIMAL: packed, two digits a byte, the sign in the last nibble */
		char dg[64];
		int nd = 0;
		if (n < 1 || n > 32) return -1;
		for (uint32_t i = 0; i < n; i++) {
			dg[nd++] = (char)('0' + (s[i] >> 4) % 10);
			if (i + 1 < n) dg[nd++] = (char)('0' + (s[i] & 15) % 10);
		}
		return decimal(o, dg, nd, (s[n - 1] & 15) == 0xB || (s[n - 1] & 15) == 0xD, c->scale < nd ? c->scale : nd);
	}
	case 488: {   /* NUMERIC: zoned, a digit a byte, the sign in the last zone */
		char dg[64];
		if (n < 1 || n > 63) return -1;
		for (uint32_t i = 0; i < n; i++) dg[i] = (char)('0' + (s[i] & 15) % 10);
		return decimal(o, dg, (int)n, (s[n - 1] >> 4) == 0xB || (s[n - 1] >> 4) == 0xD, c->scale < n ? c->scale : (int)n);
	}
	case 996: return n == 8 || n == 16 ? decfloat(o, s, (int)n) : -1;
	case 2436: return n >= 1 ? str_add(o, s[0] == 0xF0 ? "FALSE" : "TRUE", s[0] == 0xF0 ? 5 : 4) : -1;
	case 960: case 964: case 968: case 2452: return str_add(o, "(LOB locator)", 13);
	}
	return str_addf(o, "(type %u) ", c->type) || text(o, 65535, s, n, 0);
}

/* ---- replies */

typedef struct { const uint8_t *p; uint32_t n; } Cp;
/* the first parameter cp of a database reply (its template is 20 bytes) */
static Cp find(const uint8_t *r, size_t n, unsigned cp, int nth)
{
	for (size_t o = 40; o + 6 <= n;) {
		uint32_t ll = (uint32_t)net_be(r + o, 4);
		if (ll < 6 || ll > n - o) break;
		if (net_be(r + o + 4, 2) == cp && !nth--) return (Cp){ r + o + 6, ll - 6 };
		o += ll;
	}
	return (Cp){ NULL, 0 };
}

/* the reply's SQLSTATE and SQLCODE (its last SQLCA) and message, as
   "SQLSTATE SQLCODE: text"; an error between NET_ERR marks, with its
   statement's place */
static int message(Db2 *d, const uint8_t *r, size_t n, int err)
{
	char state[16] = "";
	long code = 0;
	Cp ca = {0};
	for (int i = 0; (ca = find(r, n, 0x3807, i)).p; i++)
		if (ca.n >= 136) {
			Str s = {0};
			code = (long)(int32_t)net_be(ca.p + 12, 4);
			if (!text(&s, d->ccsid, ca.p + 131, 5, 1) && s.n < sizeof state) memcpy(state, s.s, s.n), state[s.n] = 0;
			str_free(&s);
		}
	/* our own cancel: the host server ends the statement with 57011 -904
	   (measured on 7.5), others with 57014 */
	if (d->quiet && (!strcmp(state, "57014") || (!strcmp(state, "57011") && code == -904))) return 0;
	Cp t = find(r, n, 0x3802, 0);
	Str *o = &d->out;
	if ((err && str_add(o, NET_ERR, 1)) || str_addf(o, "%s %ld: ", state, code)) return -1;
	if (t.p && t.n >= 4) {
		uint32_t k = (uint32_t)net_be(t.p + 2, 2);
		if (k > t.n - 4) k = t.n - 4;
		if (text(o, (unsigned)net_be(t.p, 2), t.p + 4, k, 1)) return -1;
	} else if (str_addf(o, "class %u, return code %ld", (unsigned)net_be(r + 34, 2), (long)(int32_t)net_be(r + 36, 4))) return -1;
	return (err && (net_at(o, d->sql.s, d->from, d->sql.n) || str_add(o, NET_ERR, 1))) || str_add(o, "\n", 1);   /* its statement's start: the server names no place of its own that we know */
}

/* the server attributes (0x3804): the job's CCSID, the job, the level */
static int server(Db2 *d, Db2Link *l, const uint8_t *r, size_t n)
{
	Cp a = find(r, n, 0x3804, 0);
	if (!a.p || a.n < 2 + 116) return dead(d, "no server attributes in the reply");
	const uint8_t *s = a.p + 2;
	if (l != &d->m) return 0;
	d->ccsid = (uint16_t)net_be(s + 19, 2);
	memcpy(d->job, s + 88, 26);
	Str v = {0};
	int r2 = text(&v, d->ccsid, s + 50, 10, 1);   /* VxRxMx and the functional level */
	if (!r2 && v.n == 10 && v.s[0] == 'V') {
		char lv[5] = {v.s[6], v.s[7], v.s[8], v.s[9], 0};
		snprintf(d->ver, sizeof d->ver, "%c.%c", v.s[1], v.s[3]);
		d->level = atoi(lv);
	}
	str_free(&v);
	if (net_be(s + 10, 2) != 0) return dead(d, "the server did not take SQL naming");
	uint32_t k = (uint32_t)net_be(s + 114, 2);
	if (*d->schema) {   /* the default schema it took is ours: unqualified names go nowhere else */
		Str t = {0};
		int same = k <= a.n - 2 - 116 && !text(&t, d->ccsid, s + 116, k, 1) && t.n == strlen(d->schema) && !memcmp(t.s, d->schema, t.n);
		str_free(&t);
		if (!same) return dead(d, "the server did not take the default schema");
	}
	return 0;
}

/* the columns of a prepared SELECT (the super-extended format, 0x3812) */
static int format(Db2 *d, Cp f)
{
	free(d->col), d->col = NULL, d->ncol = 0;
	if (f.n < 16) return dead(d, "bad data format");
	uint32_t nc = (uint32_t)net_be(f.p + 4, 4), row = 0;
	if (nc > (f.n - 16) / 48 || !(d->col = calloc(nc ? nc : 1, sizeof *d->col))) return dead(d, "bad data format");
	Str *o = &d->out;
	for (uint32_t i = 0; i < nc; i++) {
		const uint8_t *c = f.p + 16 + 48 * i;
		Db2Col *k = &d->col[i];
		*k = (Db2Col){ (uint16_t)net_be(c + 2, 2), (uint16_t)net_be(c + 8, 2), (uint16_t)net_be(c + 10, 2), (uint16_t)net_be(c + 12, 2), (uint32_t)net_be(c + 4, 4) };
		if (k->len > MAXREPLY || (row += k->len) > MAXREPLY) return dead(d, "bad data format");
		/* the name: in the variable part, item 0x3840 */
		uint64_t at = 16 + 48ull * i + net_be(c + 32, 4), end = at + net_be(c + 36, 4);
		if (!d->quiet && str_add(o, i ? "\t" : NET_HEAD, 1)) return -1;
		while (end <= f.n && at + 8 <= end) {
			uint32_t ll = (uint32_t)net_be(f.p + at, 4);
			if (ll < 8 || at + ll > end) break;
			unsigned cc = (unsigned)net_be(f.p + at + 6, 2);   /* 65535: the job's CCSID (measured) */
			if (net_be(f.p + at + 4, 2) == 0x3840 && !d->quiet && text(o, cc == 65535 || !cc ? d->ccsid : cc, f.p + at + 8, ll - 8, 0)) return -1;
			at += ll;
		}
	}
	d->ncol = (int)nc;
	d->block = row ? 32768 / row : 32767;
	if (d->block < 1) d->block = 1;
	if (d->block > 32767) d->block = 32767;
	d->sets++;
	return d->quiet ? 0 : str_add(o, "\n", 1);
}

/* a block of rows (0x380E): indicators for every row first, then the rows */
static int rows(Db2 *d, const uint8_t *r, size_t n)
{
	Cp b = find(r, n, 0x380E, 0);
	if (!b.p) return 0;
	if (!b.n) return 0;   /* the end of data after a full block: an empty parameter (measured) */
	if (b.n < 20) return dead(d, "bad row data: a short header");
	uint64_t nr = net_be(b.p + 4, 4), nc = net_be(b.p + 8, 2), ind = net_be(b.p + 10, 2), size = net_be(b.p + 16, 4), need = 0;
	if (!nr) return 0;   /* an end of data after a warning: no columns (measured) */
	for (int i = 0; i < d->ncol; i++) need += d->col[i].len;
	/* a row has bytes, so no more rows than the reply has bytes (fuzz_sql_db2: four billion empty rows);
	   size first, so the products stay under 2^64 (its rows-wrap) */
	if ((int)nc != d->ncol || !nc || !size || size > b.n || (ind != 0 && ind != 2) || size < need || 20 + nr * nc * ind + nr * size > b.n) {
		char why[160];
		snprintf(why, sizeof why, "bad row data: %llu rows of %llu columns (%d described), %llu bytes a row (%llu described), %u bytes",
			(unsigned long long)nr, (unsigned long long)nc, d->ncol, (unsigned long long)size, (unsigned long long)need, (unsigned)b.n);
		return dead(d, why);
	}
	const uint8_t *data = b.p + 20 + nr * nc * ind;
	Str *o = &d->out;
	for (uint64_t i = 0; i < nr; i++) {
		const uint8_t *row = data + i * size;
		for (uint64_t c = 0; c < nc && !d->quiet; c++) {
			int null = ind && (int16_t)net_be(b.p + 20 + ind * (i * nc + c), 2) < 0;   /* -1 NULL, -2 a mapping error */
			if (str_add(o, c ? "\t" : NET_ROW, 1) || (null ? str_add(o, NET_NULL, 5) : value(o, &d->col[c], row))) return -1;
			row += d->col[c].len;
		}
		d->rows++;
		if (!d->quiet && str_add(o, "\n", 1)) return -1;
	}
	return 0;
}

/* ---- statements */

#define ANY(i, ...) sql_any(s, n, i, (const char *const[]){ __VA_ARGS__, NULL })

/* the next statement of d->sql: [*a, *e), and d->next after it; 0 when
   none is left.  A ; ends one outside strings, delimited names, comments
   and what BEGIN, IF, CASE, LOOP, REPEAT and a loop's DO open, up to its
   END: an IF outside BEGIN ... END goes out whole, for the server to
   refuse, or the statements after its first would run whatever its test.
   Those words are names too (SELECT BEGIN FROM T), so they open where a
   statement starts only: first, after ; THEN ELSE and what opens, and in a
   routine's header or a handler's declaration (HEAD), whose one statement
   starts anywhere outside parentheses, up to a word that starts a plain
   one.  A loop's header (LOOP) ends at its DO. */
static int split(Db2 *d, size_t *a, size_t *e)
{
	enum { NONE, HEAD, LOOP };
	const char *s = d->sql.s;
	size_t n = d->sql.n, i = sql_skip(s, n, d->next, 1), j, k, prev;
	int depth = 0, cases = 0, par = 0, start = 1, head = NONE, label = 0;
	while (i < n && s[i] == ';') i = sql_skip(s, n, i + 1, 1);   /* an empty statement ends nothing */
	*a = prev = i;
	if (ANY(i, "CREATE", "ALTER")) {
		for (j = sql_past(s, n, i, 1); ANY(j, "OR", "REPLACE"); ) j = sql_past(s, n, j, 1);
		if (ANY(j, "PROCEDURE", "FUNCTION", "TRIGGER")) head = HEAD, prev = i, i = j;
	}
	for (; i < n; prev = i, i = k) {
		char c = s[i];
		int was = start, named = label, in = was || (head == HEAD && !par && (sql_part(s[prev]) || strchr(")'\":", s[prev])) && !ANY(prev, "OF", "ON", "AS"));
		j = i + 1, start = label = 0;
		if (c == '\'' || c == '"') {
			while (j < n && !(s[j] == c && !(j + 1 < n && s[j + 1] == c))) j += s[j] == c ? 2 : 1;
			j++, label = was;
		} else while (sql_part(c) && j < n && (sql_part(s[j]) || (isdigit((unsigned char)c) && s[j] == '.'))) j++;
		k = sql_skip(s, n, j, 1);
		if (c == ':') start = named;
		else if (c == '(') par++;
		else if (c == ')') par -= par > 0;
		else if (c == ';') {
			if (!depth) break;
			cases = par = 0, head = NONE, start = 1;
		} else if (sql_part(c) && s[prev] != '.') {
			label = was;
			if ((in && ANY(i, "BEGIN", "IF", "CASE", "LOOP", "REPEAT")) || (head == LOOP && !par && sql_word(s, n, i, "DO")))
				depth++, start = !ANY(i, "IF", "CASE"), head = NONE;
			else if (sql_word(s, n, i, "CASE")) cases++;
			else if (sql_word(s, n, i, "END")) {
				if (cases) cases--;
				else if (depth && (was || sql_word(s, n, k, "REPEAT"))) depth--;   /* UNTIL's test comes before its END */
				if (ANY(k, "IF", "CASE", "FOR", "WHILE", "LOOP", "REPEAT")) k = sql_past(s, n, k, 1);
			} else if (depth && !cases && !par && ANY(i, "THEN", "ELSE", "ATOMIC", "DO")) start = 1;   /* DO: a column's name ended the header */
			else if (in && (sql_word(s, n, i, "WHILE") || (sql_word(s, n, i, "FOR") && (was || (sql_word(s, n, sql_past(s, n, k, 1), "AS")))))) head = LOOP;
			else if (depth && sql_word(s, n, i, "HANDLER")) head = HEAD;
			else if (in && head == HEAD && !ANY(prev, "AFTER", "BEFORE", "OR") && !sql_word(s, n, k, "OPTION") && ANY(i, "ALTER", "CALL", "CREATE", "DELETE", "DROP", "EXECUTE", "FETCH", "INSERT", "MERGE", "OPEN", "RETURN", "SELECT", "SET", "SIGNAL", "TRUNCATE", "UPDATE", "VALUES")) head = NONE;
		}
	}
	*e = i < n ? i : n;
	d->next = i < n ? i + 1 : n;
	return *a < *e;
}

/* the query's end; a cancel's only once its own connection has closed: a
   statement sent before then could be cancelled instead (PgCancel.tla's
   rule; that the host server has cancelled before it answers 0x1818, which
   closes ours, is a hypothesis) */
static int done(Db2 *d)
{
	d->ready = d->kill.net.fd >= 0;
	if (!d->ready) d->state = DB2_READY, d->quiet = 0;
	return 0;
}

/* the next statement, or the query's end */
static int next(Db2 *d)
{
	size_t a, e;
	if (d->state == DB2_CANCEL || !split(d, &a, &e)) return done(d);
	const char *s = d->sql.s + (d->from = a);
	size_t n = e - a;
	int sel = *s == '(' || ANY(0, "SELECT", "VALUES", "WITH");   /* (SELECT ..) UNION .. */
	d->m.step = sel ? S_PREP : S_EXEC;
	Str t = {0};
	Par p = {0};
	d->call = ANY(0, "CALL"), d->left = 0;
	int r = u16be(&t, s, n) || pstr(&p, 0x3831, 1200, t.s, t.n, 1) || p16(&p, 0x3812, sel ? 2 : d->call ? 3 : 1) || (sel && p8(&p, 0x3808, 0));
	str_free(&t);
	if (r) { str_free(&p.b); return -1; }
	/* INSERT, UPDATE, DELETE and MERGE say how many rows */
	d->dml = ANY(0, "INSERT", "UPDATE", "DELETE", "MERGE");
	return request(&d->m, sel ? 0x1803 : 0x1806, RPB, O_DATA | O_SQLCA | O_MSG | (sel ? O_FORMAT : 0), &p) || net_flush(&d->m.net);
}

static int fetch(Db2 *d)
{
	Par p = {0};
	if (p16(&p, 0x380E, 0) || p32(&p, 0x380C, d->block)) { str_free(&p.b); return -1; }
	return request(&d->m, 0x180B, RPB, O_DATA | O_ROWS | O_SQLCA | O_MSG, &p) || net_flush(&d->m.net);
}

/* a CALL's next result set, opened on the statement's cursor and described
   as a prepared SELECT is (JTOpen's JDCursor.openDescribe) */
static int results(Db2 *d)
{
	Par p = {0};
	d->m.step = S_PREP;
	if (p8(&p, 0x3809, 0x80) || p16(&p, 0x380D, 0)) { str_free(&p.b); return -1; }
	return request(&d->m, 0x1804, RPB, O_DATA | O_SQLCA | O_MSG | O_FORMAT, &p) || net_flush(&d->m.net);
}

/* the statement's or result set's end: NET_END; then the next */
static int end(Db2 *d, const char *count)
{
	Str *o = &d->out;
	if (!d->quiet && (str_add(o, NET_END, 2) || (count && str_add(o, count, strlen(count))))) return -1;
	return d->left > 0 ? results(d) : next(d);
}

int db2_query(Db2 *d, const char *sql)
{
	if (d->state != DB2_READY) return -1;
	d->sql.n = d->next = 0;
	if (str_add(&d->sql, sql, strlen(sql) + 1)) return -1;
	d->sql.n--;
	/* a net under split: no statement starts so, so one that does shows a
	   block cut in two, whose rest would run on its own; or a stray END */
	const char *s = d->sql.s;
	for (size_t a, e, n = d->sql.n; split(d, &a, &e); )
		if (ANY(a, "END", "ELSE", "ELSEIF", "UNTIL", "WHEN"))
			return str_addf(&d->out, NET_ERR "Nothing was run: no BEGIN, IF, CASE or loop is open here for this %.*s", (int)strcspn(s + a, " \t\r\n;"), s + a) || net_at(&d->out, s, a, n) || str_addz(&d->out, NET_ERR "\n");
	d->next = 0;
	d->state = DB2_BUSY;
	return next(d);
}

/* one whole reply on the main connection */
static int reply(Db2 *d, Db2Link *l, const uint8_t *r, size_t n)
{
	if (l->step <= S_START) {   /* seed and start-server replies: a 4-byte return code at 20 */
		uint32_t rc = n >= 24 ? (uint32_t)net_be(r + 20, 4) : 0xFFFFFFFF;
		if (rc) {
			char why[200];
			snprintf(why, sizeof why, "%s (return code 0x%08X%s)", l->step == S_SEED ? "the host server refused the connection" : "login refused",
				rc, rc == 0x0003000B || rc == 0x0003000C ? ": wrong password" : rc == 0x00020001 ? ": unknown user" : "");
			if (l != &d->m) return net_close(&l->net), 0;
			return dead(d, why);
		}
		if (l->step == S_SEED) return n < 32 ? dead(d, "bad seed reply") : start(d, l, r + 24) ? dead(d, "login failed") : 0;
		if (l == &d->m) d->state = DB2_LOGIN;
		return attrs(d, l) ? dead(d, NULL) : 0;
	}
	if (n < 40) return dead(d, "a reply shorter than its template");
	unsigned cls = (unsigned)net_be(r + 34, 2);
	long rc = (long)(int32_t)net_be(r + 36, 4);
	int err = cls && rc < 0;
	switch (l->step) {
	case S_ATTR:
		if (l != &d->m) {   /* the cancel's own login: now the cancel itself, the job's id in its CCSID */
			Par p = {0};
			l->step = S_KILL;
			if (pstr(&p, 0x3826, d->ccsid, d->job, 26, 0)) { str_free(&p.b); return -1; }
			return request(l, 0x1818, 0, O_DATA, &p) || net_flush(&l->net);
		}
		if (err) {
			Cp t = find(r, n, 0x3802, 0);
			char why[256] = "the server refused the SQL attributes";
			if (t.p && t.n >= 4) {
				Str s = {0};
				if (!text(&s, (unsigned)net_be(t.p, 2), t.p + 4, t.n - 4, 1)) snprintf(why, sizeof why, "%.*s", (int)s.n, s.s);
				str_free(&s);
			}
			return dead(d, why);
		}
		if (server(d, l, r, n)) return -1;
		{   /* the statement's RPB, kept for the connection: no reply */
			Par p = {0};
			if (pstr(&p, 0x3806, 37, "\xE2\xE3\xD4\xE3\xF0\xF0\xF0\xF1", 8, 0) || pstr(&p, 0x380B, 37, "\xC3\xD9\xE2\xD9\xF0\xF0\xF0\xF1", 8, 0)
				|| request(l, 0x1D00, RPB, 0, &p) || net_flush(&l->net)) { str_free(&p.b); return dead(d, NULL); }   /* STMT0001, CRSR0001 */
		}
		l->step = S_IDLE;
		d->state = DB2_READY;
		return 0;
	case S_KILL: net_close(&l->net); return 0;
	case S_PREP: {
		Cp f = find(r, n, 0x3812, 0);
		if (err || !f.p) return d->left = 0, (err && message(d, r, n, 1)) || end(d, NULL);
		if (cls && message(d, r, n, 0)) return -1;
		if (format(d, f)) return -1;
		l->step = S_FETCH;
		if (d->left) return fetch(d);   /* open already */
		Par p = {0};
		if (p8(&p, 0x3809, 0x80) || p32(&p, 0x380C, d->block) || p16(&p, 0x380D, 0)) { str_free(&p.b); return -1; }
		return request(l, 0x180E, RPB, O_DATA | O_ROWS | O_SQLCA | O_MSG, &p) || net_flush(&l->net);
	}
	case S_FETCH: {
		if (rows(d, r, n)) return -1;
		int eod = (cls == 1 && rc == 100) || (cls == 2 && (rc == 700 || rc == 701));
		if (err && message(d, r, n, 1)) return -1;
		if (!eod && !err && cls && message(d, r, n, 0)) return -1;
		if (!eod && !err && d->state != DB2_CANCEL) return fetch(d);
		d->left = d->state == DB2_CANCEL ? 0 : d->left - (d->left > 0);
		if (!(cls == 2 && rc == 700)) {   /* the server closes it itself at the end (close on EOF) */
			Par p = {0};
			if (p8(&p, 0x3810, d->left ? 0xF2 : 0xF0)   /* F2: the CALL's other result sets stay (JDCursor.REUSE_RESULT_SET) */
				 || request(l, 0x180A, RPB, 0, &p)) { str_free(&p.b); return -1; }
		}
		return end(d, NULL);
	}
	case S_EXEC: {
		if (err) return message(d, r, n, 1) || end(d, NULL);
		char cnt[48] = "";
		Cp ca = find(r, n, 0x3807, 0);
		if (d->call && ca.p && ca.n >= 104) d->left = (long)(int32_t)net_be(ca.p + 100, 4);   /* SQLERRD(2) */
		if (cls && !(d->left > 0 && rc == 466) && message(d, r, n, 0)) return -1;   /* 466: "n result sets", which the sets show */
		if (d->left > 0 && d->state != DB2_CANCEL) return results(d);
		d->left = 0;
		if (d->dml && ca.p && ca.n >= 108) {
			long k = (long)(int32_t)net_be(ca.p + 104, 4);   /* SQLERRD(3) */
			snprintf(cnt, sizeof cnt, "(%ld row%s affected)\n", k, k == 1 ? "" : "s");
		}
		return end(d, *cnt ? cnt : NULL);
	}
	}
	return 0;
}

/* every whole reply in l->in */
int db2_parse(Db2 *d, Db2Link *l)
{
	while (l->in.n - l->at >= 20) {
		uint32_t len = (uint32_t)net_be((uint8_t *)l->in.s + l->at, 4);
		if (len < 20 || len > MAXREPLY) return dead(d, "bad reply length");
		if (l->in.n - l->at < len) break;
		if (reply(d, l, (uint8_t *)l->in.s + l->at, len)) return dead(d, NULL);
		if (l->net.fd < 0) return 0;   /* the cancel's connection, done */
		l->at += len;
	}
	if (l->at == l->in.n) l->in.n = l->at = 0;
	else if (l->at > 65536) memmove(l->in.s, l->in.s + l->at, l->in.n - l->at), l->in.n -= l->at, l->at = 0;
	return 0;
}

static int open_link(Db2 *d, Db2Link *l)
{
	str_free(&l->in);   /* the last cancel's */
	*l = (Db2Link){ .net.fd = -1 };
	if (net_open(&l->net, d->host, d->port, d->trust)) return -1;
	return net_shake(&l->net, NULL, 0, &l->net.snd) < 0 ? -1 : 0;   /* the ClientHello, sent once connected */
}

int db2_open(Db2 *d, const char *host, int port, const char *user, const char *pass, const char *schema, int trust)
{
	*d = (Db2){ .state = DB2_TLS, .port = port ? port : 9471, .trust = trust, .m.net.fd = -1, .kill.net.fd = -1 };
	if (!user || !pass) return dead(d, "Db2 for i needs a user and a password");
	size_t un = strlen(user), sn = schema ? strlen(schema) : 0;
	if (!un || un > 10 || strlen(pass) >= sizeof d->pass || sn >= sizeof d->schema || strlen(host) >= sizeof d->host) return dead(d, "user, password, schema or host name too long");
	for (size_t i = 0; i < un; i++) d->user[i] = (char)toupper((unsigned char)user[i]);
	for (size_t i = 0; i < sn; i++) d->schema[i] = (char)toupper((unsigned char)schema[i]);
	if (sn == 1 && *schema == '-') *d->schema = 0;   /* the connections file's "-": the user's own */
	uint8_t e[128];
	if (ebcdic(d->user, e, strlen(d->user)) || (*d->schema && ebcdic(d->schema, e, strlen(d->schema)))) return dead(d, "the user and schema must be plain names");
	strcpy(d->pass, pass), strcpy(d->host, host);
	if (open_link(d, &d->m)) return d->state = DB2_DEAD, -1;
	return 0;
}

/* the host server has no cancel key: a second connection logs in as the
   same user and cancels the job by its id (0x1818) */
int db2_cancel(Db2 *d)
{
	if (d->state != DB2_BUSY) return 0;
	d->state = DB2_CANCEL, d->quiet = 1;
	if (d->level < 5) return 0;   /* no cancel before functional level 5: the next reply stops it */
	if (open_link(d, &d->kill)) { net_close(&d->kill.net); return 0; }
	return 0;
}

/* the main link's only: the cancel's link is watched on its own (its
   bytes wait for its connect, and the main socket, always writable, would
   wake the loop until then) */
int db2_pending(const Db2 *d) { return d->m.net.snd.n > 0; }

/* a link's bytes: the TLS handshake, then replies */
static int io(Db2 *d, Db2Link *l)
{
	if (net_read(&l->net, &l->in)) {
		if (l != &d->m) { net_close(&l->net); return 0; }
		return dead(d, NULL);
	}
	if (!l->net.tls) {
		int r = net_shake(&l->net, l->in.s, l->in.n, &l->net.snd);
		l->in.n = 0;
		if (r < 0) {
			if (l != &d->m) { net_close(&l->net); return 0; }
			return dead(d, NULL);
		}
		if (!r) return net_flush(&l->net);
		l->net.tls = 1;
		if (l == &d->m) d->state = DB2_SEED;
		return seed(l) ? dead(d, NULL) : 0;
	}
	return db2_parse(d, l);
}

int db2_io(Db2 *d, int readable)
{
	if (net_flush(&d->m.net)) return dead(d, NULL);
	if (d->kill.net.fd >= 0) {
		if (net_flush(&d->kill.net)) net_close(&d->kill.net);
		else if (!d->kill.net.snd.n && io(d, &d->kill)) return -1;
		if (d->ready) done(d);
	}
	if (!readable) return 0;
	return io(d, &d->m) ? -1 : net_flush(&d->m.net) ? dead(d, NULL) : 0;
}

void db2_close(Db2 *d)
{
	if (d->m.net.fd >= 0 && d->m.net.tls && d->state != DB2_DEAD) {   /* end job: 40 bytes, no reply */
		char b[40] = {0, 0, 0, 40, 0, 0, (char)(SERVER >> 8), (char)SERVER & 0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 20, 0x1F, (char)0xFF};
		if (!net_send(&d->m.net, b, 40)) net_flush(&d->m.net);
	}
	net_close(&d->m.net), net_close(&d->kill.net);
	str_free(&d->m.in), str_free(&d->kill.in), str_free(&d->out), str_free(&d->sql);
	free(d->col);
	OPENSSL_cleanse(d->pass, sizeof d->pass);
	*d = (Db2){ .m.net.fd = -1, .kill.net.fd = -1 };
}
