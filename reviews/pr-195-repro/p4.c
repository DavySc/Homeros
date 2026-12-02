/* random keys in the file manager's buffer, under ASan; floats answered n */
#include <stdio.h>
#include "head.h"
int main(int argc, char **argv)
{
	unsigned seed = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
	int n = argc > 2 ? atoi(argv[2]) : 400;
	static const char *const pool[] = { "j", "k", "h", "l", "0", "$", "w", "b", "dd", "yy", "p", "P", "x", "u", "\x12", "A", "I", "i", "o", "O", "cw", "cc", "new", "a/b", "/", " ", "\x1b", "\x1b", "\r", "-", "_", "\x0c", "n", ":w\r", ":e!\r", ":e\r", "G", "gg", "zc", "zo", "zR", "za", "%", "==", "gq", "V", "v", "d", "J", ">>", "q", " e", ".", "~", "r", "D", "\x13", "\x08", "\x17" "c", ":e zz\r", "*", "K", "gd", "\x1d", "vi", "ap" };
	srand(seed);
	CHECK(mkdtemp(dir) && !chdir(dir));
	touch("a.txt", "hi\n"); touch("b.c", "int main(void) { return 0; }\n"); mkdir("sub", 0700); touch("sub/in", "in\n"); mkdir("sub/deep", 0700);
	CHECK(!core_open(&e, "a.txt"));
	e.rows = 24; e.cols = 80;
	type(" e");
	for (int i = 0; i < n; i++) {
		const char *k = pool[(size_t)rand() % (sizeof pool / sizeof *pool)];
		fprintf(stderr, "%d ", (int)(k - pool[0]) ? (int)((size_t)rand() & 0) + (int)strlen(k) : 0);
		FILE *f = fopen("/tmp/p4.last", "a"); if (f) { for (const char *c = k; *c; c++) fprintf(f, "\\x%02x", (unsigned char)*c); fprintf(f, "\n"); fclose(f); }
		type(k);
		screen();
		if (strstr(screen(), "[Y]es")) type("n");
	}
	return 0;
}
