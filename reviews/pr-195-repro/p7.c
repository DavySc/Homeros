/* a directory copied into itself: the error has no buffer or line */
#include <stdio.h>
#include "head.h"
int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(mkdtemp(dir) && !chdir(dir));
	touch("a.txt", "hi\n"); mkdir("sub", 0700); touch("sub/in", "in\n");
	CHECK(!core_open(&e, "a.txt"));
	type(" e"); at("sub/"); type("yy\rp"); P("sub/ pasted into sub/"); dump();
	type(":w\r"); P(":w");
	return 0;
}
