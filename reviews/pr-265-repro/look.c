/* PR 265 review: the \\ message for each line of argv[1] (a symbol, then
   text), cursor at its start, in a .lean buffer */
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "lsp.h"

static Editor e;

int main(int argc, char **argv)
{
	static const LspServer none[] = { { 0 } };
	lsp_servers = none;
	FILE *f = fopen(argv[1], "r");
	char l[256];
	(void)argc;
	remove("/tmp/pr265-look.lean");
	CHECK(f && !core_open(&e, "/tmp/pr265-look.lean"));
	while (fgets(l, sizeof l, f)) {
		l[strcspn(l, "\n")] = 0;
		if (!*l) continue;
		keys_input(&e, 'g', 0), keys_input(&e, 'g', 0), keys_input(&e, 'd', 0), keys_input(&e, 'G', 0);
		CHECK(!core_edit(&e, 0, 0, l, strlen(l)));
		keys_input(&e, '0', 0);
		e.msg[0] = 0;
		keys_input(&e, '\\', 0), keys_input(&e, '\\', 0);
		printf("%s\t%s\n", l, e.msg);
	}
	return 0;
}
