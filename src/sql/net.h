/* One non-blocking connection for the event loop, shared by the SQL
   clients: the socket, TLS on OpenSSL memory buffers (so the socket and
   the loop stay ours), the bytes waiting to be sent. */
#ifndef SQL_NET_H
#define SQL_NET_H
#include <stddef.h>
#include "str.h"

typedef struct ssl_st SSL;
typedef struct {
	int fd, tls;   /* tls: every byte goes through TLS (the handshake is done) */
	SSL *ssl;
	Str snd;       /* bytes for the socket */
	char err[256];
	char name[256];   /* the host's DNS name (FreeTDS's tds_get_spn), for net_sspi */
#ifdef _WIN32
	/* fd is the socket's WSAEventSelect event, which the loop waits on (loop.h) */
	unsigned long long sock;
	int up;   /* 1: the connect is done; 2: the server's close came too */
	struct Sspi *sspi;
#endif
} Net;

/* Starts a non-blocking connect.  The server's certificate is checked
   against the system's CAs and the host name unless trust (sqlcmd -C,
   psql sslmode=require; for PostgreSQL trust also takes a server without
   TLS in plain text, as sslmode=prefer: pg.c). */
int  net_open(Net *c, const char *host, int port, int trust);
/* host\\inst's TCP port from the SQL Browser at host:port (1434), waiting
   up to BROWSE_MS for its answer (a firewall drops the datagram unanswered;
   a host without a Browser refuses it at once on Linux, but takes the whole
   wait under Wine); -1 with the reason in err */
enum { BROWSE_MS = 1000 };
int  net_browse(const char *host, int port, const char *inst, char *err, size_t n);
/* 0 if host resolves, else -1 with its reason in err (as net_open's) */
int  net_known(const char *host, char *err, size_t n);
/* Sealed once tls.  The caller flushes once the message is queued, as
   libuv's uv_write tries at once: Winsock signals a connected socket
   writable only after a send would block. */
int  net_send(Net *c, const void *s, size_t n);
/* handshake bytes in, ours to out: 1 done (send out, then set tls), 0 more, -1 failed */
int  net_shake(Net *c, const char *in, size_t n, Str *out);
int  net_flush(Net *c);                           /* -1: the connection is gone */
/* What has arrived, opened; -1: gone.  On Windows every wake of fd reads
   (the read resets the event), whatever woke it. */
int  net_read(Net *c, Str *in);
void net_close(Net *c);
/* The Windows login (SSPI Negotiate, as SSMS's): the token for the
   server's token in (n 0: the first, for service principal spn, which the
   later calls keep) into out; 1 done, 0 more, -1 failed (and off Windows). */
int  net_sspi(Net *c, const char *spn, const char *in, size_t n, Str *out);

/* Text of a value, one value per cell and one row per line: code point u
   (< 0x110000) or n bytes of UTF-8, with tab, newline, CR and backslash
   escaped as \t \n \r \\ (net_cp: unless raw, a message's text). */
int  net_cp(Str *b, unsigned u, int raw);
int  net_esc(Str *b, const char *s, size_t n);
/* n bytes of UTF-16 (big-endian if be: Db2's; else little-endian: TDS's)
   as net_cp's text; a lone surrogate is U+FFFD */
int  net_u16(Str *b, const unsigned char *s, size_t n, int be, int raw);
/* n bytes as capital hex; a double (single: a float's value) as the
   shortest text that reads back the same */
int  net_hex(Str *b, const unsigned char *s, size_t n);
int  net_dbl(Str *b, double v, int single);
/* Big-endian integers on the wire (PostgreSQL's and Db2's): the n-byte
   value at s, and v as n bytes at b's end */
unsigned long long net_be(const unsigned char *s, int n);
int  net_put(Str *b, unsigned long long v, int n);
/* An error's place, byte i of the run's text s[0, n), as its 1-based
   character: " (at character 12)", as Postgres's (Enter goes there) */
int  net_at(Str *b, const char *s, size_t i, size_t n);
/* The layout's marks in a client's text (sql.c lays the results out by
   them): bytes UTF-8 never holds, and the text is UTF-8 (net_cp, and
   net_esc of the server's UTF-8, which Postgres checks on input).  A
   result set's names start with NET_HEAD, a row with NET_ROW; a NULL is
   NET_NULL, the same "NULL" with its mark; an error is between two
   NET_ERR; a statement's end is NET_END on a line of its own (it ends the
   set before it).  net_plain drops them all, NET_END with its line, in
   place, and returns the length. */
#define NET_END "\xFB\n"
#define NET_ERR "\xFC"
#define NET_HEAD "\xFE"
#define NET_ROW "\xFF"
#define NET_NULL "\xFD" "NULL"
size_t net_plain(char *s, size_t n);
/* net_esc undone in place, on n bytes of s: the new length */
size_t net_unesc(char *s, size_t n);
#endif
