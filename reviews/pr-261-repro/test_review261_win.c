/* PR 261's review, on Windows (under Wine: reviews/pr-261-repro/win.sh):
   the command SPC m n builds for cmd.exe when the test's name holds a ".
   quote() (cmake.c) wraps in "..." and was written for paths, "whose paths
   hold no '"'"; a test's name can. */
#ifdef _WIN32
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../../tests/check.h"
#include "core.h"
#include "tools.h"
static Editor e;
int main(void)
{
	char d[MAX_PATH];
	CHECK(GetTempPathA(sizeof d, d) && SetCurrentDirectoryA(d));
	FILE *f = fopen("r261.zig", "wb");
	CHECK(f && fputs("test \"say \\\"hi\\\" & more\" {\n    _ = 1;\n}\n", f) >= 0 && !fclose(f));
	e.rows = 24, e.cols = 80;
	CHECK(!core_open(&e, NULL) && !core_edit_file(&e, "r261.zig", 0));
	tools_cmake(&e, 'n', NULL);
	printf("command: %s\n", tools_make_last());
	printf("test_review261_win: done\n");
	return 0;
}
#else
int main(void) { return 0; }
#endif
