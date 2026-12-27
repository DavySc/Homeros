/* Text as a B-tree of byte chunks, the shape of ropey (DESIGN.md, Text): every
   leaf at the same depth, each node (but the root) at least half full, each
   parent holding its children's byte and '\n' counts, so an edit or a lookup
   walks one root-to-leaf path.  Unlike ropey the counts are bytes, not chars:
   text.h asks for nothing else. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "text.h"

typedef struct Node Node;
typedef struct { Node *p; size_t len, nl; } Kid;   /* a child and its counts */
/* B makes a node 1 KB, ropey's leaf size; a leaf holds B bytes, an inner node K kids */
enum { B = 1024 - sizeof(size_t), K = B / sizeof(Kid) };
struct Node { size_t n; union { char b[B]; Kid k[K]; }; };
/* Height stays below 14: with nodes half full, 21^13 leaves of 508 bytes pass SIZE_MAX. */
enum { SPARE = 16 };
struct Text {
	Kid r;                 /* the root, h levels above the leaves */
	int h, ns;
	Node *spare[SPARE];    /* taken before an insert, so a split cannot fail halfway */
};

/* Counts in blocks of 32 so that gcc and clang -O2 compile the inner loop to
   vector compares (the plain loop stays one byte a step); a block's count fits
   in a byte. */
/*@ axiomatic Nl {
      logic integer nl{L}(char *s, integer n) reads s[0 .. n - 1];
      axiom nl0{L}: \forall char *s; nl(s, 0) == 0;
      axiom nl1{L}: \forall char *s, integer n; n >= 0 ==>
        nl(s, n + 1) == nl(s, n) + (s[n] == '\n' ? 1 : 0);
    // The rope's invariant, as far as the lookups rely on it: a node of
    // height h holds len bytes and each Kid's counts are its subtree's.
    // The lookups are proved under it; that the edits keep it is not (WP
    // cannot frame a tree of pointers), so test_text_rope checks it after
    // every edit.  WP lays the union's b and k side by side (it warns
    // "might be unsound"), so a pointer into a leaf is proved inside the
    // node as WP sees it, not inside the leaf: an offset past the leaf
    // handed to nls or memcpy still proves, and is left to ASan and the
    // fuzzers.  Only text_read's length is bound to the leaf, below.
    logic integer lens{L}(Node *x, integer i) =
      i <= 0 ? 0 : lens(x, i - 1) + x->k[i - 1].len;
    logic integer nlsum{L}(Node *x, integer i) =
      i <= 0 ? 0 : nlsum(x, i - 1) + x->k[i - 1].nl;
    inductive tree{L}(Node *x, integer h, integer len) {
      case leaf{L}: \forall Node *x, integer len;
        \valid(x) && x->n <= B && len == x->n ==> tree(x, 0, len);
      case inner{L}: \forall Node *x, integer h, len;
        h >= 0 && \valid(x) && 1 <= x->n <= K && len == lens(x, x->n) &&
        (\forall integer i; 0 <= i < x->n ==> tree(x->k[i].p, h, x->k[i].len))
        ==> tree(x, h + 1, len);
    }
    // the '\n' counts, apart: writing bytes elsewhere cannot touch the shape
    inductive lines{L}(Node *x, integer h, integer c) {
      case leaf{L}: \forall Node *x, integer c; c == nl(&x->b[0], x->n) ==> lines(x, 0, c);
      case inner{L}: \forall Node *x, integer h, c; h >= 0 && c == nlsum(x, x->n) &&
        (\forall integer i; 0 <= i < x->n ==> lines(x->k[i].p, h, x->k[i].nl)) ==> lines(x, h + 1, c);
    }
    // a is the count n, if n fits (it does: a text has no more '\n' than bytes)
    predicate is(integer a, integer n) = n <= SIZE_MAX ==> a == n;
    // y is d levels below the root r, and its first byte comes after p bytes
    // of the text, with c '\n' among them
    inductive in{L}(Node *y, Node *r, integer d, integer p, integer c) {
      case root{L}: \forall Node *r; in(r, r, 0, 0, 0);
      case kid{L}: \forall Node *x, *r, integer d, i, p, c; in(x, r, d, p, c) && 0 <= i < x->n ==>
        in(x->k[i].p, r, d + 1, p + lens(x, i), c + nlsum(x, i));
    }
    // byte p of the text is b
    inductive at{L}(Text *t, integer p, char b) {
      case at{L}: \forall Text *t, Node *y, integer p, c, o; in(y, t->r.p, t->h, p, c) && 0 <= o < y->n ==>
        at(t, p + o, y->b[o]);
    }
    // the text's l-th '\n' is the byte before p
    inductive start{L}(Text *t, integer l, integer p) {
      case start{L}: \forall Text *t, Node *y, integer l, p, c, i; in(y, t->r.p, t->h, p, c) && 0 < i <= y->n &&
        y->b[i - 1] == '\n' && l == c + nl(&y->b[0], i) ==> start(t, l, p + i);
    }
    predicate ok{L}(Text *t) = \valid(t) && 0 <= t->h <= 13 && tree(t->r.p, t->h, t->r.len);
    predicate apart{L}(Text *t, char *o, integer n) =
      \forall Node *y, integer d, p, c; in(y, t->r.p, d, p, c) ==> \separated(y, o + (0 .. n - 1));
    } */
