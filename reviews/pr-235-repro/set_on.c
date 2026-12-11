/* PR 235 review: through Homeros's own sqlfmt() and sqlfmt_check(), the
   statement after a `set .. on` without `;` is not formatted, not checked,
   and its names change case.  Build as tests/test_zz_seton.c (see README). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "text.h"
#include "lsp.h"
#include "sqlfmt.h"
static void run(const char *src)
{
	size_t n = strlen(src), a = 0, z = n, m;
	const char *r;
	Text *t = text_new(src, n);
	int kept = sqlfmt(t, &a, &z, &r, &m);
	printf("---- in\n%s---- sqlfmt: kept %d\n%.*s%.*s%s", src, kept, (int)a, src, (int)m, r, src + z);
	LspDiag *d;
	int nd = sqlfmt_check(t, &d);
	printf("---- sqlfmt_check: %d findings\n", nd);
	for (int i = 0; i < nd; i++) printf("  %zu: %s\n", d[i].a, d[i].msg), free(d[i].msg);
	free(d);
	text_free(t);
}
int main(void)
{
	run("select Abc,B from Tbl where Abc<1\n");
	run("set nocount on\nselect Abc,B from Tbl where Abc<1\n");
	run("create procedure dbo.P as\nbegin\n    set nocount on\n\n    update Tbl set Abc=1 where Key=2\nend\n");
	return 0;
}
