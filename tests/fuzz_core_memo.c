/* The line memo (package 4, src/core/draw.c; from the review of PR 280):
   every key package 5 handles (fuzz_keys_all.c's table, plus search
   keys), with a frame drawn after each key, so the memo's full-draw check
   (MEMO_CHECK under ASan) sees Visual mode, the yank flash, hlsearch and
   edits frame after frame.  Three files: text, Markdown and C.  The seed
   is the review's finding: Vjj$ then CTRL-V. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "grid.h"
#include "syntax.h"
#include "uni.h"
#include "../src/keys/k.h"

static char path[3][64];
static size_t r1, r2;

int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	static const int keys[] = {
		'h', 'j', 'k', 'l', '0', '^', '$', 'w', 'b', 'e', 'W', 'B', 'E', 'g', 'G', 'f', 'F', 't', 'T', ';', ',',
		'|', '_', '+', '-', '(', ')', '{', '}', '[', ']', 'x', 'X', 'd', 'D', 'c', 'C', 's', 'S', 'y', 'Y',
		'p', 'P', 'J', 'u', 'U', '~', 'r', 'R', 'i', 'I', 'a', 'A', 'o', 'O', 'v', 'V', '.', '<', '>', '"',
		'\'', '`', 'm', 'z', 'H', 'M', 'L', 'n', 'N', '*', '#', '/', '1', '2', '3', ' ',
		KEY_ESC, KEY_ESC, KEY_ENTER, KEY_BS, KEY_TAB, KEY_CTRL_R, 22, 22, 24, 15, 23, 20, 4, 21, 5, 25,
		KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_DEL, 0xE9, 0x3BB, 0x6F22,
	};
	static Editor e;
	static Grid g;
	static const char *const ext[] = { ".txt", ".md", ".c" };
	static const char *const text[] = {
		("ab (\xce\xbb" "d) \xe6\xbc\xa2 \"x y\"\n\tef {\n\n  gh [i]\nab ab\n\nxyz\n"),
		"# head\n\n- one\n- [ ] two\n\n```c\nint x;\n\n```\n1. a\n2. b\n\ntext ab\n",
		"int f(int a)\n{\n\n\treturn a; /* ab */\n}\n\nint g;\n",
	};
	for (int i = 0; i < 3 && !path[i][0]; i++) {
		snprintf(path[i], sizeof path[i], "/tmp/homeros-fuzzmemo-XXXXXX%s", ext[i]);
		int fd = mkstemps(path[i], (int)strlen(ext[i]));
		if (fd < 0 || write(fd, text[i], strlen(text[i])) != (ssize_t)strlen(text[i])) abort();
		close(fd);
	}
	normal_reset();
	ops_reset();
	edit_reset();
	motion_reset();
	if (core_open(&e, path[n ? d[0] % 3 : 0])) abort();
	if (grid_resize(&g, 12, 40)) abort();
	int prev = 0, lit = 0;
	for (size_t i = 1; i < n && text_len(e.buf->text) < 30000; i++) {
		int k = keys[d[i] % (sizeof keys / sizeof *keys)];
		if (k >= '0' && k <= '9' && prev >= '0' && prev <= '9') continue;
		if (k == 22 && e.mode == MODE_INSERT) lit = 1;
		if (k == 1 && lit && e.mode == MODE_INSERT) continue;
		prev = k;
		keys_feed(&e, k, i + 1 < n);
		if (e.buf->syn) while (syntax_update(e.buf->syn, e.buf->text, NULL, &r1, &r2)) {}
		core_update(&e);
		core_draw(&e, NULL, &g);
	}
	core_free(&e);
	return 0;
}
