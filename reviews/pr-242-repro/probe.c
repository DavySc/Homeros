/* Review probe for PR 242: types keys into a buffer as main.c feeds them
   and prints the text, the cursor and the underline span.
   usage: probe PATH 'initial text' 'keys' [pending]
   keys as tests/keyname.h reads them (<Esc>, <Tab>, <BS>, <CR>, <C-w>, ...) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "grid.h"
#include "keyname.h"
#include "snip.h"

static Editor e;
static void feed(int k, int pending) { if (e.ks.pending || !snip_key(&e, k, pending)) keys_feed(&e, k, pending); }

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	int pend = argc > 4;
	if (core_open(&e, argv[1])) return 3;
	if (*argv[2] && core_edit(&e, 0, 0, argv[2], strlen(argv[2]))) return 4;
	const char *k = argv[3];
	while (*k) {
		int c;
		if (!strncmp(k, "<Focus>", 7)) k += 7, keys_input(&e, KEY_FOCUS, 0), c = 0;   /* as main.c on focus lost */
		else if (!strncmp(k, "<Edit>", 6)) k += 6, core_edit(&e, 0, 0, "\\", 1), c = 0;   /* a change from outside the keys: a '\' at the start */
		else c = test_key(&k), feed(c, pend && *k);
	}
	size_t n = text_len(e.buf->text);
	char *b = malloc(n + 1);
	text_read(e.buf->text, 0, b, n), b[n] = 0;
	for (size_t i = 0; i < n; i++) if (b[i] == '\n') b[i] = '$';
	printf("[%s] line %zu col %zu mode %d", b, e.win->line, e.win->col, (int)e.mode);
	if (e.under.b) printf(" under [%zu,%zu)", e.under.a, e.under.z);
	printf("\n");
	free(b);
	core_free(&e);
	return 0;
}
