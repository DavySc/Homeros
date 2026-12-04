/* review probe: a git sign on a closed fold's first line */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "git.h"
#include "fold.h"
#include "loop.h"
#include "syntax.h"
#include "/tmp/claude-0/-home-claude/71f8c832-470f-53f4-a5ad-a748990b287f/scratchpad/fix/src/core/core_int.h"
static void sh(const char *cmd) { CHECK(system(cmd) == 0); }
int main(void)
{
	static Editor e;
	static Grid g;
	char dir[] = "/tmp/zsignXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	sh("git init -q && git config user.email t@t && git config user.name t"
	   " && printf 'int a;\\nint f(void)\\n{\\n\\treturn 1;\\n}\\nint e;\\n' > f.cpp && git add f.cpp && git commit -qm f"
	   " && printf 'int a;\\nint g(void)\\n{\\n\\treturn 1;\\n}\\nint e;\\n' > f.cpp");
	CHECK(!core_open(&e, "f.cpp") && !grid_resize(&g, 8, 30));
	size_t r1, r2;
	while (e.buf->syn) { int r = syntax_update(e.buf->syn, e.buf->text, NULL, &r1, &r2); if (r1 < r2) core_folds(&e, e.buf, r1, r2); if (r != 2) break; }
	git_attach(e.buf);
	for (int i = 0; i < 400 && !git_signs(e.buf); i++) CHECK(loop_once(20) == 0);
	CHECK(git_signs(e.buf) && git_sign(e.buf, 1) == '~');
	for (int pass = 0; pass < 2; pass++) {
		if (pass) printf("zc on line 2: %d\n", core_fold(&e, FOLD_CLOSE, 1, 1));
		core_draw(&e, NULL, &g);
		for (int r = 0; r < 5; r++) {
			for (int c = 0; c < 30; c++) { const Cell *x = &g.c[r * g.cols + c]; if (x->len) fwrite(grid_text(x), 1, x->len, stdout); }
			putchar('\n');
		}
	}
	return 0;
}
