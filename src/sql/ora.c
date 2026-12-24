/* Oracle Net (TNS) and TTC: no public specification, so the working
   reference was python-oracledb's thin mode (Oracle's own, UPL-1.0 or
   Apache-2.0), read but not copied; every layout here was then checked
   against Oracle 18c, 21c and 23ai (src/sql/README.md).  A reply's
   messages carry no length, so a message cut short is read again when more
   of it is in (tds.c's way).  One call with a reply is outstanding at a
   time; o->step says which. */
#include "ora.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "run.h"
#include "date.h"
#include "uni.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

/* what a reply answers */
enum { S_PROTOCOL, S_TYPES, S_CHALLENGE, S_LOGIN, S_SETUP, S_DESCRIBE, S_ROWS, S_EXEC };
/* whose query: Davy's; or ours after it, whose rows are messages: a block's DBMS_OUTPUT, a CREATE's errors */
enum { MINE, OUTPUT, ERRORS };
/* packets */
enum { P_CONNECT = 1, P_ACCEPT, P_REFUSE = 4, P_REDIRECT, P_DATA, P_RESEND = 11, P_MARKER, P_CONTROL = 14 };
/* markers */
enum { M_BREAK = 1, M_RESET };
/* a column's type; one we ask for as a LONG or LONG RAW the server
   converts (CLOB, VECTOR; BLOB), any other comes as it is; the odd ones
   (JSON, objects) we ask for as text (odd) */
enum { T_VARCHAR = 1, T_NUMBER = 2, T_LONG = 8, T_ROWID = 11, T_DATE = 12, T_RAW = 23, T_LONGRAW = 24, T_FLOAT = 100, T_DOUBLE, T_CURSOR = 102,
	T_OBJECT = 109, T_CLOB = 112, T_BLOB, T_BFILE, T_JSON = 119, T_VECTOR = 127, T_TS = 180, T_TSTZ, T_YM, T_DS, T_UROWID = 208, T_TSLTZ = 231 };

enum { UTF8 = 873, SDU = 65535, FIELD = 8 /* 12.2 */, ROWS = 1000, MAXCOL = 4096, MAXLONG = 0x7fffffff };

static int dead(Ora *o, const char *why)
{
	if (why) snprintf(o->net.err, sizeof o->net.err, "%s", why);
	o->state = ORA_DEAD;
	return -1;
}

/* ---- requests */

/* an integer: its bytes' count, then as few as hold it (1, 2, 4) */
static int num(Str *b, uint32_t v)
{
	int n = !v ? 0 : v < 256 ? 1 : v < 65536 ? 2 : 4;
	return net_put(b, (unsigned)n, 1) || (n && net_put(b, v, n));
}
static int nums(Str *b, const uint32_t *v, int n)
{
	for (int i = 0; i < n; i++)
		if (num(b, v[i])) return -1;
	return 0;
}
/* bytes after their length: one byte, or 254 and pieces up to an empty one */
static int bytes(Str *b, const char *s, size_t n)
{
	if (n <= 252) return net_put(b, n, 1) || str_add(b, s, n);
	if (net_put(b, 254, 1)) return -1;
	for (size_t k; n; s += k, n -= k)
		if (num(b, (uint32_t)(k = n < 32767 ? n : 32767)) || str_add(b, s, k)) return -1;
	return num(b, 0);
}
static int pair(Str *b, const char *k, const char *v, uint32_t flags)
{
	size_t n = strlen(k), m = strlen(v);
	return num(b, (uint32_t)n) || bytes(b, k, n) || num(b, (uint32_t)m) || (m && bytes(b, v, m)) || num(b, flags);
}

/* b as packets of one kind, no larger than the server takes; b is freed */
static int packets(Ora *o, int kind, Str *b, int bad)
{
	Str p = {0};
	size_t head = kind == P_DATA ? 10 : 8, max = (o->sdu ? o->sdu : 8192) - head, at = 0;
	do {
		size_t k = b->n - at < max ? b->n - at : max;
		bad = bad || net_put(&p, o->sdu ? head + k : (head + k) << 16, 4) || net_put(&p, (unsigned)kind << 24, 4)
			|| (kind == P_DATA && net_put(&p, 0, 2)) || str_add(&p, b->s + at, k);
		at += k;
	} while (!bad && at < b->n);
	bad = bad || net_send(&o->net, p.s, p.n) || net_flush(&o->net);
	str_free(&p), str_free(b);
	return bad ? dead(o, NULL) : 0;
}
static int marker(Ora *o, int m)
{
	Str b = {0};
	return packets(o, P_MARKER, &b, net_put(&b, 0x010000u | (unsigned)m, 3));
}

/* a call's header (kind 3), or a piggyback's (17), which goes before one */
static int call(Ora *o, Str *b, int kind, int fn)
{
	if (!++o->seq) o->seq = 1;
	return net_put(b, (unsigned)kind << 16 | (unsigned)fn << 8 | o->seq, 3);
}

/* the connect descriptor: the service only, as the socket is at the address already */
static int hello(Ora *o)
{
	Str d = {0}, b = {0};
	int bad = str_addf(&d, "(DESCRIPTION=(CONNECT_DATA=(SERVICE_NAME=%s)(CID=(PROGRAM=homeros)(HOST=homeros)(USER=homeros))))", o->service);
	/* protocol 318 (318 at least 300), no attention (OOB); SDU and TDU; the
	   descriptor at 74; native encryption off (0x84, twice); the SDU again,
	   where it has 4 bytes */
	bad = bad || net_put(&b, 318, 2) || net_put(&b, 300, 2) || net_put(&b, 1, 2) || net_put(&b, SDU, 2) || net_put(&b, SDU, 2)
		|| net_put(&b, 0x4F98, 2) || net_put(&b, 0, 2) || net_put(&b, 1, 2) || net_put(&b, d.n, 2) || net_put(&b, 74, 2) || net_put(&b, 0, 4)
		|| net_put(&b, 0x8484, 2) || net_put(&b, 0, 8) || net_put(&b, 0, 8) || net_put(&b, 0, 8) || net_put(&b, SDU, 4) || net_put(&b, SDU, 4)
		|| net_put(&b, 0, 8) || str_add(&b, d.s, d.n);
	str_free(&d);
	o->state = ORA_ACCEPT;
	return packets(o, P_CONNECT, &b, bad);
}

static int protocol(Ora *o)
{
	Str b = {0};
	o->step = S_PROTOCOL;
	return packets(o, P_DATA, &b, str_add(&b, "\1\6\0homeros", 11));   /* version 6, its end, our name and its 0 */
}

