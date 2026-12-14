/* A session's test (repl.h): Racket's and BQN's against the real
   program.  Included once per test. */
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "text.h"
#include "uni.h"

static Editor e;

static Buf *ibuf(void)
{
	for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) return w->buf;
	return NULL;
}

/* the interactions' text, its last 4095 bytes (a flood can be longer, and
   until() looks at the end) */
static const char *shown(void)
{
	static char t[4096];
	Buf *b = ibuf();
	size_t n = b ? text_len(b->text) : 0, k = n < sizeof t - 1 ? n : sizeof t - 1;
	t[text_read(b ? b->text : NULL, n - k, t, k)] = 0;
	return t;
}

/* runs the loop until the interactions end in s.  It fails once they have
   not changed for 30 s (a racket that died, hangs or printed something
   else) or after 120 s in all (a flood that never ends).  The longest quiet
   stretch in passing runs: 0.6 s idle, 1.1 s with a busy process per core,
   3.7 s with four (16 runs); PR 211's review measured 18.5 s and a whole
   test of at most 47 s with 64 busy loops.  (The old limit was 3,000 turns,
   which a flood used up in under 5 s.) */
static void until(const char *s)
{
	static char last[4096];
	long long start = loop_now(), quiet = start;
	for (;;) {
		const char *t = shown();
		size_t n = strlen(t), k = strlen(s);
		long long now = loop_now();
		if (n >= k && !strcmp(t + n - k, s)) return;
		if (strcmp(t, last)) strcpy(last, t), quiet = now;
		if (now - quiet > 30000000000LL || now - start > 120000000000LL) break;
		loop_once(100);
	}
	fprintf(stderr, "interactions: [%s], wanted the end [%s]\n", shown(), s);
	CHECK(!"the interactions never ended as expected");
}

/* s as typed keys, a character each, \n as Enter */
static void type(const char *s)
{
	for (size_t i = 0, n = strlen(s); i < n; i += uni_len((const unsigned char *)s, n, i))
		keys_input(&e, s[i] == '\n' ? KEY_ENTER : (int)uni_cp((const unsigned char *)s, n, i), 0);
}
