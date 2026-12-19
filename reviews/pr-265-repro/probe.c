/* PR 265 review: what Homeros does with the key strings of cases.txt in a
   .lean buffer, in nv.lua's output format (hits, lines, cursor) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "keyname.h"
#include "keys.h"
#include "lsp.h"
#include "snip.h"
#include "text.h"

static Editor e;

int main(int argc, char **argv)
{
	static const LspServer none[] = { { 0 } };
	lsp_servers = none;
	FILE *f = fopen(argv[1], "r");
	const char *path = argc > 2 ? argv[2] : "/tmp/pr265-probe.lean";
	char l[256], t[512];
	int open = 0;
	while (f && fgets(l, sizeof l, f)) {
		l[strcspn(l, "\n")] = 0;
		if (!strcmp(l, "ZZ")) continue;
		if (open) core_free(&e);
		memset(&e, 0, sizeof e), open = 1;
		remove(path);
		CHECK(!core_open(&e, path));
		const char *init = "a\\b\\c \xE2\x88\xA7 d\nsecond";
		CHECK(!core_edit(&e, 0, 0, init, strlen(init)));
		char hits[64] = "";
		for (const char *k = l; *k;) {
			e.msg[0] = 0;
			keys_input(&e, test_key(&k), 0);
			if (!strncmp(e.msg, "Type", 4) || !strncmp(e.msg, "No abbr", 7)) strcat(hits, "\\");
		}
		keys_input(&e, KEY_ESC, 0);
		size_t n = text_read(e.buf->text, 0, t, sizeof t - 1);
		t[n] = 0;
		while (n && t[n - 1] == '\n') t[--n] = 0;
		for (char *p = t; *p; p++) if (*p == '\n') *p = '|';
		printf("%s\t%s\t%s\t%d:%d\n", l, hits, t, (int)e.win->line + 1, (int)e.win->col);
	}
	return 0;
}