/* our capabilities, and the types as we send and take them */
static int types(Ora *o)
{
	/* index, value: python-oracledb's capabilities.pyx names them; less
	   what needs more than this client reads (pipelining, sessionless
	   transactions, the end-of-response mark, vectors) */
	static const uint8_t caps[][2] = { {0, 6}, {4, 0xEA}, {7, FIELD}, {8, 1}, {9, 1}, {15, 0x29}, {16, 0x90}, {17, 3}, {18, 7}, {19, 3}, {21, 1},
		{23, 0xCF}, {26, 4}, {27, 1}, {31, 0x10}, {34, 12}, {37, 0xB0}, {39, 8}, {42, 5} };
	uint8_t c[43] = {0}, r[7] = {2, 0, 0, 0, 0, 0, 4};   /* the run-time ones: 8.1 and later, strings of 32K */
	for (size_t i = 0; i < sizeof caps / sizeof *caps; i++) c[caps[i][0]] = caps[i][1];
	c[7] = (uint8_t)o->field;
	Str b = {0};
	int bad = str_add(&b, "\2\x69\3\x69\3\3", 6) || bytes(&b, (char *)c, sizeof c) || bytes(&b, (char *)r, sizeof r);   /* AL32UTF8 (873) twice; multi-byte, lengths converted */
	/* every type as itself in the universal form (1), but NUMBER, DATE and signed bytes as they are (10) */
	for (unsigned i = 1; i <= 670 && !bad; i++) bad = net_put(&b, i, 2) || net_put(&b, i, 2) || net_put(&b, i == 2 || i == 12 || i == 27 ? 10 : 1, 2) || net_put(&b, 0, 2);
	o->step = S_TYPES;
	return packets(o, P_DATA, &b, bad || net_put(&b, 0, 2));
}

/* ---- login: a challenge for the user, then the password under a key
   both sides make from its verifier (O5LOGON): 12c's PBKDF2 one, or 11g's */

static int aes(uint8_t *out, const uint8_t *key, int kn, const uint8_t *in, int n, int enc)
{
	static const uint8_t iv[16];
	EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
	int k = 0, r = c && EVP_CipherInit_ex(c, kn == 32 ? EVP_aes_256_cbc() : EVP_aes_192_cbc(), NULL, key, iv, enc)
		&& EVP_CIPHER_CTX_set_padding(c, 0) && EVP_CipherUpdate(c, out, &k, in, n) && k == n;
	EVP_CIPHER_CTX_free(c);
	return r ? 0 : -1;
}
/* the bytes of the hex s into o, -1 unless they are 1 to max */
static int unhex(uint8_t *o, int max, const char *s)
{
	long n = 0;
	uint8_t *b = OPENSSL_hexstr2buf(s, &n);
	if (n > max || n < 1) n = -1;
	else memcpy(o, b, (size_t)n);
	OPENSSL_free(b);
	return b ? (int)n : -1;
}

/* the user's half of a login call: fn 118 asks for the challenge, 115 answers it with np pairs */
static int user(Ora *o, Str *b, int fn, uint32_t np)
{
	size_t n = strlen(o->user);
	uint32_t mode = 1 | (fn == 115 ? 0x100 : 0) | (strcasecmp(o->user, "sys") ? 0 : 0x20);   /* SYS logs in as SYSDBA only */
	return call(o, b, 3, fn) || net_put(b, 1, 1) || num(b, (uint32_t)n) || num(b, mode) || net_put(b, 1, 1) || num(b, np) || net_put(b, 0x0101, 2) || bytes(b, o->user, n);
}
static int challenge(Ora *o)
{
	Str b = {0};
	o->step = S_CHALLENGE;
	return packets(o, P_DATA, &b, user(o, &b, 118, 5) || pair(&b, "AUTH_TERMINAL", "homeros", 0) || pair(&b, "AUTH_PROGRAM_NM", "homeros", 0)
		|| pair(&b, "AUTH_MACHINE", "homeros", 0) || pair(&b, "AUTH_PID", "1", 0) || pair(&b, "AUTH_SID", "homeros", 0));
}

static int login(Ora *o)
{
	uint8_t salt[64 + 22], h[64], pk[64 + 64], a[48], z[48], enc[48], csk[32], x[96], y[96];
	char xs[97], sp[161], pw[640], t[129];
	size_t pn = strlen(o->pass);
	int new = o->vtype == 0x4815, kn = new ? 32 : 24, sn, n;
	if (!new && o->vtype != 0xB152 && o->vtype != 0x1B25) return dead(o, "the server keeps this user's password in a form older than 11g's: set the password again");
	if ((sn = unhex(salt, 64, o->vfr)) < 0 || ((n = unhex(enc, 48, o->sess)) != 32 && n != 48)) return dead(o, "a bad login challenge");
	/* the counts are the server's: a hostile one does not hold the editor (pg.c's limit) */
	if (new && (o->vgen < 1 || o->vgen > 100000)) return dead(o, "a bad login challenge: PBKDF2 rounds");
	if (new) {
		memcpy(salt + sn, "AUTH_PBKDF2_SPEEDY_KEY", 22);
		if (!PKCS5_PBKDF2_HMAC(o->pass, (int)pn, salt, sn + 22, (int)o->vgen, EVP_sha512(), 64, pk)) return dead(o, "PBKDF2");
		memcpy(pk + 64, salt, (size_t)sn), SHA512(pk, 64 + (size_t)sn, h);
	} else {
		uint8_t t[256 + 64];
		memcpy(t, o->pass, pn), memcpy(t + pn, salt, (size_t)sn), SHA1(t, pn + (size_t)sn, h), OPENSSL_cleanse(t, sizeof t);
		memset(h + 20, 0, 4);
	}
	if (aes(a, h, kn, enc, n, 0) || RAND_bytes(z, n) != 1 || aes(enc, h, kn, z, n, 1)) return dead(o, "the login's session key");
	OPENSSL_buf2hexstr_ex(xs, sizeof xs, NULL, enc, n, 0);
	if (n == 48) {   /* 11g's: MD5 of the two halves, xored */
		for (int i = 0; i < 24; i++) x[i] = a[16 + i] ^ z[16 + i];
		if (!EVP_Digest(x, 16, y, NULL, EVP_md5(), NULL) || !EVP_Digest(x + 16, 8, y + 16, NULL, EVP_md5(), NULL)) return dead(o, "MD5");
		memcpy(o->key, y, (size_t)kn);
	} else {
		xs[64] = 0;
		memcpy(x, z, (size_t)kn), memcpy(x + kn, a, (size_t)kn);
		OPENSSL_buf2hexstr_ex(t, sizeof t, NULL, x, 2 * kn, 0);
		if ((sn = unhex(csk, sizeof csk, o->csk)) < 0 || o->sder < 1 || o->sder > 100000
			|| !PKCS5_PBKDF2_HMAC(t, 4 * kn, csk, sn, (int)o->sder, EVP_sha512(), kn, o->key)) return dead(o, "a bad login challenge: the session key's salt");
	}
	/* the password after 16 random bytes, padded as PKCS 7 */
	uint8_t pin[16 + 256 + 16], pout[sizeof pin];
	int m = 16 + (int)pn, pad = 16 - m % 16;
	memcpy(pin + 16, o->pass, pn), memset(pin + m, pad, (size_t)pad);
	int bad = RAND_bytes(pin, 16) != 1 || aes(pout, o->key, kn, pin, m + pad, 1);
	OPENSSL_buf2hexstr_ex(pw, sizeof pw, NULL, pout, m + pad, 0);
	if (new) bad = bad || RAND_bytes(x, 16) != 1, memcpy(x + 16, pk, 64), bad = bad || aes(y, o->key, kn, x, 80, 1), OPENSSL_buf2hexstr_ex(sp, sizeof sp, NULL, y, 80, 0);
	Str b = {0};
	bad = bad || user(o, &b, 115, new ? 6 : 5) || pair(&b, "AUTH_SESSKEY", xs, 1) || (new && pair(&b, "AUTH_PBKDF2_SPEEDY_KEY", sp, 0)) || pair(&b, "AUTH_PASSWORD", pw, 0)
		|| pair(&b, "SESSION_CLIENT_CHARSET", "873", 0) || pair(&b, "SESSION_CLIENT_DRIVER_NAME", "homeros", 0) || pair(&b, "SESSION_CLIENT_VERSION", "318767104", 0);
	OPENSSL_cleanse(pin, sizeof pin), OPENSSL_cleanse(o->pass, sizeof o->pass), OPENSSL_cleanse(h, sizeof h), OPENSSL_cleanse(pk, sizeof pk);
	o->step = S_LOGIN;
	return packets(o, P_DATA, &b, bad);
}

