/* Bombus's findings as a .sql buffer's diagnostics (lsp.c's built-in
   server, sqlfmt_check): shown when the file opens, again 400 ms after
   the last change (Bombus's VS Code extension; edits before then move
   the old ones with their characters, as a server's, but a command of
   more than 8 edits drops them), drawn again then, at once on save
   (which cancels the pending check), and a closed file's pending check
   never runs.  A check that ran is seen as a new array of diagnostics. */
#include <string.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "lsp.h"
#include "text.h"

/* the diagnostics now: how many, and whether one is a caps warning at a */
static int diags(LspDoc *d, size_t a, int *caps)
{
	int n;
	const LspDiag *v = lsp_diags(d, &n);
	*caps = 0;
	for (int i = 0; i < n; i++) *caps |= v[i].a == a && v[i].sev == 2 && !strncmp(v[i].msg, "caps: ", 6);
	return n;
}

static long long ms(void) { return loop_now() / 1000000; }
static void wait(int n) { for (long long t0 = ms(); ms() - t0 < n; ) loop_once(50); }

int main(void)
{
	const char *src = "select MyCol from t\n";
	Text *t = text_new(src, strlen(src));
	CHECK(t);
	LspDoc *d = lsp_open("build/a.sql", t);
	int caps, n;
	CHECK(d && diags(d, 7, &caps) == 1 && caps);
	const char *name;
	int work;
	CHECK((name = lsp_name(d, &work)) && !strcmp(name, "bombus") && work == -1);
	CHECK(!lsp_open("build/a.txt", t));

	/* a line before it: until the check, the finding moves with its word */
	lsp_edit(d, t, 0, 0, "SELECT 1\n", 9);
	CHECK(!text_insert(t, 0, "SELECT 1\n", 9));
	lsp_flush(d);
	CHECK(diags(d, 16, &caps) == 1 && caps);
	long long t0 = ms();
	core_changed = 0;
	while ((n = diags(d, 16, &caps)) == 1 && ms() - t0 < 2000) loop_once(50);
	CHECK(n == 2 && caps && ms() - t0 >= 350 && core_changed);   /* and SELECT in capitals */
	/* a command without edits checks nothing */
	const LspDiag *v = lsp_diags(d, &n);
	lsp_flush(d);
	wait(600);
	CHECK(lsp_diags(d, &n) == v);

	/* 8 edits in one command move the findings; the 9th drops them until
	   the check */
	for (int i = 0; i < 9; i++) {
		CHECK(lsp_diags(d, &n) && n > 0);
		lsp_edit(d, t, 0, 0, " ", 1);
		CHECK(!text_insert(t, 0, " ", 1));
	}
	lsp_flush(d);
	CHECK(diags(d, 25, &caps) == 0);
	wait(600);
	CHECK(diags(d, 25, &caps) == 3 && caps);   /* and the indent */
	lsp_edit(d, t, 0, 9, "", 0);
	CHECK(!text_delete(t, 0, 9));

	/* saved: checked at once (a line with capitals of its own after it) */
	size_t end = text_len(t);
	lsp_edit(d, t, end, 0, "select Foo from t\n", 18);
	CHECK(!text_insert(t, end, "select Foo from t\n", 18));
	lsp_flush(d);
	lsp_saved(d);
	CHECK(diags(d, end + 7, &caps) == 3 && caps);
	v = lsp_diags(d, &n);
	wait(600);
	CHECK(lsp_diags(d, &n) == v);

	/* a check pending when the file closes never runs (ASan: no use
	   after free) */
	lsp_edit(d, t, 0, 0, "x", 1);
	CHECK(!text_insert(t, 0, "x", 1));
	lsp_flush(d);
	lsp_close(d);
	wait(600);
	text_free(t);
	puts("test_sqlfmt_lsp: ok");
	return 0;
}
