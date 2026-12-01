/* Review repro for PR 188 (reviews/pr-188.md, findings B, C, D).  Copy to
   tests/, build as tests/test_tools_pick.c is built, run with one of
   nofile, name, conflict. */
#define main pick_main
#include "test_tools_pick.c"
#undef main
static void show(int what, const char *label)
{
	char got[4096];
	CHECK(!tools_pick(&e, what));
	settle();
	rows(got, sizeof got);
	printf("%s: %s  msg=%s\n", label, got, e.msg);
	tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
}
int main(int argc, char **argv)
{
	(void)argc;
	const char *dir = "/tmp/rv";
	CHECK(!system("rm -rf /tmp/rv /tmp/rv-data /tmp/rv-bin && mkdir -p /tmp/rv/sub /tmp/rv-data /tmp/rv-bin && ln -s $(command -v git) /tmp/rv-bin/git"
	              " && cd /tmp/rv && git init -q && git config user.email r@r && git config user.name r && echo one > a.c && echo two > sub/b.c && echo gone > gone.c && git add . && git commit -qm x && rm gone.c") && !chdir(dir));
	setenv("XDG_DATA_HOME", "/tmp/rv-data", 1);
	CHECK(!core_open(&e, NULL));
	CHECK(!grid_resize(&g, 40, 140));
	e.rows = 40; e.cols = 140;
	if (!strcmp(argv[1], "nofile")) {
		show(PICK_FILES, "no file, cwd a git project, every finder on PATH");
		setenv("PATH", "/tmp/rv-bin", 1);
		show(PICK_FILES, "no file, cwd a git project, only git on PATH (the Windows zip)");
		CHECK(!core_edit_file(&e, "a.c", 0));
		show(PICK_FILES, "a.c open, only git on PATH");
	}
	if (!strcmp(argv[1], "name")) {
		CHECK(!core_edit_file(&e, "a.c", 0));
		CHECK(!tools_pick(&e, PICK_FILES)); settle(); type("sub/b"); CHECK(tools_key(&e, KEY_ENTER)); settle();
		printf("picked sub/b.c from cwd /tmp/rv: path=%s full=%s msg=%s\n", e.buf->path, e.buf->full, e.msg);
	}
	if (!strcmp(argv[1], "early")) {   /* a key before the finder's first output: qsort(NULL, 0) */
		CHECK(!core_edit_file(&e, "a.c", 0));
		choose(PICK_FILES, "sub/b", KEY_ENTER);
	}
	if (!strcmp(argv[1], "conflict")) {
		CHECK(!system("cd /tmp/rv && git checkout -q -b o && echo o > a.c && git commit -qam o && git checkout -q - && echo m > a.c && git commit -qam m && ! git merge -q o >/dev/null 2>&1"));
		CHECK(!core_edit_file(&e, "sub/b.c", 0));
		show(PICK_FILES, "a.c in a merge conflict, gone.c deleted from disk");
	}
	return 0;
}
