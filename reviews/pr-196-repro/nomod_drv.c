/* tests/conform_drv.c with the buffer 'nomodifiable' (argv[2] "1"): also
   prints whether Insert mode was ever entered and whether E21 was the last
   message.  For reviews/pr-196-repro/nomod.py. */
#include <stdio.h>
#include <string.h>
#include "core.h"

int main(int argc, char **argv)
{
	static Editor e;
	int k, next, ins = 0, e21 = 0;
	if (argc != 3 || core_open(&e, argv[1])) return 2;
	e.win->col = 0;
	core_set_want(&e);
	e.buf->nomodifiable = argv[2][0] == '1';
	for (int more = scanf("%d", &k) == 1; more; k = next) {
		more = scanf("%d", &next) == 1;
		keys_feed(&e, k, more);
		if (e.mode == MODE_INSERT) ins = 1;
		if (strstr(e.msg, "E21")) e21 = 1;
	}
	while (e.mode == MODE_INSERT || e.ks.pending) keys_feed(&e, KEY_ESC, 0);
	printf("{\"lines\": [");
	for (size_t l = 0; l < core_lines(&e); l++) {
		size_t n;
		const unsigned char *s = core_line(&e, l, &n);
		printf(l ? ", \"" : "\"");
		for (size_t i = 0; i < n; i++)
			if (s[i] == '"' || s[i] == '\\') printf("\\%c", s[i]);
			else if (s[i] < 0x20) printf("\\u%04x", s[i]);
			else putchar(s[i]);
		putchar('"');
	}
	printf("], \"cursor\": [%zu, %zu], \"ins\": %d, \"e21\": %d, \"mod\": %d}\n", e.win->line + 1, e.win->col, ins, e21, core_modified(e.buf));
	core_free(&e);
	return 0;
}