/*@ requires \valid_read(s + (0 .. n - 1));
    assigns \nothing;
    ensures \result == nl(s, n); */
static size_t nls(const char *s, size_t n)
{
	size_t c = 0, i = 0;
	/* n - i, not i + 32: i + 32 could wrap, and the provers stop there */
	/*@ loop invariant i % 32 == 0 && i <= n && c == nl(s, i) && c <= i;
	    loop assigns i, c;
	    loop variant n - i; */
	for (; n - i >= 32; i += 32) {
		unsigned char k = 0;
		/*@ loop invariant 0 <= j <= 32 && k == nl(s, i + j) - nl(s, i) && k <= j;
		    loop assigns j, k;
		    loop variant 32 - j; */
		for (int j = 0; j < 32; j++) k += s[i + j] == '\n';
		c += k;
	}
	/*@ loop invariant i <= n && c == nl(s, i) && c <= i;
	    loop assigns i, c;
	    loop variant n - i; */
	for (; i < n; i++) c += s[i] == '\n';
	return c;
}

/*@ requires h >= 0 && \valid(k) && \valid(k->p) && \separated(k, k->p) &&
      k->p->n <= (h ? K : B);
    assigns k->len, k->nl; */
static void sum(Kid *k, int h)
{
	const Node *x = k->p;
	if (!h) { k->len = x->n; k->nl = nls(x->b, x->n); return; }
	k->len = k->nl = 0;
	/*@ loop invariant i <= x->n;
	    loop assigns i, k->len, k->nl;
	    loop variant x->n - i; */
	for (size_t i = 0; i < x->n; i++) { k->len += x->k[i].len; k->nl += x->k[i].nl; }
}

/* m items of size z from tmp, split between x and y with both at least half full.
   For inner nodes the bytes copied are Kids: WP keeps the union's b and k
   apart, so the contract bounds the copies and says nothing of x->k. */
/*@ requires 2 <= m && ((z == 1 && m <= 2 * B) || (z == sizeof(Kid) && m <= 2 * K));
    requires \valid(x) && \valid(y) && \separated(x, y) &&
      \valid_read(tmp + (0 .. m * z - 1)) && \separated(tmp + (0 .. m * z - 1), x, y);
    assigns x->n, y->n, x->b[0 .. B - 1], y->b[0 .. B - 1];
    ensures x->n == m / 2 && y->n == m - m / 2; */
