/* Conformance driver: loads FILE, runs the keys given as numbers on stdin
   through the editor, prints the buffer's lines and the cursor as JSON for
   tools/conform.py to compare with nvim --headless. */
#include <stdio.h>
#include "core.h"

int main(int argc, char **argv)
{
	static Editor e;
	static int keys[1 << 16];
	int n = 0;
	if (argc != 2 || core_open(&e, argv[1])) return 2;
	/* tools/conform.py puts nvim's cursor at 1,0 */
	e.win->col = 0;
	e.win->vc.ok = 0;   /* nvim_win_set_cursor(): the cursor moved, w_virtcol is computed again */
	core_set_want(&e);
	int mouse = 0;
	while (n < (int)(sizeof keys / sizeof *keys) && scanf("%d", &keys[n]) == 1) mouse |= keys[n++] >= KEY_MOUSE;
	/* nvim gets all keys at once through feedkeys(), so all are typeahead;
	   in a mouse case conform.py draws Neovim's screen before each key, as
	   a person sees it, and a click needs it */
	Grid g = { 0 };
	for (int i = 0; i < n; i++) {
		if (mouse && !grid_resize(&g, e.rows, e.cols)) core_draw(&e, NULL, &g);
		keys_feed(&e, keys[i], i + 1 < n);
	}
	grid_free(&g);
	/* feedkeys(…, 'x') ends an insert left open, or a command half typed:
	   vgetorpeek() returns ESC when asked for a key with the typeahead empty
	   ("Must return something to avoid getting stuck"); a pending CTRL-V or
	   CTRL-R eats one */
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
	printf("], \"cursor\": [%zu, %zu], \"mode\": %d}\n", e.win->line + 1, e.win->col, e.mode);
	core_free(&e);
	return 0;
}
