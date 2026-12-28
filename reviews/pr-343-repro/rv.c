/* Review of PR 343: what the Insert-mode cascade does when the insert is
   left another way than Esc.  Build as a test (make's line for
   tests/test_keys_mc.c) and run with a case number. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>
#include "core.h"
#include "keys.h"

static Editor e;

static void feed(const char *s)
{
	for (; *s; s++) keys_input(&e, *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}

static void show(const char *what)
{
	char b[256];
	size_t n = text_read(e.buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	printf("%s: [", what);
	for (size_t i = 0; i < n; i++) if (b[i] == '\n') printf("|"); else putchar(b[i]);
	printf("] line %zu col %zu mode %d, cursors at", e.win->line, e.win->col, e.mode);
	for (size_t i = 0; i < e.buf->mc.n / sizeof(MCursor); i++) printf(" %zu", ((const MCursor *)e.buf->mc.s)[i].at);
	printf("\n");
}

int main(int argc, char **argv)
{
	int c = argc > 1 ? atoi(argv[1]) : 0;
	char path[] = "/tmp/rv343XXXXXX";
	int fd = mkstemp(path);
	if (fd < 0 || write(fd, "ab\nab\nab\n", 9) != 9 || close(fd) || core_open(&e, path)) return 2;
	feed("QjQj");
	switch (c) {
	case 1:   /* the window loses the focus in an insert, then x */
		feed("Axy");
		keys_input(&e, KEY_FOCUS, 0);
		show("after the focus left");
		feed("x");
		show("after x");
		break;
	case 2:   /* a click in an insert, then text */
		feed("Ax");
		keys_input(&e, key_mouse(KEY_MOUSE_LEFT, 0, 4), 0);
		keys_input(&e, key_mouse(KEY_MOUSE_RELEASE, 0, 4), 0);
		show("after the click");
		feed("y");
		show("after y");
		feed("\x1b");
		show("after Esc");
		break;
	case 3:   /* the buffer is filled anew in an insert (a tool's buffer), then text */
		feed("A");
		core_buf_fill(&e, e.buf, "x\n", 2, 0);
		feed("yz\x7f\x1b");
		show("after the fill and yz BS Esc");
		break;
	case 4:   /* CTRL-O :e! in an insert, then text */
		feed("A\x0f:e!\ryz\x7f\x1b");
		show("after CTRL-O :e! yz BS Esc");
		break;
	case 5:   /* CTRL-O CTRL-L in an insert, then text */
		feed("Ax\x0f\x0cyz\x7f\x1b");
		show("after CTRL-O CTRL-L yz BS Esc");
		break;
	case 7: case 8: {   /* second pass: a click into another buffer's window in an insert; 7: that buffer has cursors CTRL-L cleared, 8: live ones */
		char other[] = "/tmp/rv343oXXXXXX";
		int fo = mkstemp(other);
		char cmd[64];
		Buf *first = e.buf;
		if (fo < 0 || write(fo, "0123456789\n0123456789\n0123456789\n0123456789\n", 44) != 44 || close(fo)) return 2;
		snprintf(cmd, sizeof cmd, "\x17s:e %s\r", other);
		feed(cmd);
		feed(c == 7 ? "QjQjQjQ\x0c" : "QjQj");
		Buf *ob = e.buf;
		show("the other buffer");
		feed("\x17w");
		show("back in the first");
		feed("Axy");
		if (e.buf != first) return 3;
		for (int row = 0; row < (int)e.rows && e.buf != ob; row++) {
			keys_input(&e, key_mouse(KEY_MOUSE_LEFT, row, 6), 0);
			keys_input(&e, key_mouse(KEY_MOUSE_RELEASE, row, 6), 0);
		}
		show(e.buf == ob ? "after the click, in the other buffer" : "the click never reached the other buffer");
		feed("zw");
		show("after zw");
		feed("\x1b");
		show("after Esc");
		feed("\x17w");
		show("the first buffer");
		unlink(other);
		break;
	}
	case 9:   /* second pass: the buffer filled anew in an insert, then Esc at once */
		feed("Ax");
		core_buf_fill(&e, e.buf, "x\n", 2, 0);
		feed("\x1b");
		show("after the fill and Esc");
		feed("QAy\x1b");
		show("after QAy Esc");
		break;
	case 6:   /* CTRL-O Q */
		feed("Ax\x0fQy\x1b");
		show("after CTRL-O Q y Esc");
		break;
	}
	unlink(path);
	return 0;
}
