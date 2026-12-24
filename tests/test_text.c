/* text.h against a plain array model: 200,000 random edits. */
#include <string.h>
#include "check.h"
#include "text.h"

static char model[1 << 16];
static size_t mn;

static void same(const Text *t)
{
	static char b[sizeof model];
	CHECK(text_len(t) == mn);
	CHECK(text_read(t, 0, b, sizeof b) == mn && !memcmp(b, model, mn));
	size_t lines = 0;
	for (size_t i = 0; i < mn; i++) lines += model[i] == '\n';
	CHECK(text_lines(t) == lines);
	for (size_t l = 0, i = 0; l <= lines; l++) {
		CHECK(text_line_start(t, l) == i);
		while (i < mn && model[i] != '\n') { CHECK(text_line_of(t, i) == l); i++; }
		if (i < mn) { CHECK(text_line_of(t, i) == l); i++; }
	}
	CHECK(text_line_start(t, lines + 1) == mn);
	/* text_has: a range that is there, one whose last byte differs, one
	   past the end */
	size_t p = rnd((unsigned)mn + 1), n = rnd((unsigned)(mn - p) + 1);
	memcpy(b, model + p, n);
	CHECK(text_has(t, p, b, n) && !text_has(t, p, model + p, mn - p + 1) && !text_has(t, mn + 1, b, 0));
	if (n) b[n - 1] = b[n - 1] == 'x' ? 'y' : 'x';
	CHECK(!n || !text_has(t, p, b, n));
}

int main(void)
{
	/* a leaf that overflows when bytes come at its end: the new bytes alone
	   make the right half only when both halves are then half full (B is
	   1016 on 64 bits); and in the middle, the usual split */
	static const size_t split[][3] = { { 1000, 1000, 1000 }, { 10, 10, 1010 }, { 1000, 1000, 100 }, { 1000, 0, 1000 } };
	for (int c = 0; c < 4; c++) {
		size_t n0 = split[c][0], pos = split[c][1], n = split[c][2];
		char s[1010];
		for (size_t i = 0; i < n; i++) s[i] = "xy\n"[i % 3];
		for (size_t i = 0; i < n0; i++) model[i] = "ab\n"[i % 3];
		Text *u = text_new(model, n0);
		CHECK(u && !text_insert(u, pos, s, n));
		memmove(model + pos + n, model + pos, n0 - pos); memcpy(model + pos, s, n); mn = n0 + n;
		same(u);
		text_free(u);
	}
	Text *t = text_new("ab\ncd", 5);
	CHECK(t);
	memcpy(model, "ab\ncd", 5); mn = 5;
	same(t);
	CHECK(text_insert(t, 6, "x", 1) == -1 && text_delete(t, 4, 2) == -1 && text_delete(t, 6, 0) == -1);   /* out of range */
	Text *u = text_new("ab\ncd", 5);
	CHECK(u && text_tick(u) != text_tick(t));
	text_free(u);
	for (int i = 0; i < 200000; i++) {
		size_t pos = rnd((unsigned)mn + 1);
		unsigned long long tick = text_tick(t);
		if (rnd(2) && mn < sizeof model - 8) {
			char s[8];
			size_t n = rnd(8);
			for (size_t j = 0; j < n; j++) s[j] = "a\nb\xc3\xa9"[rnd(5)];
			CHECK(!text_insert(t, pos, s, n));
			memmove(model + pos + n, model + pos, mn - pos); memcpy(model + pos, s, n); mn += n;
		} else {
			size_t n = rnd((unsigned)(mn - pos) + 1);
			CHECK(!text_delete(t, pos, n));
			memmove(model + pos, model + pos + n, mn - pos - n); mn -= n;
		}
		CHECK(text_tick(t) > tick);
		if (i % 1000 == 0) same(t);
	}
	same(t);
	text_free(t);
	/* text_has over more than its 256-byte reads */
	char big[1000];
	memset(big, 'a', sizeof big);
	t = text_new(big, sizeof big);
	CHECK(t && text_has(t, 0, big, sizeof big));
	big[sizeof big - 1] = 'b';
	CHECK(!text_has(t, 0, big, sizeof big));
	text_free(t);
	puts("test_text: 200000 random edits match the array model, text_has too");
	return 0;
}
