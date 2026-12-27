/* requirements (design/FEATURES.md): F1.6 */
/* The undo file and the size cap (src/undo).  A tree written and read back
   behaves as the original under any further moves; a file for another text,
   a truncated one and one with a byte changed are refused by the sum; with
   the sum made right again (stamped()) a damaged tree is refused or, if it
   is still consistent, every move works; a newhead that is not the newest change of its line is refused;
   'undolevels' 1000 keeps 1,001 changes, as Neovim; counts at the ends of
   long's range do not overflow.  The clock is
   this file's time(), stepped between ops, so both copies of a tree see the
   same times and time moves are exercised. */
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "check.h"
#include "undo.h"

enum { CAP = 1 << 15 };
static Str file;

#ifdef __SANITIZE_ADDRESS__
#define REAL __interceptor_realloc
#else
#define REAL __libc_realloc   /* make mcdc's build */
#endif
void *REAL(void *p, size_t n);
static int left = -1;   /* reallocs until the one that fails, -1: none does */
void *realloc(void *p, size_t n) { return left >= 0 && !left-- ? NULL : REAL(p, n); }
static time_t now = 1700000000;
time_t time(time_t *t) { if (t) *t = now; return now; }

static size_t all(const Text *t, char *b) { return text_read(t, 0, b, CAP); }

static void edit(Text *t, Undo *u)
{
	size_t len = text_len(t), pos = rnd((unsigned)len + 1), nd = rnd((unsigned)(len - pos < 3 ? len - pos : 3) + 1);
	char del[4], ins[] = "ab\ncd";
	size_t ni = len > CAP - 8 ? 0 : rnd(6);
	text_read(t, pos, del, nd);
	CHECK(!text_delete(t, pos, nd) && !text_insert(t, pos, ins, ni));
	CHECK(!undo_record(u, pos, del, nd, ins, ni, (UndoCursor){ rnd(9), rnd(9), rnd(2) }, rnd(2)));
}

/* one random op; returns the move's result */
static int op(Text *t, Undo *u, unsigned k)
{
	UndoWhere w;
	int r = 0;
	switch (k % 9) {
	case 0: case 1: edit(t, u); if (rnd(3)) undo_close(u); break;
	case 2: r = undo_undo(u, t, &w); break;
	case 3: r = undo_redo(u, t, &w); break;
	case 4: undo_saved(u); break;
	case 5: r = undo_time(u, (long)rnd(9) - 4, UNDO_SEQ); break;
	case 6: r = undo_time(u, (long)rnd(5) - 2, UNDO_FILE); break;
	case 7: r = undo_time(u, (long)rnd((unsigned)undo_seq(u) + 3), UNDO_ABS); break;
	default: r = undo_time(u, (long)rnd(5) - 2, UNDO_SEC); break;
	}
	CHECK(r >= 0 || (r == -1 && k % 9 == 7));   /* -1 only for :undo N (E830) */
	if (k % 9 >= 5 && r > 0) {
		int s;
		while ((s = undo_step(u, t, &w)) > 0) {}
		CHECK(s == 0);
	}
	return r;
}

static void same(const Text *a, const Undo *ua, const Text *b, const Undo *ub)
{
	static char x[CAP], y[CAP];
	size_t n = all(a, x);
	CHECK(n == all(b, y) && !memcmp(x, y, n) && undo_seq(ua) == undo_seq(ub));
}

static int put(const Undo *u, const Text *t) { return file.n = 0, undo_write(u, t, &file); }
static Undo *get(const Text *t) { return undo_read(t, file.s, file.n); }

/* file read with its sum made right for t, as only a bug here would write it */
static Undo *stamped(const Text *t)
{
	static char b[CAP];
	uint64_t h[4] = { 0 };
	str_sum(h, b, all(t, b));
	str_sum(h, file.s + 40, file.n - 40);
	memcpy(file.s + 8, h, sizeof h);
	return get(t);
}