static void spread(Node *x, Node *y, const char *tmp, size_t m, size_t z)
{
	x->n = m / 2; y->n = m - x->n;
	//@ assert x->n * z + y->n * z == m * z && m * z <= 2 * B;
	memcpy(x->b, tmp, x->n * z);
	memcpy(y->b, tmp + x->n * z, y->n * z);
}

/* Puts s[0..n), n <= B, at pos under k (height h).  When k's node splits,
   returns 1 with the new right half in *r. */
static int ins(Text *t, Kid *k, int h, size_t pos, const char *s, size_t n, size_t nl, Kid *r)
{
	Node *x = k->p;
	size_t at = pos, m = n, z = h ? sizeof(Kid) : 1, c = h ? K : B;
	Kid kr;
	const char *it = s;
	k->len += n; k->nl += nl;
	if (h) {
		size_t i = 0;
		while (pos > x->k[i].len) pos -= x->k[i++].len;
		if (!ins(t, &x->k[i], h - 1, pos, s, n, nl, &kr)) return 0;
		at = i + 1; m = 1; it = (const char *)&kr;
	}
	if (x->n + m <= c) {
		memmove(x->b + (at + m) * z, x->b + at * z, (x->n - at) * z);
		memcpy(x->b + at * z, it, m * z);
		x->n += m;
		return 0;
	}
	r->p = t->spare[--t->ns];
	if (at == x->n && x->n >= c / 2 && m >= c / 2) {
		/* appended past the end with both halves half full: the new items
		   alone are the right half, as a B-tree's rightmost split, so a
		   file read in (text_new) is copied once, not five times; only a
		   leaf comes here (an inner node gets 1 item, under K / 2) */
		memcpy(r->p->b, s, n);
		r->p->n = r->len = n; r->nl = nl;
	} else {
		char tmp[2 * B];
		memcpy(tmp, x->b, at * z);
		memcpy(tmp + at * z, it, m * z);
		memcpy(tmp + (at + m) * z, x->b + at * z, (x->n - at) * z);
		spread(x, r->p, tmp, x->n + m, z);
		sum(r, h);
	}
	k->len -= r->len; k->nl -= r->nl;
	return 1;
}

/* Child i of x, at height h, fell below half: join it with a neighbour, or
   share the two evenly when they do not fit in one node (B-tree deletion). */
static void join(Node *x, size_t i, int h)
{
	size_t a = i + 1 < x->n ? i : i - 1, z = h ? sizeof(Kid) : 1, c = h ? K : B;
	Kid *p = &x->k[a], *q = p + 1;
	Node *P = p->p, *Q = q->p;
	size_t len = p->len + q->len, nl = p->nl + q->nl;
	if (P->n + Q->n <= c) {
		memcpy(P->b + P->n * z, Q->b, Q->n * z);
		P->n += Q->n;
		free(Q);
		p->len = len; p->nl = nl;
		memmove(q, q + 1, (x->n - a - 2) * sizeof *q);
		x->n--;
		return;
	}
	char tmp[2 * B];
	memcpy(tmp, P->b, P->n * z);
	memcpy(tmp + P->n * z, Q->b, Q->n * z);
	spread(P, Q, tmp, P->n + Q->n, z);
	sum(p, h);
	q->len = len - p->len; q->nl = nl - p->nl;
}

/* Deletes up to n bytes at pos < k->len, stopping at the end of a leaf;
   returns how many it deleted. */
static size_t del(Kid *k, int h, size_t pos, size_t n)
{
	Node *x = k->p;
	if (!h) {
		if (n > x->n - pos) n = x->n - pos;
		k->nl -= nls(x->b + pos, n);
		memmove(x->b + pos, x->b + pos + n, x->n - pos - n);
		x->n -= n; k->len -= n;
		return n;
	}
	size_t i = 0;
	while (pos >= x->k[i].len) pos -= x->k[i++].len;
	size_t nl = x->k[i].nl;
	n = del(&x->k[i], h - 1, pos, n);
	k->len -= n; k->nl -= nl - x->k[i].nl;
	if (x->k[i].p->n < (h > 1 ? K : B) / 2) join(x, i, h - 1);
	return n;
}

