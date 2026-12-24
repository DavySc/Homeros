/* review probes for PR 330 */
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "../src/keys/k.h"
#include "paste.h"
static Editor e;
static char path[] = "/tmp/homeros-rv-XXXXXX";
static void type(const char *s) { for (; *s; s++) keys_input(&e, *s == 27 ? KEY_ESC : *s == '\n' ? KEY_ENTER : *s == 2 ? KEY_LEFT : (unsigned char)*s, s[1] != 0); }
static void show(const char *what)
{
	static char b[4096];
	b[text_read(e.buf->text, 0, b, sizeof b - 1)] = 0;
	printf("%s: text=[", what);
	for (char *p = b; *p; p++) (unsigned char)*p < 32 && *p != '\n' ? printf("^%c", *p + 64) : putchar(*p);
	printf("] mode=%d cmd=[%.*s] cmdpos=%zu msg=[%s] cur=%zu,%zu\n", e.mode, e.mode == MODE_CMDLINE ? (int)e.cmdlen : 0, e.cmd, e.cmdpos, e.msg, e.win->line, e.win->col);
}
int main(void)
{
	int fd = mkstemp(path);
	CHECK(fd >= 0 && write(fd, "abc abc\n", 8) == 8 && !close(fd) && !core_open(&e, path));
	/* P1: bytes without their start after an earlier paste */
	paste(&e, "12");
	show("P1a paste 12");
	keys_input(&e, KEY_PASTE + 'Z', 1);
	keys_input(&e, KEY_PASTE_END + 3, 0);
	show("P1b Z without start, end says 3");
	type("uu0");
	/* P3: command line, cursor moved left */
	type(":abcd\002\002");
	paste(&e, "X");
	show("P3 :abcd Left Left paste X");
	type("\x1b");
	/* P4: search prompt */
	type("/b");
	paste(&e, "c\nzz");
	show("P4 /b paste c");
	type("\n");
	show("P4 after Enter");
	type("0");
	/* P6: :s///c asking */
	type(":s/b/Q/gc\n");
	show("P6 asking");
	paste(&e, "y");
	show("P6 paste y while asking");
	type("\x1bu0");
	show("P6 after esc u");
	/* P12: NUL in a paste */
	keys_input(&e, KEY_PASTE_START, 1);
	keys_input(&e, KEY_PASTE + 'a', 1);
	keys_input(&e, KEY_PASTE + 0, 1);
	keys_input(&e, KEY_PASTE + 'b', 1);
	keys_input(&e, KEY_PASTE_END + 3, 0);
	show("P12 a NUL b");
	type("u0");
	/* P12b: NUL on the command line */
	type(":");
	keys_input(&e, KEY_PASTE_START, 1);
	keys_input(&e, KEY_PASTE + 'a', 1);
	keys_input(&e, KEY_PASTE + 0, 1);
	keys_input(&e, KEY_PASTE + 'b', 1);
	keys_input(&e, KEY_PASTE_END + 3, 0);
	show("P12b : a NUL b");
	type("\x1b");
	/* P13: invalid UTF-8 on the command line, then BS and Left */
	type(":x");
	paste(&e, "\xff\xc3");
	show("P13 : invalid");
	type("\002\002\177\177\177\x1b");
	show("P13 after");
	/* P14: empty paste in each mode */
	paste(&e, "");
	show("P14 empty normal");
	type("i"); paste(&e, ""); type("\x1b");
	show("P14 empty insert");
	type("u");
	show("P14 u after empty");
	/* P15: paste then typed text in insert is one undo step; paste in insert then u */
	type("0ix"); paste(&e, "PP"); type("y\x1b");
	show("P15 ix paste y");
	type("u");
	show("P15 u");
	core_free(&e);
	unlink(path);
	return 0;
}
