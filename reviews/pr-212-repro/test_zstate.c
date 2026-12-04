/* review probe: KEYS (\e \o \r \R \t \v) typed into argv-less text; prints
   the cursor, the jump mark and the jump list */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "keys.h"
int main(void)
{
	static Editor e;
	CHECK(!core_open(&e, getenv("TEXT")));
	const char *k = getenv("KEYS");
	for (; *k; k++) {
		int c = (unsigned char)*k;
		if (c == '\\') {
			k++;
			c = *k == 'e' ? KEY_ESC : *k == 'o' ? 15 : *k == 'r' ? KEY_ENTER : *k == 'R' ? 18 : *k == 't' ? 9 : *k == 'v' ? 22 : '\\';
		}
		keys_feed(&e, c, k[1] != 0);
	}
	Win *w = e.win;
	{ size_t n; const unsigned char *l = core_line(&e, w->line, &n); printf("ours: line [%.*s] ", (int)n, l); }
	printf("cur %zu,%zu pcmark %ld,%ld jumps [", w->line + 1, w->col, w->pcmark.set ? (long)w->pcmark.line + 1 : 0L, w->pcmark.set ? (long)w->pcmark.col : -1L);
	for (int i = 0; i < w->njump; i++) printf("%s%zu,%zu", i ? " " : "", w->jump[i].m.line + 1, w->jump[i].m.col);
	printf("] idx %d  msg [%s]\n", w->jumpidx, e.msg);
	return 0;
}
