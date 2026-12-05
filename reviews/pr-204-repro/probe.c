/* PR 204's review: the windows with the real engine on Kinds.c, driven through keys_key (the way a typed key comes). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "debug.h"
#include "keys.h"
#include "loop.h"
static Editor e;
static char t[16384];
static const char *pane(void)
{
	t[0] = 0;
	for (const Buf *b = e.bufs; b; b = b->next) if (!b->path) t[text_read(b->text, 0, t, sizeof t - 1)] = 0;
	return t;
}
static void turns(int n) { for (int i = 0; i < n; i++) loop_once(50); }
static void until(const char *want) { for (int i = 0; i < 400 && !strstr(e.msg, want); i++) loop_once(50); }
static void into(void) { long k = 1; for (Win *w = e.wins; w && w->buf->path; w = w->next) k++; core_win_goto(&e, 'w', k); }
static size_t line_of(const char *name)
{
	size_t l = 0; const char *p = pane(), *q;
	char want[64]; snprintf(want, sizeof want, " %s ", name);
	while ((q = strchr(p, '\n'))) { char save = *q; *(char *)q = 0; int hit = strstr(p, want) != NULL; *(char *)q = save; if (hit) return l; l++, p = q + 1; }
	return (size_t)-1;
}
int main(int argc, char **argv)
{
	const char *prog = ".\\kinds.exe";
	int bpline = argc > 1 ? atoi(argv[1]) : 17;
	if (core_open(&e, "Kinds.c")) return 2;
	core_goto(&e, (size_t)bpline - 1, 0);
	debug_key(&e, KEY_F9);
	debug_start(&e, prog);
	until("debug: breakpoint");
	turns(20);
	printf("== at the stop (msg %s)\n%s", e.msg, pane());
	if (bpline == 4) {   /* deep(70): 71 calls of deep() stand on the stack at the last stop */
		for (int i = 0; i < 70; i++) { e.msg[0] = 'x', e.msg[1] = 0; debug_key(&e, KEY_F5); for (int k = 0; k < 400 && e.msg[0] == 'x'; k++) loop_once(50); }
		turns(20);
		printf("== 71 calls deep\n%s", pane());
		debug_key(&e, KEY_S_F5); turns(40);
		return 0;
	}
	for (const char *c = ":Watch last + 1\r:Watch word[1]\r"; *c; c++) keys_input(&e, *c == '\r' ? KEY_ENTER : *c, 0);
	turns(20);
	printf("== two watches typed (msg %s)\n%s", e.msg, pane());
	into();
	core_goto(&e, line_of("last + 1"), 0);
	keys_input(&e, KEY_DEL, 0);
	turns(20);
	printf("== Delete on last + 1\n%s", pane());
	static const char *const names[] = {"word", "text", "any", "fn", "null", "nums", "pair", "last"};
	for (int i = 0; i < 8; i++) {
		into();
		size_t l = line_of(names[i]);
		if (l == (size_t)-1) { printf("== no row %s\n", names[i]); continue; }
		core_goto(&e, l, 0);
		keys_input(&e, KEY_ENTER, 0);
		turns(20);
		printf("== Enter on %s (line %zu); cursor now buffer %s line %zu\n%s", names[i], l, e.buf->path ? e.buf->path : "(windows)", e.win->line, pane());
		into(); l = line_of(names[i]);
		if (l != (size_t)-1) { core_goto(&e, l, 0); keys_input(&e, KEY_ENTER, 0); turns(20); }
	}
	debug_key(&e, KEY_S_F5);
	turns(40);
	printf("== after the end\n%s", pane());
	return 0;
}