/* a key and value of the login's replies */
static int info(Ora *o, const Str *k, const Str *v, uint32_t flags)
{
	const char *s = v->s ? v->s : "";
#define IS(name) (k->s && !strcmp(k->s, name))
	if (IS("AUTH_VFR_DATA")) snprintf(o->vfr, sizeof o->vfr, "%s", s), o->vtype = flags;
	else if (IS("AUTH_SESSKEY")) snprintf(o->sess, sizeof o->sess, "%s", s);
	else if (IS("AUTH_PBKDF2_CSK_SALT")) snprintf(o->csk, sizeof o->csk, "%s", s);
	else if (IS("AUTH_PBKDF2_VGEN_COUNT")) o->vgen = strtol(s, NULL, 10);
	else if (IS("AUTH_PBKDF2_SDER_COUNT")) o->sder = strtol(s, NULL, 10);
	else if (IS("AUTH_VERSION_NO")) {
		unsigned long n = strtoul(s, NULL, 10);   /* 18c and later: 8 bits each; before, the second has 4 */
		snprintf(o->ver, sizeof o->ver, "%lu.%lu", n >> 24 & 255, (n >> 24 & 255) < 18 ? n >> 20 & 15 : n >> 16 & 255);
	} else if (IS("AUTH_SVR_RESPONSE")) {   /* the server's proof: it has the key too */
		uint8_t e[96], d[96];
		int n = unhex(e, sizeof e, s);
		if (n < 32 || n % 16 || aes(d, o->key, o->vtype == 0x4815 ? 32 : 24, e, n, 0) || memcmp(d + 16, "SERVER_TO_CLIENT", 16)) return dead(o, "the server's proof is wrong");
		o->proved = 1;
	}
#undef IS
	return 0;
}

/* ---- statements */

/* the statement s executed: a query (o->query) is only described; then,
   s NULL, each of its columns is asked for as text, with the first rows;
   anything else runs */
static int execute(Ora *o, int step, const char *s, size_t n)
{
	Str b = {0};
	int bad = 0, def = !s;
	uint32_t runs = def ? ROWS : o->query ? 0 : 1;
	if (o->cursor && !def) bad = call(o, &b, 17, 105) || net_put(&b, 1, 1) || num(&b, 1) || num(&b, o->cursor), o->cursor = 0;
	o->step = step;
	/* the options (define, fetch; or parse, execute; and not PL/SQL), the
	   cursor, the statement's length; then a 0 for each pointer and count
	   that has nothing: python-oracledb's execute.pyx names them */
	bad = bad || call(o, &b, 3, 94) || num(&b, (def ? 0x50u : 0x21u) | (o->plsql ? 0 : 0x8000)) || num(&b, o->cursor) || net_put(&b, !def, 1) || num(&b, (uint32_t)n)
		|| net_put(&b, 1, 1) || num(&b, 13) || net_put(&b, 0, 3) || num(&b, runs) || num(&b, MAXLONG) || net_put(&b, 0, 7) || net_put(&b, def, 1) || num(&b, def ? (uint32_t)o->ncol : 0)
		|| net_put(&b, 0, 2) || net_put(&b, 1, 1) || net_put(&b, 0, 8) || (o->field >= 8 && net_put(&b, 0, 5)) || (!def && bytes(&b, s, n))
		|| nums(&b, (uint32_t[]){ !def, runs, 0, 0, 0, 0, 0, (uint32_t)o->query, 0, 0, 0, 0, 0 }, 13);
	for (int i = 0; def && i < o->ncol && !bad; i++) {   /* type, indicators, precision, scale; its size; elements, flags, no object type; the character set and its form */
		int t = o->col[i].type;
		t = t == T_LONG || t == T_LONGRAW ? t : T_VARCHAR;
		bad = net_put(&b, (unsigned)t << 24 | 0x010000, 4) || num(&b, t == T_VARCHAR ? 32767 : MAXLONG) || net_put(&b, 0, 4)
			|| num(&b, t == T_LONGRAW ? 0 : UTF8) || net_put(&b, t != T_LONGRAW, 1) || net_put(&b, 0, 1) || (o->field >= 8 && net_put(&b, 0, 1));
	}
	return packets(o, P_DATA, &b, bad);
}
static int fetch(Ora *o)
{
	Str b = {0};
	o->step = S_ROWS;
	return packets(o, P_DATA, &b, call(o, &b, 3, 5) || num(&b, o->cursor) || num(&b, ROWS));
}

/* ---- replies */

/* a message being read: past its end so far it is short, and read again
   once more has come; bad: no message of ours */
typedef struct { const uint8_t *s; size_t n, i; int stop; } Rd;   /* stop: 1 short, 2 bad */
static const uint8_t *raw(Rd *r, size_t n)
{
	if (!r->stop && r->n - r->i < n) r->stop = 1;
	if (r->stop) return NULL;
	r->i += n;
	return r->s + r->i - n;
}
static unsigned byte(Rd *r) { const uint8_t *p = raw(r, 1); return p ? *p : 0; }
/* num's integer, at most 8 bytes; negative with the count's high bit */
static long long integer(Rd *r)
{
	unsigned n = byte(r), k = n & 0x7F;
	if (k > 8) r->stop = r->stop ? r->stop : 2;
	const uint8_t *p = raw(r, k);
	unsigned long long v = p ? net_be(p, (int)k) : 0;
	return (long long)(n & 0x80 ? 0 - v : v);
}
static void skip(Rd *r, int n) { while (n-- > 0) integer(r); }

/* bytes() read, into o (NULL: skipped); 0 for none (a NULL), 1 else, -1 out of memory */
static int data(Rd *r, Str *o)
{
	unsigned n = byte(r);
	if (!n || n == 255) return 0;
	for (size_t k = n;; ) {
		if (n == 254 && !(k = (size_t)integer(r))) return 1;
		const uint8_t *p = k > MAXLONG ? (r->stop = 2, NULL) : raw(r, k);
		if (!p) return 1;
		if (o && str_add(o, (const char *)p, k)) return -1;
		if (n != 254) return 1;
	}
}
/* bytes() after its length as an integer, 0 for none */
static int text(Rd *r, Str *o) { return integer(r) ? data(r, o) : 0; }

static void pairs(Rd *r, long long n)   /* the session's state as it changes: skipped */
{
	for (; n > 0 && !r->stop; n--) text(r, NULL), text(r, NULL), integer(r);
}

