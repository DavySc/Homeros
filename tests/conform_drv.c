/* Conformance driver: loads FILE, runs the keys given as numbers on stdin
   through the editor, prints the buffer's lines and the cursor as JSON for
   tools/conform.py to compare with nvim --headless. */
#include <stdio.h>
#include <string.h>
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
	/* a mouse key comes as -1 (press), -2 (drag), -3 (release) or -4 to -7
	   (the wheel up, down, left, right), then its row and column */
	int mouse = 0, wheel = 0, k, row, col;
	while (n < (int)(sizeof keys / sizeof *keys) && scanf("%d", &k) == 1) {
		wheel |= k < -3;
		if (k < 0 && scanf("%d %d", &row, &col) == 2)
			k = key_mouse((int[]){ KEY_MOUSE_LEFT, KEY_MOUSE_DRAG, KEY_MOUSE_RELEASE, KEY_WHEEL_UP, KEY_WHEEL_DOWN, KEY_WHEEL_LEFT, KEY_WHEEL_RIGHT }[-k - 1], row, col);
		mouse |= k >= KEY_MOUSE && k < KEY_PASTE;
		keys[n++] = k;
	}
	/* nvim gets all keys at once through feedkeys(), so all are typeahead;
	   in a mouse case conform.py draws Neovim's screen before each key, as
	   a person sees it, and a click needs it */
	Grid g = { 0 };
	for (int i = 0; i < n; i++) {
		if (mouse && !grid_resize(&g, e.rows, e.cols)) core_draw(&e, NULL, &g);
		keys_feed(&e, keys[i], i + 1 < n);
	}
	/* a wheel case: each window's first line, leftcol and cursor, as drawn */
	if (wheel && !grid_resize(&g, e.rows, e.cols)) core_draw(&e, NULL, &g);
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
	/* what tools/commands.py compares */
	int nw = 0, at = 0, nt = 0;
	for (Win *w = e.wins; w; w = w->next) if (nw++, w == e.win) at = nw;
	for (Tab *t = e.tabs; t; t = t->next) nt++;
	if (!grid_resize(&g, e.rows, e.cols)) core_draw(&e, NULL, &g);
	grid_free(&g);
	printf("], \"cursor\": [%zu, %zu], \"mode\": %d, \"quit\": %d, \"unknown\": %d, \"layout\": [%zu, %zu, %d, %d, %d], \"mc\": [",
	       e.win->line + 1, e.win->col, e.mode, e.quit, !strncmp(e.msg, "E492", 4), e.win->top + 1, e.win->left, nw, at, nt);
	/* the extra cursors (Buf.mc), in the order placed (conform.py sorts
	   them as nvim_buf_get_extmarks() gives them) */
	const MCursor *mc = (const MCursor *)e.buf->mc.s;
	for (size_t i = 0; i < e.buf->mc.n / sizeof *mc; i++) {
		size_t l = text_line_of(e.buf->text, mc[i].at);
		printf("%s[%zu, %zu]", i ? ", " : "", l + 1, mc[i].at - text_line_start(e.buf->text, l));
	}
	printf("]");
	for (Win *w = e.wins; wheel && w; w = w->next)
		printf("%s[%zu, %zu, %zu, %zu]%s", w == e.wins ? ", \"view\": [" : ", ", w->top + 1, w->left, w->line + 1, w->col, w->next ? "" : "]");
	/* the windows' sizes where a line between them may have been dragged */
	for (Win *w = e.wins; mouse && e.wins->next && w; w = w->next)
		printf("%s[%d, %d]%s", w == e.wins ? ", \"size\": [" : ", ", w->h, w->w, w->next ? "" : "]");
	printf("}\n");
	core_free(&e);
	return 0;
}