/*@ ghost
  /@ requires \valid_read(x) && i <= x->n <= K;
     assigns \nothing;
     ensures lens((Node *)x, i) <= lens((Node *)x, x->n); @/
  void lens_up(const Node *x, size_t i)
  {
    /@ loop invariant i <= j <= x->n && lens((Node *)x, i) <= lens((Node *)x, j);
       loop assigns j;
       loop variant x->n - j; @/
    for (size_t j = i; j < x->n; j++);
  }
*/

/* The leaf holding byte pos < len; leaves pos's offset in it and adds the
   '\n' before the leaf to *nl. */
/*@ requires ok(t) && *pos < t->r.len;
    assigns *pos, *nl;
    ensures \valid((Node *)\result) && \result->n <= B && *pos < \result->n && *pos <= \old(*pos) &&
      \old(*pos) - *pos + \result->n <= t->r.len;
    ensures \exists integer c; in((Node *)\result, t->r.p, t->h, \old(*pos) - *pos, c) && is(*nl, \old(*nl) + c); */
static const Node *find(const Text *t, size_t *pos, size_t *nl)
{
	const Node *x = t->r.p;
	//@ ghost size_t len = t->r.len, i;
	//@ assert in(t->r.p, t->r.p, 0, 0, 0);
	/*@ loop invariant 0 <= h <= t->h && tree((Node *)x, h, len) && *pos < len && *pos <= \at(*pos, Pre) &&
	      \at(*pos, Pre) - *pos + len <= t->r.len;
	    loop invariant \exists integer c; in((Node *)x, t->r.p, t->h - h, \at(*pos, Pre) - *pos, c) && is(*nl, \at(*nl, Pre) + c);
	    loop assigns h, x, len, i, *pos, *nl;
	    loop variant h; */
	for (int h = t->h; h; h--) {
		const Kid *k = x->k;
		//@ ghost i = 0;
		/*@ loop invariant 0 <= i < x->n && k == &x->k[i] && *pos < lens((Node *)x, x->n) - lens((Node *)x, i);
		    loop invariant *pos + lens((Node *)x, i) == \at(*pos, LoopEntry) && *pos <= \at(*pos, LoopEntry);
		    loop invariant 0 <= nlsum((Node *)x, i) && is(*nl, \at(*nl, LoopEntry) + nlsum((Node *)x, i));
		    loop assigns k, i, *pos, *nl;
		    loop variant x->n - i; */
		while (*pos >= k->len) { *pos -= k->len; *nl += k->nl; k++; /*@ ghost i++; */ }
		/*@ assert \forall integer p, c, q, d; in((Node *)x, t->r.p, t->h - h, p, c) && q == p + lens((Node *)x, i) &&
		      d == c + nlsum((Node *)x, i) ==> in(k->p, t->r.p, t->h - (h - 1), q, d); */
		//@ assert \exists integer c; in(k->p, t->r.p, t->h - (h - 1), \at(*pos, Pre) - *pos, c) && is(*nl, \at(*nl, Pre) + c);
		//@ ghost lens_up(x, i + 1);
		//@ ghost len = k->len;
		x = k->p;
	}
	return x;
}

Text *text_new(const char *s, size_t n)
{
	Text *t = calloc(1, sizeof *t);
	if (!t || !(t->r.p = calloc(1, sizeof *t->r.p)) || text_insert(t, 0, s, n)) {
		text_free(t);
		return NULL;
	}
	return t;
}

static void drop(Node *x, int h)
{
	if (h) for (size_t i = 0; i < x->n; i++) drop(x->k[i].p, h - 1);
	free(x);
}

void text_free(Text *t)
{
	if (!t) return;
	if (t->r.p) drop(t->r.p, t->h);
	while (t->ns) free(t->spare[--t->ns]);
	free(t);
}