/* what the server says unasked (python-oracledb's _process_server_side_piggyback) */
static void aside(Rd *r)
{
	long long n;
	switch (byte(r)) {
	case 1: case 3: break;
	case 2: integer(r), data(r, NULL); break;
	case 4:
		integer(r), byte(r);
		if ((n = integer(r))) byte(r), pairs(r, n);
		skip(r, 3);
		break;
	case 5: integer(r), byte(r), n = integer(r), byte(r), pairs(r, n), integer(r); break;
	case 7: text(r, NULL); break;
	case 8: integer(r), byte(r), skip(r, 2), byte(r), text(r, NULL); break;
	case 9: integer(r), byte(r); break;
	case 10: integer(r), byte(r), skip(r, 3); break;
	default: r->stop = r->stop ? r->stop : 2;
	}
}

/* text from the server into b; from a database that holds bytes its
   character set lacks it is not UTF-8: the marks' bytes (net.h) become
   U+FFFD.  A message's (raw) keeps its lines. */
static int utf8(Str *b, const uint8_t *s, size_t n, int raw)
{
	for (size_t i = 0, j; i < n; i = j + 1) {
		for (j = i; j < n && s[j] < 0xF8; j++) {}
		if ((raw ? str_add : net_esc)(b, (const char *)s + i, j - i) || (j < n && str_add(b, "\xEF\xBF\xBD", 3))) return -1;
	}
	return 0;
}

/* Oracle's NUMBER: an exponent of 100, then digits of 100, each plus one,
   or, of a negative one, from 101 and with a 102 to end it */
static int number(Str *b, const uint8_t *s, size_t n)
{
	int neg = !(s[0] & 0x80), p = ((neg ? ~s[0] : s[0]) & 0x7F) * 2 - 128, a = 0, k = 0;   /* the point stands after digit p */
	char d[2 * 22 + 1];
	if (n > 1 && neg && s[n - 1] == 102) n--;
	for (size_t i = 1; i < n && i < 22; i++) {
		unsigned v = (unsigned)(neg ? 101 - s[i] : s[i] - 1) % 100;
		d[k++] = (char)('0' + v / 10), d[k++] = (char)('0' + v % 10);
	}
	while (k && d[k - 1] == '0') k--;
	if (k && d[0] == '0') a = 1, p--;
	if (a == k) return str_addz(b, !neg ? "0" : "-1E+126");   /* no digits: 0, or the least there is */
	if (neg && str_add(b, "-", 1)) return -1;
	d[k] = 0;
	k -= a;
	if (p > 40 || p < -40) return str_addf(b, "%c%s%sE%+d", d[a], k > 1 ? "." : "", d + a + 1, p - 1);
	if (p <= 0) return str_addf(b, "0.%.*s%s", -p, "0000000000000000000000000000000000000000", d + a);
	return k <= p ? str_addf(b, "%s%.*s", d + a, p - k, "0000000000000000000000000000000000000000") : str_addf(b, "%.*s.%s", p, d + a, d + a + p);
}

/* a date or timestamp: century and year plus 100, month, day, time plus 1,
   nanoseconds; one WITH TIME ZONE is in UTC, its offset after it plus 20
   hours and 60 minutes, or a region's number, which we have no names for:
   that one is shown in UTC */
static int date(Str *b, const uint8_t *s, size_t n, int scale)
{
	int zone = n >= 13, off = zone && !(s[11] & 0x80) ? (s[11] - 20) * 60 + s[12] - 60 : 0;
	int y = (s[0] - 100) * 100 + s[1] - 100, m = s[2], d = s[3], t = (s[4] - 1) * 60 + s[5] - 1 + off;
	if (off) date_civil(date_days(y, m, d) + date_fdiv(t, 1440), &y, &m, &d), y = y ? y : off < 0 ? -1 : 1, t = (t + 2880) % 1440;   /* Oracle has no year 0 */
	int bad = str_addf(b, "%s%04d-%02d-%02d %02d:%02d:%02d", y < 0 ? "-" : "", abs(y), m, d, t / 60, t % 60, s[6] - 1);
	if (scale) bad = bad || str_addf(b, ".%09lu", (unsigned long)(n >= 11 ? net_be(s + 7, 4) : 0)) || (b->n -= (size_t)(9 - scale), 0);
	return bad || (zone && str_addf(b, " %c%02d:%02d", off < 0 ? '-' : '+', abs(off) / 60, abs(off) % 60)) ? -1 : 0;
}

/* a ROWID as Oracle writes it: 64 digits; a UROWID of an index-organized
   table: a * and base64 */
static int rowid(Str *b, const uint8_t *s, size_t n)
{
	static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	if (s[0] == 1 && n >= 13) {
		static const uint8_t part[4][3] = { {1, 4, 6}, {5, 2, 3}, {7, 4, 6}, {11, 2, 3} };   /* object, file, block, row: at, bytes, digits */
		int bad = 0;
		for (int i = 0; i < 4; i++)
			for (int k = part[i][2]; k-- > 0 && !bad;) bad = str_add(b, digits + (net_be(s + part[i][0], part[i][1]) >> 6 * k & 63), 1);
		return bad;
	}
	if (str_add(b, "*", 1)) return -1;
	unsigned v = 0, bits = 0;
	for (size_t i = 1; i < n || bits; i++) {
		if (i < n) v = v << 8 | s[i], bits += 8;
		else v <<= 6 - bits, bits = 6;
		for (; bits >= 6; bits -= 6)
			if (str_add(b, digits + (v >> (bits - 6) & 63), 1)) return -1;
	}
	return 0;
}

/* a column's value s[0, n) as text */
static int cell(Str *b, const OraCol *c, const uint8_t *s, size_t n, int raw)
{
	static const uint8_t least[] = { [T_NUMBER] = 1, [T_DATE] = 7, [T_FLOAT] = 4, [T_DOUBLE] = 8, [T_TS] = 7, [T_TSTZ] = 7, [T_TSLTZ] = 7, [T_YM] = 5, [T_DS] = 11, [T_UROWID] = 1 };
	uint8_t w[8] = {0};
	if (c->type < sizeof least && n < least[c->type]) return str_add(b, "?", 1);
	switch (c->type) {
	case T_NUMBER: return number(b, s, n);
	case T_DATE: case T_TS: case T_TSTZ: case T_TSLTZ: return date(b, s, n, c->scale);
	case T_FLOAT: case T_DOUBLE: {   /* IEEE's bits, turned so that they sort as bytes */
		int k = c->type == T_FLOAT ? 4 : 8;
		for (int i = 0; i < k; i++) w[i] = (uint8_t)(s[0] & 0x80 ? s[i] : ~s[i]);
		w[0] ^= s[0] & 0x80;
		uint64_t v = net_be(w, k);
		uint32_t u = (uint32_t)v;
		float f;
		double d;
		memcpy(&f, &u, 4), memcpy(&d, &v, 8);
		return net_dbl(b, k == 4 ? f : d, k == 4);
	}
	case T_YM: case T_DS: {   /* each part plus its middle; all have the one sign */
		long a = (long)net_be(s, 4) - 0x80000000L, h = s[4] - 60, m = 0, e = 0, f = 0;
		if (c->type == T_DS) m = s[5] - 60, e = s[6] - 60, f = (long)net_be(s + 7, 4) - 0x80000000L;
		char g = a < 0 || h < 0 || m < 0 || e < 0 || f < 0 ? '-' : '+';
		if (c->type == T_YM) return str_addf(b, "%c%02ld-%02ld", g, labs(a), labs(h));
		if (str_addf(b, "%c%02ld %02ld:%02ld:%02ld.%09ld", g, labs(a), labs(h), labs(m), labs(e), labs(f))) return -1;
		return b->n -= (size_t)(9 - c->scale + !c->scale), 0;
	}
	case T_ROWID: case T_UROWID: return rowid(b, s, n);
	case T_RAW: case T_LONGRAW: return net_hex(b, s, n);
	}
	return c->wide ? net_u16(b, s, n, 1, raw) : utf8(b, s, n, raw);
}

