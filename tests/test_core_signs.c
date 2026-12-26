/* The sign column's git signs (gitsigns' texts and faces) through the
   core's drawing, on a real repository: none on a clean file, but its
   column kept from the first frame (no jump when signs come), then each row's sign as git_sign gives it.
   The debugger's signs and their priority over these come with package
   23's real debug_sign (ref/debug.c has none). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "git.h"
#include "loop.h"
#include "../src/core/core_int.h"

static void sh(const char *cmd) { CHECK(system(cmd) == 0); }

int main(void)
{
	static Editor e;
	static Grid g;
	char dir[] = "/tmp/core_signsXXXXXX", cmd[256];
	CHECK(mkdtemp(dir) && !chdir(dir));
	sh("git init -q && git config user.email t@t && git config user.name t"
	   " && printf 'a\\nb\\nc\\nd\\ne\\n' > f.c && git add f.c && git commit -qm f");
	CHECK(!core_open(&e, "f.c") && !grid_resize(&g, 12, 40));
	CHECK(git_signs(e.buf) && win_signw(e.win) == 2);   /* before git's diff */
	git_attach(e.buf);
	for (int i = 0; i < 100; i++) CHECK(loop_once(20) == 0);
	CHECK(!git_sign(e.buf, 0) && win_signw(e.win) == 2);
	/* b changed, x added after c, e deleted (a sign on d) */
	sh("printf 'a\\nB\\nc\\nx\\nd\\n' > f.c");
	CHECK(!core_edit_file(&e, NULL, 1));
	git_attach(e.buf);
	for (int i = 0; i < 400 && !git_sign(e.buf, 1); i++) CHECK(loop_once(20) == 0);
	CHECK(win_signw(e.win) == 2);
	core_draw(&e, NULL, &g);
	static const char *const text[] = { NULL, "\xe2\x94\x83", NULL, "\xe2\x94\x83", "\xe2\x96\x81" };
	static const int want[] = { 0, '~', 0, '+', '_' }, face[] = { 0, FACE_GIT_CHANGE, 0, FACE_GIT_ADD, FACE_GIT_DELETE };
	for (size_t l = 0; l < 5; l++) {
		const Cell *c = &g.c[(e.win->y + (int)l) * g.cols + e.win->x];
		CHECK(git_sign(e.buf, l) == want[l]);
		if (text[l]) CHECK(c->len == 3 && !memcmp(grid_text(c), text[l], 3) && c->face == face[l] && c[1].ch[0] == ' ' && c[1].face == face[l]);
		else CHECK(c->len == 1 && c->ch[0] == ' ' && c[1].ch[0] == ' ');
	}
	core_free(&e);
	grid_free(&g);
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	sh(cmd);
	printf("test_core_signs: a clean file in a repository keeps its sign column; a change, an addition and a deletion show gitsigns' signs\n");
	return 0;
}
