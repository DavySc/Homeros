/* PR 261's review: test_at() (cmake.c) on random texts under ASan and UBSan:
   SPC m n from a random line of 3000 texts made of the pieces a test's
   line is made of; nothing is compared, only that no sanitizer speaks.
   Run: reviews/pr-261-repro/run.sh rand */
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "tools.h"

static Editor e;

int main(void)
{
	static const char *const pc[] = { "test ", "test", "\"", "\\", "{", "}", " ", "    ", "\n", "\n", "\r\n", "a", "\t", "\xc3\xa9", "//", "{}" };
	char tmp[] = "/tmp/review261rXXXXXX", T[PATH_MAX], p[PATH_MAX + 32], s[4096];
	CHECK(mkdtemp(tmp) && realpath(tmp, T) && !chdir(T));
	setenv("SHELL", "/bin/sh", 1);
	setenv("XDG_STATE_HOME", T, 1);
	CHECK(!system("/bin/mkdir bin && printf '#!/bin/sh\\n[ \"$1\" = version ] && echo 0.17.1\\n' > bin/zig && /bin/chmod +x bin/zig"));
	snprintf(p, sizeof p, "%s/bin:/bin:/usr/bin", T);
	setenv("PATH", p, 1);
	e.rows = 24, e.cols = 80;
	CHECK(!core_open(&e, NULL));
	srand(261);
	int found = 0, N = 3000;
	for (int i = 0; i < N; i++) {
		size_t n = 0;
		for (int k = rand() % 40; k-- > 0; ) {
			const char *q = pc[(size_t)rand() % (sizeof pc / sizeof *pc)];
			if (n + 700 < sizeof s) n += (size_t)sprintf(s + n, "%s", q);
			if (rand() % 200 == 0) { memset(s + n, 'x', 600); n += 600; }   /* a line past the 511 bytes read */
		}
		s[n] = 0;
		char name[32];
		snprintf(name, sizeof name, "r%d.zig", i);   /* a new buffer each time */
		FILE *f = fopen(name, "w");
		CHECK(f && fwrite(s, 1, n, f) == n && !fclose(f));
		CHECK(!core_edit_file(&e, name, 0));
		e.win->line = (size_t)rand() % core_lines(&e);
		e.msg[0] = 0;
		found += !tools_cmake(&e, 'n', NULL);
		if (i % 50 == 0) loop_once(1);
	}
	for (int i = 0; i < 50; i++) loop_once(10);
	printf("test_review261_rand: %d texts, the cursor in a test in %d\n", N, found);
	return 0;
}