/* a query's columns, their names into t */
static int describe(Ora *o, Rd *r, Str *t)
{
	data(r, NULL), integer(r);
	long long n = integer(r);
	if (r->stop) return 0;
	if (n < 1 || n > MAXCOL) return dead(o, "bad column count");
	free(o->col), free(o->end), free(o->was), o->nsent = 0;   /* the bits were for the columns before */
	o->col = calloc((size_t)n, sizeof *o->col), o->end = calloc((size_t)n, sizeof *o->end), o->was = calloc((size_t)n, sizeof *o->was);
	if (!o->col || !o->end || !o->was) return dead(o, "out of memory");
	byte(r);
	for (int i = 0; i < n && !r->stop; i++) {
		OraCol *c = o->col + i;
		o->cell.n = 0;
		c->type = (uint8_t)byte(r), raw(r, 2), c->scale = (uint8_t)byte(r);
		if (!integer(r) && c->type != T_LONG && c->type != T_LONGRAW && c->type != T_UROWID) c->type = 0;   /* no size: a NULL literal, never sent */
		if (c->scale > 9) c->scale = 0;
		skip(r, 2), text(r, NULL), skip(r, 1), c->wide = integer(r) == 2000, byte(r), skip(r, o->field >= 8 ? 2 : 1), raw(r, 2);
		int bad = text(r, &o->cell) < 0 || str_add(t, i ? "\t" : NET_HEAD, 1) || utf8(t, (uint8_t *)o->cell.s, o->cell.n, 0);
		o->cell.n = 0;
		text(r, NULL), bad = bad || text(r, &o->cell) < 0, skip(r, 1);   /* an object's type */
		if (integer(r) & 0x800) c->type = T_JSON;   /* a BLOB to a client that asks for 12.2 */
		if (bad) return -1;
		if (c->type == T_OBJECT) c->wide = o->cell.n == 7 && !memcmp(o->cell.s, "XMLTYPE", 7);
		if (c->type == T_JSON || c->type == T_OBJECT || c->type == T_BFILE || c->type == T_CURSOR) o->odd = 1;
		if (c->type == T_CLOB || c->type == T_VECTOR) c->type = T_LONG;
		if (c->type == T_BLOB) c->type = T_LONGRAW;
		if (c->type == T_LONG) c->wide = 0;
	}
	text(r, NULL), skip(r, 4), text(r, NULL);
	o->ncol = (int)n;
	return str_add(t, "\n", 1);
}

/* column c's value read into o->cell (skip: not kept); 0 for a NULL, -1 out of memory */
static int value(Ora *o, Rd *r, const OraCol *c, int dry)
{
	Str *b = dry ? NULL : &o->cell;
	int k;
	o->cell.n = 0;
	switch (c->type) {
	case 0: return 0;
	case T_ROWID: {   /* its parts, as a UROWID holds them */
		if ((k = (int)byte(r)) == 0 || k == 255) return 0;
		unsigned long long a = (unsigned long long)integer(r), f = (unsigned long long)integer(r);
		byte(r);
		unsigned long long h = (unsigned long long)integer(r), l = (unsigned long long)integer(r);
		return b && (net_put(b, 1, 1) || net_put(b, a, 4) || net_put(b, f, 2) || net_put(b, h, 4) || net_put(b, l, 2)) ? -1 : 1;
	}
	case T_UROWID: return data(r, NULL) ? data(r, b) : 0;   /* its length first */
	case T_LONG: case T_LONGRAW: k = data(r, b), skip(r, 2); return k;   /* an indicator and return code: a NULL's for an empty LOB too */
	}
	return data(r, b);
}

/* a row into o->row, its cells' ends in o->end; a cell equal to the last
   row's may be left out (o->sent) */
static int row(Ora *o, Rd *r, int dry)
{
	o->row.n = 0;
	if (!o->last.s) o->nsent = 0;   /* the first row has none before it */
	if (str_add(&o->row, "", 0)) return -1;
	for (int i = 0; i < o->ncol && !r->stop; i++) {
		if (o->nsent && !(o->sent[i / 8] >> i % 8 & 1)) {
			size_t a = i ? o->was[i - 1] : 0;
			if (!dry && str_add(&o->row, o->last.s + a, o->was[i] - a)) return -1;
		} else {
			int k = value(o, r, o->col + i, dry);
			if (k < 0 || (!dry && !r->stop && (k ? cell(&o->row, o->col + i, (uint8_t *)o->cell.s, o->cell.n, o->own) : o->own ? 0 : str_add(&o->row, NET_NULL, 5)))) return -1;
		}
		o->end[i] = o->row.n;
	}
	return 0;
}

/* byte i of the run's text as an error's place, its 1-based character */
static int place(Ora *o, size_t i)
{
	long c = 1;
	for (size_t p = 0; p < i && p < o->sql.n; p += uni_len((unsigned char *)o->sql.s, o->sql.n, p)) c++;
	return str_addf(&o->out, " (at character %ld)", c);
}

/* the row read: the grid's; or ours: lines printed, a compilation error at
   its line and column of the source, which starts at the CREATE's kind */
static int keep(Ora *o)
{
	Str *t = &o->out;
	int bad = 0;
	if (o->own == OUTPUT) bad = o->row.n && str_add(t, o->row.s, o->row.n);
	else if (o->own == ERRORS) {
		size_t p = o->src;
		char *e;
		long l = strtol(o->row.s, &e, 10), c = strtol(e, NULL, 10);
		for (long k = 1; k < l && p < o->stop; p++) k += o->sql.s[p] == '\n';
		bad = str_add(t, NET_ERR, 1) || str_add(t, o->row.s + o->end[0], o->row.n - o->end[0]) || (l > 0 && c > 0 && place(o, p + (size_t)c - 1)) || str_add(t, NET_ERR "\n", 2);
	} else if (!o->quiet) {
		for (int i = 0; i < o->ncol && !bad; i++) {
			size_t a = i ? o->end[i - 1] : 0;
			bad = str_add(t, i ? "\t" : NET_ROW, 1) || str_add(t, o->row.s + a, o->end[i] - a);
		}
		bad = bad || str_add(t, "\n", 1);
	}
	o->rows += !o->own;
	Str s = o->row;
	size_t *e = o->end;
	o->row = o->last, o->last = s, o->end = o->was, o->was = e, o->nsent = 0;
	return bad ? -1 : 0;
}

/* ---- the run: its text is cut as SQL*Plus cuts it, at a ; outside
   strings and comments, or, for a PL/SQL block, whose own statements end
   so, at a line of only a / */

