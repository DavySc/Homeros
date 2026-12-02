/* replays a key file (one \xNN-escaped chunk per line) in the file manager */
#include <stdio.h>
#include "head.h"
int main(int argc, char **argv)
{
	CHECK(argc > 1); setvbuf(stdout, NULL, _IONBF, 0);
	FILE *kf = fopen(argv[1], "r");
	CHECK(kf && mkdtemp(dir) && !chdir(dir));
	touch("a.txt", "hi\n"); touch("b.c", "int main(void) { return 0; }\n"); mkdir("sub", 0700); touch("sub/in", "in\n"); mkdir("sub/deep", 0700);
	CHECK(!core_open(&e, "a.txt"));
	e.rows = 24; e.cols = 80;
	type(" e");
	char l[256], k[64];
	while (fgets(l, sizeof l, kf)) {
		size_t n = 0;
		for (char *p = l; p[0] == '\\' && p[1] == 'x'; p += 4) { unsigned v; sscanf(p + 2, "%2x", &v); k[n++] = (char)v; }
		k[n] = 0;
		type(k);
		if (argc > 2) { printf("after "); for (char *c = k; *c; c++) printf(*c < 32 ? "^%c" : "%c", *c < 32 ? *c + 64 : *c); printf(": %s line %zu col %zu lines %zu mode %d\n", e.buf->path ? e.buf->path : "-", e.win->line, e.win->col, core_lines(&e), e.mode); }
		screen();
		if (strstr(screen(), "[Y]es")) type("n");
	}
	return 0;
}
