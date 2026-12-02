#include <stdio.h>
#include "head.h"
static int run(int argc)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(mkdtemp(dir) && !chdir(dir));
	touch("a.txt", "hi\n"); touch("b.c", "x\n"); mkdir("sub", 0700); touch("sub/in", "in\n");
	CHECK(!core_open(&e, "a.txt"));
	e.rows = 24; e.cols = 80;
	if (argc > 1) {   /* no file manager at all: SPC c c, a command, C-w c, o, text, Enter */
		type(" ccecho hi\r"); P("after :make"); type("\x17" "c"); P("after C-w c"); printf("   lines %zu nomod %d\n", core_lines(&e), e.buf->nomodifiable);
		type("o"); P("o"); type("za"); type("\r"); P("Enter");
		return 0;
	}
	/* two changed file manager buffers, the one not shown has a line that does not parse */
	char sub[128];
	snprintf(sub, sizeof sub, "%s/sub", dir);
	type(" e"); at("b.c"); type("A2\x1b"); P("first changed");
	CHECK(!tools_oil(&e, sub)); type("ggjI/9x\x1b"); P("second: malformed id"); dump();
	type(":w\r"); P(":w with two changed buffers");
	return 0;
}

int main(int argc, char **argv) { (void)argv; return run(argc); }
