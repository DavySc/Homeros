/* requirements (design/FEATURES.md): F5.7 */
/* BQN in the editor: a .bqn file's 'shiftwidth' is 2, as BQN's
   ftplugin sets it (>> and Ctrl-T indent by 2); another file keeps 4. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "text.h"

static Editor e;

static void type(const char *s)
{
	for (; *s; s++) keys_input(&e, *s == '\n' ? KEY_ENTER : *s, 0);
}

/* the current buffer's first line */
static const char *first(void)
{
	static char t[256];
	t[text_read(e.buf->text, 0, t, text_line_start(e.buf->text, 1) - 1)] = 0;
	return t;
}

int main(void)
{
	char dir[] = "/tmp/bqnXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	FILE *f = fopen("a.bqn", "w");
	CHECK(f && fputs("F\xe2\x86\x90+\n", f) >= 0 && !fclose(f));
	f = fopen("a.txt", "w");
	CHECK(f && fputs("x\n", f) >= 0 && !fclose(f));
	CHECK(!core_open(&e, "a.bqn"));
	type(">>");
	CHECK(!strcmp(first(), "  F\xe2\x86\x90+"));
	type("A\x14\x1b");
	CHECK(!strcmp(first(), "    F\xe2\x86\x90+"));
	CHECK(!core_edit_file(&e, "a.txt", 0));
	type(">>");
	CHECK(!strcmp(first(), "    x"));
	printf("test_bqn: 'shiftwidth' 2 in BQN\n");
	return 0;
}