/*@ requires ok(t); assigns \nothing; ensures \result == t->r.len; */
size_t text_len(const Text *t) { return t->r.len; }
/*@ requires ok(t); assigns \nothing; ensures \result == t->r.nl; */
size_t text_lines(const Text *t) { return t->r.nl; }

int text_insert(Text *t, size_t pos, const char *s, size_t n)
{
	if (pos > t->r.len) return -1;
	for (size_t done = 0, m; done < n; done += m) {
		/* a split takes one node per level and a new root one more */
		while (t->ns < t->h + 2) {
			Node *x = malloc(sizeof *x);
			if (!x) { text_delete(t, pos, done); return -1; }
			t->spare[t->ns++] = x;
		}
		m = n - done < B ? n - done : B;
		Kid r;
		if (ins(t, &t->r, t->h, pos + done, s + done, m, nls(s + done, m), &r)) {
			Node *x = t->spare[--t->ns];
			x->n = 2; x->k[0] = t->r; x->k[1] = r;
			t->r.p = x; t->r.len += r.len; t->r.nl += r.nl;
			t->h++;
		}
	}
	return 0;
}

int text_delete(Text *t, size_t pos, size_t n)
{
	if (pos > t->r.len || n > t->r.len - pos) return -1;
	while (n) {
		n -= del(&t->r, t->h, pos, n);
		if (t->h && t->r.p->n == 1) {   /* a root with one child is one level too many */
			Node *x = t->r.p;
			t->r.p = x->k[0].p;
			t->h--;
			free(x);
		}
	}
	return 0;
}

/*@ ghost
  // memcpy's contract, byte by byte
  /@ requires \valid_read(d + (0 .. n - 1)) && \valid_read(s + (0 .. n - 1)) && memcmp{Here,Here}(d, s, n) == 0;
     assigns \nothing;
     ensures \forall integer i; 0 <= i < n ==> d[i] == s[i]; @/
  void same(const char *d, const char *s, size_t n) { }
  /@ requires \valid_read(d + (0 .. a + n - 1)) && \valid_read(s + (0 .. b + n - 1)) &&
       a + n <= SIZE_MAX && b + n <= SIZE_MAX && memcmp{Here,Here}(d + a, s + b, n) == 0;
     assigns \nothing;
     ensures \forall integer j; a <= j < a + n ==> d[j] == s[b - a + j]; @/
  void copied(const char *d, size_t a, const char *s, size_t b, size_t n)
  {
    same(d + a, s + b, n);
    /@ loop invariant 0 <= i <= n && \forall integer j; a <= j < a + i ==> d[j] == s[b - a + j];
       loop assigns i;
       loop variant n - i; @/
    for (size_t i = 0; i < n; i++) {
      /@ assert d[a + i] == s[b + i]; @/
    }
  }
*/

// where text_chunk's last piece is, for text_read's proof: off bytes into leaf
//@ ghost static const Node *leaf;
//@ ghost static size_t off;
/*@ requires ok(t);
    assigns *n, leaf, off;
    ensures pos >= t->r.len ==> *n == 0;
    ensures pos < t->r.len ==> 0 < *n <= B && pos + *n <= t->r.len;
    ensures \forall integer i; 0 <= i < *n ==> at((Text *)t, pos + i, \result[i]);
    ensures pos < t->r.len ==> \valid((Node *)leaf) && off + *n == leaf->n <= B && \result == &leaf->b[off] &&
      off <= pos && \exists integer c; in((Node *)leaf, t->r.p, t->h, pos - off, c); */
const char *text_chunk(const Text *t, size_t pos, size_t *n)
{
	size_t nl = 0, o = pos;
	if (pos >= t->r.len) return *n = 0, "";
	const Node *x = find(t, &o, &nl);
	*n = x->n - o;
	//@ ghost leaf = x;
	//@ ghost off = o;
	//@ assert \forall integer j; 0 <= j < x->n ==> at((Text *)t, pos - o + j, x->b[j]);
	//@ assert \forall integer i; 0 <= i < *n ==> at((Text *)t, pos + i, x->b[o + i]);
	return x->b + o;
}

