/* Review of PR 185: :w under a .clang-format with the real clang-format:
   argv[1] a directory; argv[2] "bad" writes a .clang-format that does not
   parse; argv[3] a big file to copy in and :w. */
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
static char *disk(const char *p)
{
	static char b[1 << 16];
	FILE *f = fopen(p, "r");
	size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
	if (f) fclose(f);
	b[n] = 0;
	return b;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

int main(int argc, char **argv)
{
	const char *d = argv[1];
	char p[600], m[600], cmd[1400];
	Editor e;
	static const char C[] = "int  f(void)\n{\n\tint  x = 1;\n\tif (x) { x = 2; }\n\treturn  x;\n}\n";
	snprintf(m, sizeof m, "%s/.clang-format", d);
	FILE *f = fopen(m, "w");
	CHECK(f && fputs(argc > 2 && !strcmp(argv[2], "bad") ? "BasedOnStyle: [nonsense\n" : "BasedOnStyle: LLVM\nIndentWidth: 8\nUseTab: Always\n", f) >= 0 && !fclose(f));
	const char *names[] = { "w.c", "w.C", "w.ixx", "w.h" };
	for (int i = 0; i < 4; i++) {
		snprintf(p, sizeof p, "%s/%s", d, names[i]);
		CHECK((f = fopen(p, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, p));
		keys(&e, "ix\033x:w\n");
		printf("--- :w of %s: msg: %s\n%s", names[i], e.msg, disk(p));
		core_free(&e);
	}
	/* Vjgq on lines 3 and 4 */
	snprintf(p, sizeof p, "%s/w.c", d);
	CHECK((f = fopen(p, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, p));
	keys(&e, "jjVjgq");
	static char b[4096];
	b[text_read(e.buf->text, 0, b, sizeof b - 1)] = 0;
	printf("--- Vjgq on lines 3-4: msg: %s\n%s", e.msg, b);
	core_free(&e);
	if (argc > 3) {
		snprintf(p, sizeof p, "%s/big.c", d);
		snprintf(cmd, sizeof cmd, "cp %s %s", argv[3], p);
		CHECK(!system(cmd) && !core_open(&e, p));
		size_t n0 = text_len(e.buf->text);
		double t0 = now();
		keys(&e, "ix\033x:w\n");
		printf("--- :w of a copy of %s (%zu bytes): %.0f ms, msg: %s; buffer now %zu bytes\n", argv[3], n0, now() - t0, e.msg, text_len(e.buf->text));
		core_free(&e);
	}
	return 0;
}
