#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include "core.h"
#include "keys.h"
static Editor e;
static void feed(const char *s) { for (; *s; s++) keys_input(&e, *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0); }
static void show(const char *text, const char *keys)
{
	feed("\x1b\x0cggdGi"); feed(text); feed("\x1bgg0");
	feed(keys);
	char b[256]; size_t n = text_read(e.buf->text, 0, b, sizeof b - 1); b[n] = 0;
	for (char *p = b; *p; p++) if (*p == '\n') *p = '|';
	printf("[%s] cursor %zu:%zu mode %d mc", b, e.win->line + 1, e.win->col, e.mode);
	const MCursor *c = (const MCursor *)e.buf->mc.s;
	for (size_t i = 0; i < e.buf->mc.n / sizeof *c; i++) printf(" %zu", c[i].at);
	printf("   <- "); for (const char *p = keys; *p; p++) if (*p < 32) printf("^%c", *p + 64); else putchar(*p);
	printf(" on \"%s\"\n", text);
}
int main(void)
{
	char path[] = "/tmp/rv_cnXXXXXX";
	int fd = mkstemp(path);
	if (fd < 0 || write(fd, "x\n", 2) != 2 || close(fd) || core_open(&e, path)) return 2;
	show("foo bar foo baz foo", "\x0e\x0e\x0e" "ciwX\x1b");
	show("foo bar foo baz foo", "\x0e\x0e\x0e\x0e\x0e" "ciwX\x1b");
	show("foo bar Foo baz foo", "\x0e\x0e" "ciwX\x1b");
	show("a->b a->b a->b", "l\x0e\x0e" "x");
	show("a.b axb a.b", "l\x0e\x0e" "x");
	show("  foo  ", "\x0e" "x");
	show("foo foobar foo", "\x0e" "x");
	show("x[1] x[1]", "l\x0e" "x");
	show("foo bar foo", "d\x0e");
	show("foo bar foo", "v\x0e");
	show("foo bar foo", "3\x0e" "x");
	show("foo bar foo", "\x0e\x0e\x0c" "x");
	show("foo bar foo", "\x0e" "viwd");
	show("foo bar foo", "\x0e" "viwcX\x1b");
	show("foo bar foo", "\x0e" "cwlonger\x1b" "u\x12");
	show("foo bar foo", "\x0e" "A!\x1b");
	show("foo bar foo", "\x0e" "ix\x1b" "u");
	show("foo bar foo", "qq\x0e" "q");
	show("foo bar foo", "\x0e:s/o/0/\r");
	unlink(path);
	return 0;
}