static const char *const kinds[] = { "PROCEDURE", "FUNCTION", "PACKAGE", "TRIGGER", "TYPE", "LIBRARY" };
enum { NKIND = sizeof kinds / sizeof *kinds };
static int kind(const char *s, size_t n, size_t i)   /* the one at i, NKIND none */
{
	int k = 0;
	while (k < NKIND && !sql_word(s, n, i, kinds[k])) k++;
	return k;
}
static int any(const char *s, size_t n, size_t i, const char *const *w)   /* one of w at i */
{
	while (*w && !sql_word(s, n, i, *w)) w++;
	return *w != NULL;
}
static size_t past(const char *s, size_t n, size_t i)   /* the word after the one at i */
{
	while (i < n && (isalnum((unsigned char)s[i]) || s[i] == '_')) i++;
	return sql_skip(s, n, i);
}

/* the next statement of o->sql: [*a, o->stop), o->next after it; 0 when none is left */
static int split(Ora *o, size_t *a)
{
	const char *s = o->sql.s;
	size_t n = o->sql.n, i = sql_skip(s, n, o->next), w;
	while (i < n && (s[i] == ';' || s[i] == '/')) i = sql_skip(s, n, i + 1);   /* a / after a ; runs nothing again */
	*a = i, o->src = 0, w = past(s, n, i);
	int block = any(s, n, i, (const char *const[]){ "BEGIN", "DECLARE", NULL }) || (sql_word(s, n, i, "WITH") && kind(s, n, w) < 2);
	if (sql_word(s, n, i, "CREATE")) {
		while (any(s, n, w, (const char *const[]){ "OR", "REPLACE", "EDITIONABLE", "NONEDITIONABLE", NULL })) w = past(s, n, w);
		if (kind(s, n, w) < NKIND) block = 1, o->src = w;
	}
	for (; i < n; i++) {
		char c = s[i];
		size_t l = i, m;
		if (c == '\'' && i > *a && (s[i - 1] | 32) == 'q' && i + 1 < n
			&& (i - 1 == *a || !isalnum((unsigned char)s[i - 2]) || ((s[i - 2] | 32) == 'n' && (i - 2 == *a || !isalnum((unsigned char)s[i - 3]))))) {   /* q'[it's]', nq'[..]' */
			char d = s[i + 1], z = d == '[' ? ']' : d == '(' ? ')' : d == '{' ? '}' : d == '<' ? '>' : d;
			for (i += 2; i < n && !(s[i] == z && i + 1 < n && s[i + 1] == '\''); i++) {}
			i++;
		} else if (c == '\'' || c == '"') {
			for (i++; i < n && s[i] != c; i++) {}
		} else if (c == ';' && !block) break;
		else if (c == '/' || c == '-') {
			for (m = i + 1; m < n && strchr(" \t\r", s[m]); m++) {}
			while (l && strchr(" \t", s[l - 1])) l--;
			if (c == '/' && (!l || s[l - 1] == '\n') && (m == n || s[m] == '\n')) break;
			if ((m = sql_skip(s, n, i)) > i) i = m - 1;
		}
	}
	size_t e = i < n ? i : n;
	o->next = i < n ? i + 1 : n;
	while (e > *a && isspace((unsigned char)s[e - 1])) e--;
	o->stop = e;
	return *a < e;
}

/* the next statement, or the run's end */
static int next(Ora *o)
{
	o->own = MINE, o->odd = 0;
	if (o->state == ORA_CANCEL || !split(o, &o->from)) { o->state = ORA_READY, o->quiet = 0; return 0; }
	const char *s = o->sql.s + o->from;
	size_t n = o->stop - o->from;
	o->query = *s == '(' || any(s, n, 0, (const char *const[]){ "SELECT", "WITH", NULL });
	o->plsql = any(s, n, 0, (const char *const[]){ "BEGIN", "DECLARE", "CALL", NULL });
	o->dml = any(s, n, 0, (const char *const[]){ "INSERT", "UPDATE", "DELETE", "MERGE", NULL });
	return execute(o, o->query ? S_DESCRIBE : S_EXEC, s, n);
}

/* our query after Davy's statement */
static int ours(Ora *o, int own, const char *s)
{
	o->own = own, o->odd = 0, o->query = 1, o->plsql = 0;
	return execute(o, S_DESCRIBE, s, strlen(s));
}

/* Davy's query again, its columns that have no text of their own as the
   server writes them: JSON; an XMLTYPE; an object as XML */
static int odd(Ora *o)
{
	Str q = {0};
	int bad = str_addz(&q, "WITH q(c0");
	o->odd = 2;
	for (int i = 1; i < o->ncol && !bad; i++) bad = str_addf(&q, ", c%d", i);
	bad = bad || str_addz(&q, ") AS (") || str_add(&q, o->sql.s + o->from, o->stop - o->from) || str_addz(&q, "\n) SELECT ");
	for (int i = 0; i < o->ncol && !bad; i++) {
		const OraCol *c = o->col + i;
		const char *f = c->type == T_JSON ? "JSON_SERIALIZE(c%d RETURNING CLOB)" : c->type == T_BFILE ? "NVL2(c%d, 'BFILE', NULL)" : c->type != T_OBJECT ? "c%d"
			: c->wide ? "XMLSERIALIZE(CONTENT c%d AS CLOB)" : "CASE WHEN c%d IS NOT NULL THEN XMLSERIALIZE(CONTENT XMLELEMENT(\"object\", c%d) AS CLOB) END";
		bad = str_add(&q, ", ", i ? 2 : 0) || str_addf(&q, f, i, i);
	}
	bad = bad || str_addz(&q, " FROM q") ? -1 : execute(o, S_DESCRIBE, q.s, q.n);
	str_free(&q);
	return bad;
}

/* the compilation errors of the CREATE just run: by its name as written,
   "quoted" or in capitals, in the session's schema unless one is named */
static int errors(Ora *o)
{
	const char *s = o->sql.s;
	size_t n = o->stop, i = past(s, n, o->src);
	int body = sql_word(s, n, i, "BODY"), bad = 0, np = 0;
	if (body) i = past(s, n, i);
	if (sql_word(s, n, i, "IF")) i = past(s, n, past(s, n, past(s, n, i)));   /* IF NOT EXISTS */
	Str q = {0}, p[2] = {0};
	for (;; np = 1, i++) {
		size_t quo = i < n && s[i] == '"';
		for (i += quo; i < n && !bad && (quo ? s[i] != '"' : s[i] < 0 || isalnum((unsigned char)s[i]) || strchr("_$#", s[i])); i++) {
			char c = quo ? s[i] : (char)toupper((unsigned char)s[i]);
			bad = str_add(&p[np], &c, 1) || (c == '\'' && str_add(&p[np], &c, 1));
		}
		i += quo;
		if (np || i >= n || s[i] != '.') break;
	}
	bad = bad || str_add(&p[np], "", 1) || (np && str_add(&p[0], "", 1))
		|| str_addf(&q, "SELECT line || ' ' || position, text FROM all_errors WHERE type = '%s%s' AND name = '%s' AND owner = %s%s%s AND attribute = 'ERROR' ORDER BY sequence",
			kinds[kind(s, n, o->src)], body ? " BODY" : "", p[np].s, np ? "'" : "", np ? p[0].s : "SYS_CONTEXT('USERENV', 'CURRENT_SCHEMA')", np ? "'" : "");
	if (sql_word(s, n, o->src, "TRIGGER")) {   /* its lines count from its body */
		for (size_t w; i < n && !any(s, n, i, (const char *const[]){ "DECLARE", "BEGIN", "COMPOUND", NULL }); i = w > i ? w : i + 1) w = past(s, n, i);
		o->src = i;
	}
	int r = bad ? -1 : ours(o, ERRORS, q.s);
	str_free(&q), str_free(&p[0]), str_free(&p[1]);
	return r;
}

