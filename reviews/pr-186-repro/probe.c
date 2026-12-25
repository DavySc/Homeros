/* review probe: test_zzcs FILE KEYS: feeds KEYS (\n Enter, \e Esc), prints text, msg, time */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
static void esc(const char *s, size_t n) { for (size_t i = 0; i < n; i++) { unsigned char c = s[i]; if (c == '\n') fputs("\\n\n", stdout); else if (c < 32 || c > 126) printf("\\x%02x", c); else putchar(c); } }
int main(void)
{
	const char *file = getenv("ZF"), *k = getenv("ZK");
	if (!file) { puts("test_zzcs: no ZF, skipped"); return 0; }
	if (getenv("ZD")) CHECK(!chdir(getenv("ZD")));
	Editor e;
	CHECK(!core_open(&e, file));
	struct timespec a, b;
	clock_gettime(CLOCK_MONOTONIC, &a);
	for (const char *s = k; *s; s++) {
		int c = (unsigned char)*s;
		if (c == '\\' && s[1] == 'n') c = KEY_ENTER, s++;
		else if (c == '\\' && s[1] == 'e') c = KEY_ESC, s++;
		keys_feed(&e, c, s[1] != 0);
	}
	clock_gettime(CLOCK_MONOTONIC, &b);
	static char t[1 << 16];
	size_t n = text_read(e.buf->text, 0, t, sizeof t - 1);
	printf("--- %s keys %s: %.2f s, dos %d noeol %d, msg [%s]\n", file, k, (b.tv_sec - a.tv_sec) + (b.tv_nsec - a.tv_nsec) / 1e9, e.buf->dos, e.buf->noeol, e.msg);
	esc(t, n);
	core_free(&e);
	return 0;
}
