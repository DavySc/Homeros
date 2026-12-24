/* PR 265 review: as look.c, for trial.patch: the float's text, its
   lines joined by " | " */
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "lsp.h"
#include "text.h"

static Editor e;

int main(int argc, char **argv)
{
	static const LspServer none[] = { { 0 } };
	lsp_servers = none;
	FILE *f = fopen(argv[1], "r");
	char l[256], t[2048];
	(void)argc;
	remove("/tmp/pr265-look2.lean");
	CHECK(f && !core_open(&e, "/tmp/pr265-look2.lean"));
	while (fgets(l, sizeof l, f)) {
		l[strcspn(l, "\n")] = 0;
		if (!*l) continue;
		keys_input(&e, KEY_ESC, 0);
		keys_input(&e, 'g', 0), keys_input(&e, 'g', 0), keys_input(&e, 'd', 0), keys_input(&e, 'G', 0);
		CHECK(!core_edit(&e, 0, 0, l, strlen(l)));
		keys_input(&e, '0', 0);
		keys_input(&e, '\\', 0), keys_input(&e, '\\', 0);
		size_t n = e.pop ? text_read(e.pop->buf->text, 0, t, sizeof t - 1) : 0;
		while (n && t[n - 1] == '\n') n--;
		t[n] = 0;
		printf("%s\t", l);
		for (char *p = t; *p; p++) if (*p == '\n') fputs(p[1] == '\n' ? "" : " | ", stdout); else putchar(*p);
		putchar('\n');
	}
	return 0;
}
