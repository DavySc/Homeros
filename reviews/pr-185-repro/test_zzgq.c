/* Review of PR 185: gq, :Format and :w in C files with the real clang-format.
   argv[1]: a directory WITHOUT a .clang-format above it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"

static void keys(Editor *e, const char *s)
{
	for (; *s; s++) keys_feed(e, *s == '\n' ? KEY_ENTER : *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}
static char *text(Editor *e)
{
	static char b[1 << 16];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	return b;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int argc, char **argv)
{
	const char *d = argc > 1 ? argv[1] : "/tmp";
	char p[600];
	Editor e;
	static const char C[] = "\tint x = 1;\t/* a rather long comment that goes on and on and on and on and on and on and on and on and on, further than the text width of 79 */\n\tif (x) { x = 2; }\n";
	snprintf(p, sizeof p, "%s/g.c", d);
	FILE *f = fopen(p, "w");
	CHECK(f && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, p));
	keys(&e, "gqq");
	printf("--- gqq on line 1, no .clang-format above:\n%s--- msg: %s\n", text(&e), e.msg);
	keys(&e, "u:Format\n");
	printf("--- :Format, no .clang-format above:\n%s--- msg: %s\n", text(&e), e.msg);
	core_free(&e);
	/* a big file: how long :Format holds the editor */
	if (argc > 2) {
		CHECK(!core_open(&e, argv[2]));
		size_t n0 = text_len(e.buf->text);
		double t0 = now();
		keys(&e, ":Format\n");
		printf("--- :Format of %s (%zu bytes): %.0f ms, msg: %s, now %zu bytes\n", argv[2], n0, now() - t0, e.msg, text_len(e.buf->text));
		core_free(&e);
	}
	return 0;
}
