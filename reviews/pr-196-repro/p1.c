/* PR 195's p6.c without the file manager: SPC c c, a command, C-w c (the
   :make buffer alone), then the keys of argv[1] (default "oza\r"). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "tools.h"

static Editor e;
static char dir[] = "/tmp/pr196XXXXXX";
static void type(const char *k) { for (; *k; k++) keys_input(&e, (unsigned char)*k, 0); }
static void P(const char *what) { printf("== %s\n   line=%zu col=%zu lines=%zu mode=%d mod=%d msg=[%s]\n", what, e.win->line, e.win->col, core_lines(&e), e.mode, core_modified(e.buf), e.msg); }

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(mkdtemp(dir) && !chdir(dir));
	FILE *f = fopen("a.txt", "w"); fputs("hi\n", f); fclose(f);
	CHECK(!core_open(&e, "a.txt"));
	e.rows = 24; e.cols = 80;
	type(" ccecho hi\r"); type("\x17" "c"); P("the :make buffer");
	printf("   nomodifiable %d\n", e.buf->nomodifiable);
	for (int i = 1; i < (argc > 1 ? argc : 2); i++) {
		const char *k = argc > 1 ? argv[i] : "oza\r";
		e.msg[0] = 0;
		type(k); P(k);
		type("\x1b");
	}
	return 0;
}
