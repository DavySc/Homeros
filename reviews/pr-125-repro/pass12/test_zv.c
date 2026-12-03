#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "syntax.h"
int main(void)
{
	static Editor e;
	char dir[] = "/tmp/zvXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	CHECK(!system("printf 'module m;\\n  initial begin\\n    $display(1);\\n  end\\nendmodule\\n' > a.v; cp a.v a.sv"));
	CHECK(!core_open(&e, "a.v"));
	printf("a.v: syn %s, filetype with text %s, with NULL %s, window folds %s\n", e.buf->syn ? "yes" : "no",
	       syntax_filetype("a.v", e.buf->text) ? syntax_filetype("a.v", e.buf->text) : "(none)", syntax_filetype("a.v", NULL) ? "some" : "(none)", e.win->fold ? "yes" : "no");
	CHECK(!core_edit_file(&e, "a.sv", 0));
	printf("a.sv: syn %s, window folds %s\n", e.buf->syn ? "yes" : "no", e.win->fold ? "yes" : "no");
	return 0;
}
