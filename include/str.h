/* A growable NUL-terminated string (str.c): git's and lsp's one copy.
   Thread 0's, agreed. */
#ifndef STR_H
#define STR_H
#include <stddef.h>
#include <stdint.h>

typedef struct { char *s; size_t n, cap; } Str;
/* 0, or -1 when out of memory (s unchanged) */
int  str_add(Str *s, const char *p, size_t n);
int  str_addz(Str *s, const char *p);
int  str_addf(Str *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* p percent-encoded for a URL's path or a query's value: all but / : and
   RFC 3986's unreserved characters */
int  str_addurl(Str *s, const char *p);
void str_free(Str *s);
/* FNV-1a, 32 bits, over p[0, n) from h (STR_HASH0 to start): the one
   hash, for the journal's sums, the grid's cluster store and the rows a
   scroll compares.  Not against an attacker. */
#define STR_HASH0 2166136261u
uint32_t str_hash(uint32_t h, const void *p, size_t n);
/* one step of it: the value v (a byte, or a whole field where bytes would
   cost a multiply each, as the rows a scroll compares) mixed into h */
#define STR_HASH_STEP(h, v) (((h) ^ (uint32_t)(v)) * 16777619u)
/* A long text's sum, 32 bytes at a time (the crash journal's, the undo
   file's): str_hash takes a multiply a byte, each waiting for the one before,
   two thirds of the first edit's time in a 100 MB file.  XXH64's round in its
   four lanes h (xxHash, Yann Collet), 0 to start; any change in one word shows
   in its lane.  Each piece of a text but the last is a multiple of 32 bytes
   long: a rest counts as filled up with zeros, so the lengths are summed or
   checked too.  It tells a changed or torn file from the one written, and
   is no defence against somebody who makes a text to fit it, as SHA-256
   would be: what it guards lies in the user's own state directory, 0600.
   That two texts which differ in more than one word have one sum by chance is
   about 1 in 2^64 (hypothesis: a lane is a chain of one-to-one steps). */
void str_sum(uint64_t h[4], const char *p, size_t n);
/* RFC 4648's 64 digits, Oracle's ROWID's too */
extern const char str_digits64[65];
/* p[0, n) in base64, without the = that pad its end.  0, or -1 when out of
   memory */
int  str_base64(Str *s, const uint8_t *p, size_t n);
/* A child's output comes in pieces cut anywhere (loop.h): appends b[0, n)
   to part and calls fn with each line it completes, without its '\n' and
   NUL-terminated in part's memory; what follows the last '\n' stays in part
   for the next call.  0, or -1 when out of memory (the rest of b dropped). */
int  str_lines(Str *part, const char *b, size_t n, void (*fn)(void *ctx, char *line, size_t n), void *ctx);
#endif
