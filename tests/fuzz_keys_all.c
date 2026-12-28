/* libFuzzer over every key package 5 handles (fuzz_keys.c keeps the thin
   editor's dozen): the same laws, any sequence leaves the cursor on a
   character's first byte, undoing everything gives back the loaded text and
   redoing everything the text it had.  Not that the text stays valid UTF-8:
   a recorded <Down> is Neovim's K_SPECIAL bytes 80 6B 64, which a put
   inserts as they are (measured: "qa<Down>q" then "ap gives x<80>kd).  Not @ and Q: a
   macro that runs itself loops in Neovim too, until CTRL-C, which this
   loop cannot send.  Each input starts a fresh session (registers, redo, last
   insert, last f/t), so a failing input replays alone.  A count is one
   digit (two with an operator's): typed counts reach 999999999, and
   333333o or 222222222p only measure the rope's speed or memory, which
   test_text and fuzz_text check. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "uni.h"
#include "../src/keys/k.h"

/* the same text in a .txt and a .sql file, which gq formats through sqlfmt */
static char path[2][64];

static void read_all(Editor *e, char *b, size_t *n) { *n = text_read(e->buf->text, 0, b, 1 << 16); }

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	static const int keys[] = {
		'h', 'j', 'k', 'l', '0', '^', '$', 'w', 'b', 'e', 'W', 'B', 'E', 'g', 'G', 'f', 'F', 't', 'T', ';', ',',
		'|', '_', '+', '-', '(', ')', '{', '}', '[', ']', 'x', 'X', 'd', 'D', 'c', 'C', 's', 'S', 'y', 'Y',
		'p', 'P', 'J', 'u', 'U', '~', 'r', 'R', 'i', 'I', 'a', 'A', 'o', 'O', 'v', 'V', '.', '<', '>', '"',
		'\'', '`', 'm', 'q', 'z', 'H', 'M', 'L', 'n', 'p', '1', '2', '3', '_', '-', ' ', '(', '"', '\'', '<',
		KEY_ESC, KEY_ESC, KEY_ENTER, KEY_BS, KEY_TAB, KEY_CTRL_R, 22, 1, 24, 15, 23, 20, 4, 21, 5, 25,
		KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_DEL, KEY_MOUSE_LEFT, KEY_MOUSE_LEFT, KEY_MOUSE_DRAG,
		KEY_MOUSE_RELEASE, KEY_WHEEL_UP, KEY_WHEEL_DOWN, KEY_WHEEL_LEFT, KEY_WHEEL_RIGHT, KEY_PASTE_START, 0xE9, 0x3BB, 0x10D0, 0x10400, 0x2200, 0x1D4DD, 0x1E9E,
		KEY_HOME, KEY_END, KEY_PGUP, KEY_PGDN,   /* last: found[] below counts from the start */
	};
	static char before[1 << 16], after[1 << 16], now[1 << 16];
	static Editor e;
	size_t nb, na, nn;
	for (int i = 0; i < 2 && !path[i][0]; i++) {
		strcpy(path[i], i ? "/tmp/homeros-fuzz-XXXXXX.sql" : "/tmp/homeros-fuzz-XXXXXX.txt");
		int fd = mkstemps(path[i], 4);
		static const char t[] = "ab (\xce\xbb" "d) \xe1\x83\x90\xf0\x90\x90\x80 \"x y\"\n\tef {\n\n  gh \xe2\x88\x80 [i]\n";
		if (fd < 0 || write(fd, t, sizeof t - 1) != (ssize_t)(sizeof t - 1)) abort();
		close(fd);
	}
	normal_reset();
	ops_reset();
	edit_reset();
	motion_reset();
	if (core_open(&e, path[n && d[0] & 1])) abort();
	int nr = e.buf->nr;
	read_all(&e, before, &nb);
	int prev = 0, lit = 0;
	for (size_t i = 0; i < n && text_len(e.buf->text) < 30000; i++) {
		int k = keys[d[i] % (sizeof keys / sizeof *keys)];
		if (k >= '0' && k <= '9' && prev >= '0' && prev <= '9') continue;
		if (k == KEY_PASTE_START) {   /* the next byte picks the text */
			static const char *const text[] = { "", "x", "\xce\xbb\n", "\n\t(y\n\x1bu" };
			const char *t = text[i + 1 < n ? d[++i] % 4 : 0];
			keys_feed(&e, k, 1);
			for (const char *p = t; *p; p++) keys_feed(&e, KEY_PASTE + (unsigned char)*p, 1);
			k = KEY_PASTE_END + (int)strlen(t);
		}
		/* a mouse key takes its cell from the next two bytes, past the
		   screen too (a drag goes on outside the window) */
		static const int mouse[] = { KEY_MOUSE_LEFT, KEY_MOUSE_DRAG, KEY_MOUSE_RELEASE, KEY_WHEEL_UP, KEY_WHEEL_DOWN, KEY_WHEEL_LEFT, KEY_WHEEL_RIGHT };
		int m = 0;
		for (size_t j = 0; j < sizeof mouse / sizeof *mouse; j++) m |= k == mouse[j];
		if (m) {
			int row = i + 1 < n ? d[++i] % 32 : 0;
			k = key_mouse(k, row, i + 1 < n ? d[++i] : 0);
		}
		/* once CTRL-V may have put a literal CTRL-A in an insert, an Insert
		   mode CTRL-A can type itself again for ever, in Neovim too
		   (measured: "i s Left C-v C-a Left C-a" and "a Right C-v o C-a
		   Del C-a Right k B h C-a" had not ended in nvim --headless after
		   15 s) */
		if (k == 22 && e.mode == MODE_INSERT) lit = 1;
		if (k == 1 && lit && e.mode == MODE_INSERT) continue;
		prev = k;
		keys_feed(&e, k, i + 1 < n);
		size_t len, nl = core_lines(&e);
		const unsigned char *s = core_line(&e, e.win->line, &len);
		if (!nl || e.win->line >= nl || e.win->col > len) abort();
		size_t p = 0;   /* the cursor is where a scan from the line start lands */
		while (p < e.win->col) p += uni_len(s, len, p);
		if (p != e.win->col) abort();
		/* not col < len in Normal mode: after a Visual block operator Neovim
		   leaves the cursor on the NUL until the next command */
		if (text_len(e.buf->text) == 0 || core_line_start(&e, nl) != text_len(e.buf->text)) abort();
	}
	/* end whatever is open: an insert, Visual mode, an operator, a recording */
	for (int i = 0; i < 4; i++) keys_feed(&e, KEY_ESC, 0);
	if (e.ks.recording) keys_feed(&e, 'q', 0);
	if (e.mode != MODE_NORMAL || VIsual_active || e.ks.recording || e.ks.pending) abort();
	/* CTRL-W n and CTRL-O may have left another buffer current: check undo
	   on the file's (buffers stay loaded: 'hidden') */
	if (e.buf->nr != nr && core_buf_goto(&e, nr)) abort();
	read_all(&e, after, &na);
	unsigned long seq = undo_seq(e.buf->undo);
	while (undo_seq(e.buf->undo)) keys_feed(&e, 'u', 0);
	read_all(&e, now, &nn);
	if (nn != nb || memcmp(now, before, nb)) abort();
	while (undo_seq(e.buf->undo) != seq) {
		unsigned long s = undo_seq(e.buf->undo);
		keys_feed(&e, KEY_CTRL_R, 0);
		if (undo_seq(e.buf->undo) == s) abort();
	}
	read_all(&e, now, &nn);
	if (nn != na || memcmp(now, after, na)) abort();
	core_free(&e);
	return 0;
}

/* inputs fuzzing found that a 60 s run seldom finds again: every run starts
   with them, so their plants are caught every time */
int LLVMFuzzerInitialize(int *argc, char ***argv)
{
	static const struct { const char *s; size_t n; } found[] = {
		/* a block change whose text has a Del past the last line */
		{ "\x03\x0e\x02\x57\x01\x23\x45\x65\x51", 9 },
		/* i CTRL-V U EEEEEEEE: past U+10FFFF */
		{ "\x31\x57\x2d\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c", 11 },
		/* CTRL-V < click < wheel: the wheel ran "<" with the block's stale
		   motion, its cursor past the shortened line */
		{ "\x57\x3a\x66\xf0\x57\x3a\x6a", 7 },
	};
	(void)argc; (void)argv;
	for (size_t i = 0; i < sizeof found / sizeof *found; i++)
		LLVMFuzzerTestOneInput((const uint8_t *)found[i].s, found[i].n);
	return 0;
}
