/* PR 265 review: \\ on a symbol that ends a file with no newline at its end */
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "lsp.h"
#include "text.h"

static Editor e;

int main(void)
{
	static const LspServer none[] = { { 0 } };
	lsp_servers = none;
	FILE *f = fopen("/tmp/pr265-eof.lean", "w");
	fputs("\xE2\x86\x92", f), fclose(f);
	CHECK(!core_open(&e, "/tmp/pr265-eof.lean"));
	keys_input(&e, '\\', 0), keys_input(&e, '\\', 0);
	printf("text %zu bytes; %s\n", text_len(e.buf->text), e.msg);
	return 0;
}