/* a call's reply is whole: what follows it */
static int ended(Ora *o)
{
	static const char setup[] = "BEGIN DBMS_OUTPUT.ENABLE(NULL); END;";
	static const char lines[] = "WITH FUNCTION f RETURN CLOB IS l VARCHAR2(32767); s INTEGER; c CLOB; BEGIN LOOP DBMS_OUTPUT.GET_LINE(l, s);"
		" EXIT WHEN s <> 0; c := c || l || CHR(10); END LOOP; RETURN c; END; SELECT f FROM dual";
	int failed = o->failed, more = o->more, warned = o->warned, on = o->state == ORA_BUSY;
	o->failed = o->more = o->warned = 0;
	if (o->state < ORA_READY && failed) return -1;
	if (o->broke) return 0;   /* the break's own answer comes after this one */
	switch (o->step) {
	case S_PROTOCOL: return types(o);
	case S_TYPES: return challenge(o);
	case S_CHALLENGE: return login(o);
	case S_LOGIN:
		if (!o->proved) return dead(o, "the server gave no proof of its key");
		o->query = 0, o->plsql = 1;
		return execute(o, S_SETUP, setup, sizeof setup - 1);
	case S_SETUP: o->state = ORA_READY; return 0;
	case S_DESCRIBE:
		if (on && !failed) return o->odd == 1 ? odd(o) : execute(o, S_ROWS, NULL, 0);
		break;
	case S_ROWS: if (on && !failed && more) return fetch(o); break;
	}
	if (o->own) return next(o);
	if (!o->quiet && (str_add(&o->out, NET_END, 2) || (o->dml && !failed && str_addf(&o->out, "(%llu row%s affected)\n", (unsigned long long)o->count, o->count == 1 ? "" : "s")))) return -1;
	if (on && warned && str_addz(&o->out, NET_ERR "Warning: compiled with errors" NET_ERR "\n")) return -1;
	if (on && warned && o->src) return errors(o);
	return on && o->plsql ? ours(o, OUTPUT, lines) : next(o);
}

/* the end of a call: its status and error */
static int error(Ora *o, Rd *r, Str *t)
{
	uint32_t status = (uint32_t)integer(r);
	skip(r, 5);
	uint32_t cursor = (uint32_t)integer(r);
	long long at = integer(r);
	raw(r, 5);
	int warned = (byte(r) & 0x20) != 0;
	skip(r, 2), byte(r), skip(r, 3), raw(r, 2), skip(r, 2), text(r, NULL);
	long long batch = integer(r) | integer(r) | integer(r), code = integer(r);   /* a batch's errors: we send none */
	uint64_t count = (uint64_t)integer(r);
	if (o->late) skip(r, 2);
	if (code && data(r, t) < 0) return -1;
	if (batch && !r->stop) r->stop = 2;
	if (r->stop) return 0;
	o->status = status, o->count = count, o->warned = warned, o->failed = code && code != 1403, o->more = !code;   /* 1403, no data found: the rows' end */
	if (cursor) o->cursor = cursor;
	while (t->n && isspace((unsigned char)t->s[t->n - 1])) t->s[--t->n] = 0;
	if (o->failed && !t->n && str_addf(t, "ORA-%05lld", code)) return -1;
	if (o->failed && o->state < ORA_READY) snprintf(o->net.err, sizeof o->net.err, "%s", t->s);
	if (!o->failed || o->state < ORA_READY || o->quiet || o->own) return 0;
	size_t l = strcspn(t->s, "\n");   /* its place on its first line */
	return str_add(&o->out, NET_ERR, 1) || utf8(&o->out, (uint8_t *)t->s, l, 1) || (at > 0 && o->odd < 2 && place(o, o->from + (size_t)at))
		|| utf8(&o->out, (uint8_t *)t->s + l, t->n - l, 1) || str_add(&o->out, NET_ERR "\n", 2);
}

/* the login's keys and values, once all are in */
static int infos(Ora *o, Rd *r)
{
	Rd d = *r;
	int bad = 0;
	for (int pass = 0; pass < 2 && !r->stop && !bad; pass++) {
		*r = d;
		for (long long n = integer(r); n > 0 && !r->stop && !bad; n--) {
			Str k = {0}, v = {0};
			bad = text(r, &k) < 0 || text(r, &v) < 0;
			uint32_t f = (uint32_t)integer(r);
			if (!bad && pass) bad = info(o, &k, &v, f);
			str_free(&k), str_free(&v);
		}
	}
	return bad ? -1 : 0;
}

/* which columns the next row has: a bit each in n bytes */
static int columns(Ora *o, Rd *r, size_t n)
{
	if (!n || n * 8 < (size_t)o->ncol) r->stop = 2;
	const uint8_t *p = raw(r, n);
	uint8_t *q = p ? realloc(o->sent, n) : NULL;
	if (q) memcpy(o->sent = q, p, n), o->nsent = n;
	return p && !q;
}

/* one message at o->at: 1 done, 0 short, -1 dead */
static int message(Ora *o)
{
	Rd r = { .s = (uint8_t *)o->msg.s + o->at, .n = o->msg.n - o->at }, d;
	Str t = {0};
	const uint8_t *p;
	int k = (int)byte(&r), bad = 0;
	size_t n;
	switch (k) {
	case 1:   /* the server's protocol: its capabilities, the field version among them */
		raw(&r, 2);
		while (byte(&r)) {}
		if ((p = raw(&r, 5))) raw(&r, 5u * (p[3] | (unsigned)p[4] << 8));
		if ((p = raw(&r, 2))) raw(&r, (size_t)net_be(p, 2));
		bad = data(&r, &t) < 0, data(&r, NULL);
		if (r.stop || bad) break;
		o->late = t.n >= 8 && (uint8_t)t.s[7] >= 14;
		o->field = t.n < 8 ? 0 : (uint8_t)t.s[7] < FIELD ? (uint8_t)t.s[7] : FIELD;
		if (o->field < 7) bad = dead(o, "Oracle Database 12.1 or later is needed");
		break;
	case 2: while ((p = raw(&r, 2)) && net_be(p, 2)) if ((p = raw(&r, 2)) && net_be(p, 2)) raw(&r, 4); break;
	case 4: bad = error(o, &r, &t); break;
	case 6:   /* a row header */
		byte(&r), skip(&r, 4);
		if ((n = (size_t)integer(&r))) byte(&r), bad = columns(o, &r, n);
		text(&r, NULL);
		break;
	case 7:
		if (o->step != S_ROWS || !o->ncol) { r.stop = 2; break; }
		if (o->dry) d = r, bad = row(o, &d, 1), r.stop = d.stop;
		if (!r.stop && !bad) bad = row(o, &r, 0);
		o->dry = r.stop == 1;
		if (!r.stop && !bad) bad = keep(o);
		break;
	case 8:
		if (o->step == S_CHALLENGE || o->step == S_LOGIN) { bad = infos(o, &r); break; }
		for (long long n = integer(&r); n > 0 && !r.stop; n--) integer(&r);
		raw(&r, (size_t)integer(&r)), pairs(&r, integer(&r)), raw(&r, (size_t)integer(&r));
		break;
	case 9: { uint32_t s = (uint32_t)integer(&r); integer(&r); if (!r.stop) o->status = s; break; }
	case 11:   /* a block's binds: none */
		byte(&r);
		if ((integer(&r) | integer(&r)) && !r.stop) r.stop = 2;
		skip(&r, 2), raw(&r, (size_t)integer(&r)), raw(&r, (size_t)integer(&r));
		break;
	case 15: { long long e = integer(&r), n = integer(&r); integer(&r); if (e && n) data(&r, NULL); break; }   /* a warning */
	case 16:
		if (!(bad = describe(o, &r, &t)) && !r.stop && !o->own) bad = o->odd < 2 && !o->quiet && str_add(&o->out, t.s, t.n), o->sets += o->odd < 2;
		break;
	case 21: integer(&r), bad = columns(o, &r, (size_t)(o->ncol + 7) / 8); break;
	case 23: aside(&r); break;
	default: if (!r.stop) r.stop = 2;
	}
	str_free(&t);
	if (r.stop > 1 && !bad) snprintf(o->net.err, sizeof o->net.err, "a reply this client does not know (message %d)", k), bad = 1;
	if (bad) return -1;
	if (r.stop) return 0;
	o->at += r.i;
	return (k == 1 || k == 2 || k == 4 || k == 9) && ended(o) ? -1 : 1;
}

