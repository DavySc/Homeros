/* reviewer: real Lean, five files shown in turn; workers alive and what the server answers */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "lsp.h"
static Editor e;
static void tap(int out, const char *m, size_t n)
{
	if (strstr(m, "semanticTokens") || strstr(m, "\"error\"") || strstr(m, "didOpen") || strstr(m, "didClose"))
		printf("%s %.*s\n", out ? "->" : "<-", (int)(n > 230 ? 230 : n), m);
}
static void pump(int ms) { for (int i = 0; i < ms / 10; i++) loop_once(10); }
static void workers(const char *what)
{
	printf("== %s: workers ", what); fflush(stdout);
	if (system("pgrep -fc 'lean --worker'")) {}
	if (system("for p in $(pgrep -f 'lean --worker'); do tr '\\0' ' ' < /proc/$p/cmdline | sed 's/.*--worker//'; echo; done")) {}
}
int main(int argc, char **argv)
{
	char dir[] = "/tmp/homeros-r2XXXXXX", p[96];
	CHECK(mkdtemp(dir));
	lsp_tap = tap;
	for (int i = 0; i < 5; i++) {
		snprintf(p, sizeof p, "%s/f%d.lean", dir, i);
		FILE *f = fopen(p, "w");
		CHECK(f && fprintf(f, "%sdef x%d : Nat := %d\n#eval x%d\n", argc > 1 ? argv[1] : "", i, i, i) > 0 && !fclose(f));
	}
	snprintf(p, sizeof p, "%s/f0.lean", dir);
	CHECK(!core_open(&e, p));
	lsp_goals(&e);
	pump(6000);
	for (int i = 1; i < 5; i++) {
		snprintf(p, sizeof p, "%s/f%d.lean", dir, i);
		CHECK(!core_edit_file(&e, p, 1));
		lsp_goals(&e);
		pump(4000);
		workers(p);
	}
	for (int k = 0; k < 6; k++) { CHECK(!core_edit(&e, 0, 0, "-- c\n", 5)); lsp_flush(e.buf->lsp); lsp_goals(&e); pump(1500); }
	workers("end");
	if (system("pkill -f 'lean --server'; pkill -f 'lake serve'")) {}
	pump(2000);
	workers("server killed");
	lsp_restart(e.buf->lsp);
	pump(8000);
	workers("restarted");
	snprintf(p, sizeof p, "%s/f0.lean", dir);
	CHECK(!core_edit_file(&e, p, 1));
	lsp_goals(&e);
	pump(5000);
	workers("f0 again");
	int n; const LspDiag *g = lsp_diags(e.buf->lsp, &n);
	printf("f0 diagnostics: %d %s\n", n, n ? g[0].msg : "");
	core_free(&e);
	return 0;
}