int main(void)
{
	/* round trip: same text and state number after every one of 200 more ops */
	static char buf[CAP];
	int damaged = 0, kept = 0;
	for (int round = 0; round < 200; round++) {
		Text *t = text_new("hello\nworld\n", 12);
		Undo *u = undo_new();
		CHECK(t && u);
		for (int i = (int)rnd(120); i > 0; i--) {
			op(t, u, rnd(9));
			now += rnd(3);
		}
		undo_close(u);   /* a write comes from normal mode */
		CHECK(!put(u, t));
		Text *t2 = text_new(buf, all(t, buf));
		Undo *u2 = get(t2);
		CHECK(t2 && u2);
		for (int i = 0; i < 200; i++) {
			unsigned k = rnd(9);
			now += rnd(3);
			unsigned long long s = rng;
			int r = op(t, u, k);
			rng = s;
			CHECK(op(t2, u2, k) == r);
			same(t, u, t2, u2);
		}
		undo_free(u2);
		text_free(t2);
		/* a file for another text is refused */
		CHECK(!put(u, t));
		CHECK(!text_insert(t, 0, "x", 1) && !get(t));
		CHECK(!text_delete(t, 0, 1));
		for (int i = 0; i < 20; i++) {
			size_t at = rnd((unsigned)file.n), n = file.n;
			CHECK(!undo_read(t, file.s, at));   /* cut anywhere */
			file.s[at] ^= (char)(1 + rnd(255));
			CHECK(!get(t));
			Undo *d = at < 8 ? NULL : stamped(t);
			CHECK(file.n == n);
			damaged++;
			if (d) {
				kept++;
				Text *t3 = text_new(buf, all(t, buf));
				for (int j = 0; j < 100; j++) op(t3, d, rnd(9));
				text_free(t3);
				undo_free(d);
			}
			CHECK(!put(u, t));
		}
		undo_free(u);
		text_free(t);
	}
	{
		Text *t = text_new("", 0);
		CHECK(t && !undo_read(t, NULL, 0));
		text_free(t);
	}

	/* another text of the same length, to which every change applies */
	{
		Text *t = text_new("a1", 2);
		Undo *u = undo_new();
		CHECK(!text_insert(t, 0, "x", 1) && !undo_record(u, 0, "", 0, "x", 1, (UndoCursor){ 0, 0, 0 }, 0) && !put(u, t));
		CHECK(!text_delete(t, 2, 1) && !text_insert(t, 2, "2", 1) && !get(t));
		undo_free(u);
		text_free(t);
	}

	/* newhead changed to an older change of its line (review of package 2,
	   finding 3): the edits still apply, as all three type "x" at 0, but
	   open_group() would cut the newer changes off, so it is refused */
	{
		Text *t = text_new("", 0);
		Undo *u = undo_new();
		for (int i = 0; i < 3; i++) {
			CHECK(!text_insert(t, 0, "x", 1) && !undo_record(u, 0, "", 0, "x", 1, (UndoCursor){ 0, 0, 0 }, 0));
			undo_close(u);
		}
		CHECK(!put(u, t));
		CHECK(file.s[96] == 3);   /* newhead: change 3 */
		file.s[96] = 1;
		CHECK(!stamped(t));
		undo_free(u);
		text_free(t);
	}

	/* numbers in the header past their bounds (review of package 2,
	   finding 2): the text's length, the count, the last change number and the
	   last save's, a current one above the last, a time; each refused, and so
	   is the file cut at each byte */
	{
		Text *t = text_new("", 0);
		Undo *u = undo_new();
		CHECK(!text_insert(t, 0, "x", 1) && !undo_record(u, 0, "", 0, "x", 1, (UndoCursor){ 0, 0, 0 }, 0));
		undo_close(u);
		static const struct { long at; int byte; } bad[] = { { 47, 0x40 }, { 48, 2 }, { 55, 0x40 }, { 63, 0x40 }, { 64, 2 }, { 79, 0x40 }, { 80, 1 }, { 95, 0x40 } };
		for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
			CHECK(!put(u, t));
			file.s[bad[i].at] = (char)bad[i].byte;
			CHECK(!stamped(t));
		}
		/* a change of two edits, the first long enough that a cut in the
		   second passes the count's bound */
		for (int k = 0; k < 2; k++)
			CHECK(!text_insert(t, 0, "24 bytes and more, inserted", 27) && !undo_record(u, 0, "", 0, "24 bytes and more, inserted", 27, (UndoCursor){ 0, 0, 0 }, 0));
		CHECK(!put(u, t));
		while (file.n-- > 41) CHECK(!stamped(t));
		/* no memory for its bytes: at each step of the room it takes */
		for (int k = 0; k < 1000; k++) {
			char x[64] = "";
			CHECK(!text_insert(t, 0, x, sizeof x) && !undo_record(u, 0, "", 0, x, sizeof x, (UndoCursor){ 0, 0, 0 }, 0));
		}
		int fails = 0;
		for (int k = 0;; k++) {
			str_free(&file);
			left = k;
			int r = put(u, t);
			left = -1;
			if (!r) break;
			fails++;
		}
		Undo *d = get(t);
		CHECK(fails > 5 && d);
		undo_free(d);
		undo_free(u);
		text_free(t);
	}

	/* the cap: 2,500 changes in a line keep the newest 1,001 (u_savecommon
	   frees down to 'undolevels' before adding), numbered as before */
	{
		Text *t = text_new("", 0);
		Undo *u = undo_new();
		UndoWhere w;
		for (int i = 0; i < 2500; i++) {
			CHECK(!text_insert(t, 0, "x", 1) && !undo_record(u, 0, "", 0, "x", 1, (UndoCursor){ 0, 0, 0 }, 0));
			undo_close(u);
		}
		int n = 0;
		while (undo_undo(u, t, &w) == 1) n++;
		CHECK(n == 1001 && text_len(t) == 1499 && undo_seq(u) == 0);
		CHECK(undo_time(u, 1499, UNDO_ABS) == -1 && undo_time(u, 1500, UNDO_ABS) == 1);
		while (undo_step(u, t, &w) == 1) {}
		CHECK(undo_seq(u) == 1500 && text_len(t) == 1500);
		undo_free(u);
		text_free(t);
	}
	/* counts at the ends of long's range (":later 9223372036854775807"):
	   no overflow (UBSan), and they go to the newest or oldest state */
	{
		Text *t = text_new("", 0);
		Undo *u = undo_new();
		UndoWhere w;
		CHECK(!text_insert(t, 0, "x", 1) && !undo_record(u, 0, "", 0, "x", 1, (UndoCursor){ 0, 0, 0 }, 0));
		undo_close(u);
		undo_saved(u);
		for (int unit = UNDO_SEQ; unit <= UNDO_FILE; unit++)
			for (int i = 0; i < 4; i++) {
				long step = i & 1 ? LONG_MIN + (i >> 1) : LONG_MAX - (i >> 1);
				CHECK(undo_time(u, step, unit) >= 0);
				while (undo_step(u, t, &w) > 0) {}
				CHECK(undo_seq(u) == (step > 0) && text_len(t) == (step > 0));
			}
		CHECK(undo_time(u, LONG_MAX, UNDO_ABS) == -1 && undo_time(u, LONG_MIN, UNDO_ABS) == -1);
		undo_free(u);
		text_free(t);
	}
	str_free(&file);
	printf("test_undo_file: 200 trees read back and moved 200 times in step; "
	       "%d damaged files (%d still consistent, every move applied); the 1,000 cap\n", damaged, kept);
	return 0;
}