/* one packet: its kind k, its payload s[0, n) */
static int packet(Ora *o, int k, const uint8_t *s, size_t n)
{
	int m;
	switch (k) {
	case P_RESEND: return o->state == ORA_ACCEPT ? hello(o) : dead(o, "an unexpected resend");
	case P_ACCEPT:
		if (o->state != ORA_ACCEPT || n < 28 || net_be(s, 2) < 315) return dead(o, "Oracle Database 12.1 or later is needed");
		if (s[14] & 0x10) return dead(o, "the server insists on Oracle's native encryption, which this client lacks: name its TLS port");
		o->sdu = (uint32_t)net_be(s + 24, 4), o->state = ORA_LOGIN;
		return o->sdu < 512 || o->sdu > 1 << 21 ? dead(o, "a bad packet size") : protocol(o);
	case P_REFUSE: {
		char w[256] = "";
		if (n > 4) snprintf(w, sizeof w, "%.*s", (int)(n - 4 < 255 ? n - 4 : 255), (const char *)s + 4);
		const char *e = strstr(w, "(ERR=");
		long c = e ? strtol(e + 5, NULL, 10) : 0;
		snprintf(w, sizeof w, c == 12514 ? "ORA-%05ld: the listener knows no service %s" : "ORA-%05ld: the listener refused the connection", c, o->service);
		return dead(o, w);
	}
	case P_REDIRECT: return dead(o, "the listener sends its clients to another host: name that one");
	case P_CONTROL: return 0;
	case P_MARKER:   /* a break: what came of the reply is dropped, and all up to the server's reset */
		if (n < 3) return dead(o, "a bad marker");
		if (!o->reset) {
			o->msg.n = o->at = 0, o->nsent = 0, o->dry = 0, o->reset = 1;
			if (marker(o, M_RESET)) return -1;
		}
		if (s[2] == M_RESET) o->reset = 2, o->broke = 0;
		return 0;
	case P_DATA:
		if (n < 2 || (n == 2 && s[1] & 0x40)) return dead(o, "the server ended the session");
		if (o->reset == 1) return 0;
		o->reset = 0;
		if (str_add(&o->msg, (const char *)s + 2, n - 2)) return -1;
		while (o->at < o->msg.n && (m = message(o)))
			if (m < 0) return -1;
		if (o->at == o->msg.n) o->msg.n = o->at = 0;
		else if (o->at > 65536) memmove(o->msg.s, o->msg.s + o->at, o->msg.n - o->at), o->msg.n -= o->at, o->at = 0;
		return 0;
	}
	return dead(o, "a packet of an unknown kind");
}

int ora_parse(Ora *o)
{
	size_t at = 0;
	while (o->in.n - at >= 8) {
		const uint8_t *s = (uint8_t *)o->in.s + at;
		size_t n = (size_t)net_be(s, o->sdu ? 4 : 2);
		if (n < 8 || n > 1 << 21) return dead(o, "a bad packet length");
		if (o->in.n - at < n) break;
		if (packet(o, s[4], s + 8, n - 8)) return dead(o, NULL);
		at += n;
	}
	if (at) memmove(o->in.s, o->in.s + at, o->in.n - at), o->in.n -= at;
	return 0;
}

int ora_query(Ora *o, const char *sql)
{
	if (o->state != ORA_READY) return -1;
	o->sql.n = o->next = 0;
	if (str_add(&o->sql, sql, strlen(sql) + 1)) return -1;
	o->sql.n--;
	o->state = ORA_BUSY;
	return next(o);
}

/* a break marker: the server ends the call with ORA-01013, once its
   markers and ours have met (packet) */
int ora_cancel(Ora *o)
{
	if (o->state != ORA_BUSY) return 0;
	o->state = ORA_CANCEL, o->quiet = o->broke = 1;
	return marker(o, M_BREAK);
}

int ora_pending(const Ora *o) { return o->net.snd.n > 0; }

int ora_open(Ora *o, const char *host, int port, const char *user, const char *pass, const char *service, int trust)
{
	*o = (Ora){ .state = ORA_TLS, .net.fd = -1, .plain = trust && port != 2484 };
	if (!user || !*pass || !*service) return dead(o, "Oracle needs a user, a password and a service");
	if (strlen(user) >= sizeof o->user || strlen(pass) >= sizeof o->pass || strlen(service) >= sizeof o->service || strpbrk(service, "()=")) return dead(o, "user, password or service name too long, or no name");
	strcpy(o->user, user), strcpy(o->pass, pass), strcpy(o->service, service);
	if (net_open(&o->net, host, port, trust)) return dead(o, NULL);
	return o->plain ? hello(o) : net_shake(&o->net, NULL, 0, &o->net.snd) < 0 ? dead(o, NULL) : 0;
}

int ora_io(Ora *o, int readable)
{
	if (net_flush(&o->net)) return dead(o, NULL);
	if (!readable) return 0;
	if (net_read(&o->net, &o->in)) return dead(o, o->state == ORA_TLS ? "the listener closed the connection at our TLS hello: name its TLS port, or trust on its line for a plain one" : NULL);
	if (o->state != ORA_TLS) return ora_parse(o);
	int r = net_shake(&o->net, o->in.s, o->in.n, &o->net.snd);
	o->in.n = 0;
	if (r < 0 || (!r && net_flush(&o->net))) return dead(o, NULL);
	if (!r) return 0;
	o->net.tls = 1;
	return hello(o);
}

void ora_close(Ora *o)
{
	Str b = {0};
	if (o->net.fd >= 0 && o->state == ORA_READY) packets(o, P_DATA, &b, call(o, &b, 3, 9));   /* log off: its reply is not read */
	net_close(&o->net);
	str_free(&o->in), str_free(&o->msg), str_free(&o->out), str_free(&o->sql), str_free(&o->row), str_free(&o->last), str_free(&o->cell);
	free(o->col), free(o->end), free(o->was), free(o->sent);
	OPENSSL_cleanse(o, sizeof *o);
	o->net.fd = -1;
}