/*@ requires ok(t) && \valid(out + (0 .. n - 1)) && apart(t, out, n);
    assigns out[0 .. n - 1], leaf, off;
    ensures \result == (pos >= t->r.len ? 0 : \min(n, t->r.len - pos));
    ensures \forall integer i; 0 <= i < \result ==> at{Pre}((Text *)t, pos + i, out[i]); */
size_t text_read(const Text *t, size_t pos, char *out, size_t n)
{
	size_t got = 0, k;
	/*@ loop invariant got <= n && ok(t);
	    loop invariant pos == \at(pos, Pre) + got;
	    loop invariant got == 0 || pos <= t->r.len;
	    loop invariant \forall integer i; 0 <= i < got ==> at{Pre}((Text *)t, \at(pos, Pre) + i, out[i]);
	    loop assigns got, pos, k, leaf, off, out[0 .. n - 1];
	    loop variant n - got; */
	while (got < n && pos < t->r.len) {
		const char *s = text_chunk(t, pos, &k);
		size_t m = k < n - got ? k : n - got;
		//@ assert off + m <= leaf->n;
		//@ assert \separated((Node *)leaf, out + (0 .. n - 1));
		//@ assert \forall integer j; 0 <= j < leaf->n ==> at{Pre}((Text *)t, pos - off + j, leaf->b[j]);
		memcpy(out + got, s, m);
		//@ ghost copied(out, got, leaf->b, off, m);
		//@ assert \forall integer j; 0 <= j < leaf->n ==> at{Pre}((Text *)t, pos - off + j, leaf->b[j]);
		//@ assert \forall integer j; got <= j < got + m ==> at{Pre}((Text *)t, \at(pos, Pre) + j, out[j]);
		//@ assert \forall integer j; 0 <= j < got ==> at{Pre}((Text *)t, \at(pos, Pre) + j, out[j]);
		got += m; pos += m;
	}
	return got;
}

int text_has(const Text *t, size_t pos, const char *s, size_t n)
{
	char b[256];
	if (pos > t->r.len) return 0;   /* a shorter read past the end fails below */
	for (size_t i = 0, k; i < n; i += k) {
		k = n - i < sizeof b ? n - i : sizeof b;
		if (text_read(t, pos + i, b, k) != k || memcmp(b, s + i, k)) return 0;
	}
	return 1;
}

/*@ ghost
  /@ requires \valid_read(s + (0 .. a + b - 1)) && a >= 0 && b >= 0;
     assigns \nothing;
     ensures nl(s, a + b) == nl(s, a) + nl(s + a, b); @/
  void nl_split(const char *s, size_t a, size_t b)
  {
    /@ loop invariant 0 <= j <= b && nl(s, a + j) == nl(s, a) + nl(s + a, j);
       loop assigns j;
       loop variant b - j; @/
    for (size_t j = 0; j < b; j++);
  }
*/

/*@ requires ok(t) && lines(t->r.p, t->h, t->r.nl);
    assigns \nothing;
    ensures l == 0 ==> \result == 0;
    ensures l > t->r.nl ==> \result == t->r.len;
    ensures 0 < l <= t->r.nl ==> \exists integer p; start((Text *)t, l, p) && is(\result, p); */
size_t text_line_start(const Text *t, size_t l)
{
	if (!l) return 0;
	if (l > t->r.nl) return t->r.len;
	const Node *x = t->r.p;
	size_t pos = 0;
	//@ ghost size_t j;
	//@ assert in(t->r.p, t->r.p, 0, 0, 0);
	/*@ loop invariant 0 <= h <= t->h && 1 <= l <= \at(l, Pre);
	    loop invariant \exists integer len, c; tree((Node *)x, h, len) && lines((Node *)x, h, c) && l <= c;
	    loop invariant \exists integer p; in((Node *)x, t->r.p, t->h - h, p, \at(l, Pre) - l) && is(pos, p) && 0 <= p;
	    loop assigns h, x, l, pos, j;
	    loop variant h; */
	for (int h = t->h; h; h--) {
		const Kid *k = x->k;
		//@ ghost j = 0;
		/*@ loop invariant 0 <= j < x->n && k == &x->k[j] && l <= \at(l, LoopEntry) &&
		      1 <= l <= nlsum((Node *)x, x->n) - nlsum((Node *)x, j);
		    loop invariant l + nlsum((Node *)x, j) == \at(l, LoopEntry);
		    loop invariant 0 <= lens((Node *)x, j) && is(pos, \at(pos, LoopEntry) + lens((Node *)x, j));
		    loop assigns k, j, l, pos;
		    loop variant x->n - j; */
		while (l > k->nl) { l -= k->nl; pos += k->len; k++; /*@ ghost j++; */ }
		/*@ assert \forall integer p, c, q, d; in((Node *)x, t->r.p, t->h - h, p, c) && q == p + lens((Node *)x, j) &&
		      d == c + nlsum((Node *)x, j) ==> in(k->p, t->r.p, t->h - (h - 1), q, d); */
		//@ assert \exists integer p; in(k->p, t->r.p, t->h - (h - 1), p, \at(l, Pre) - l) && is(pos, p) && 0 <= p;
		x = k->p;
	}
	/* The leaf holds the l-th '\n'.  Skip whole 32-byte blocks by count, then
	   step bytes: one memchr per '\n' cost a thousand calls in a leaf of
	   empty lines. */
	//@ assert l <= nl((char *)&x->b[0], x->n) && nl((char *)&x->b[0], 0) == 0;
	size_t i = 0, k;
	//@ ghost size_t l0 = l;
	//@ assert \valid((Node *)x) && \exists integer p; in((Node *)x, t->r.p, t->h, p, \at(l, Pre) - l0) && is(pos, p) && 0 <= p;
	/*@ loop invariant i <= x->n <= B && 1 <= l <= nl((char *)&x->b[0], x->n) - nl((char *)&x->b[0], i);
	    loop invariant l + nl((char *)&x->b[0], i) == l0;
	    loop assigns i, k, l;
	    loop variant x->n - i; */
	while (x->n - i > 32 && l > (k = nls(x->b + i, 32))) {
		//@ ghost nl_split(&x->b[0], i, 32);
		l -= k; i += 32;
	}
	/*@ loop invariant i <= x->n <= B && 0 <= l <= nl((char *)&x->b[0], x->n) - nl((char *)&x->b[0], i);
	    loop invariant l + nl((char *)&x->b[0], i) == l0 && (l == 0 ==> i > 0);
	    loop invariant l == 0 ==> x->b[i - 1] == '\n';
	    loop assigns i, l;
	    loop variant x->n - i; */
	while (l) l -= x->b[i++] == '\n';
	/*@ assert \exists integer p, c; in((Node *)x, t->r.p, t->h, p, c) && 0 < i <= x->n && x->b[i - 1] == '\n' &&
	      c + nl((char *)&x->b[0], i) == \at(l, Pre) && is((size_t)(pos + i), p + i); */
	//@ assert \exists integer p; start((Text *)t, \at(l, Pre), p) && is((size_t)(pos + i), p);
	return pos + i;
}

/*@ requires ok(t) && lines(t->r.p, t->h, t->r.nl);
    assigns \nothing;
    ensures pos >= t->r.len ==> \result == t->r.nl;
    ensures pos < t->r.len ==> \exists Node *y, integer p, c; in(y, t->r.p, t->h, p, c) && 0 <= pos - p < y->n &&
      is(\result, c + nl(&y->b[0], pos - p)); */
size_t text_line_of(const Text *t, size_t pos)
{
	if (pos >= t->r.len) return t->r.nl;
	size_t nl = 0;
	const Node *x = find(t, &pos, &nl);
	return nl + nls(x->b, pos);
}
