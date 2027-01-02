/* requirements (design/FEATURES.md): F5.2 */
/* :make (tools.h): the output as it comes in its buffer, the errors the
   compilers' formats name (gcc, rustc, Lean, dotnet; a missing file, a
   time of day and a URL are not errors), ]q [q and Enter on them, and a
   write running the command again while its buffer is shown. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "text.h"
#include "tools.h"

static Editor e;

/* runs the loop until the make buffer's last line is s */
static Buf *until(const char *s)
{
	Buf *b = NULL;
	for (int i = 0; i < 2000; i++) {
		for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) b = w->buf;
		if (b) {
			size_t n = text_len(b->text), k = strlen(s);
			char t[256];
			if (n > k && n - k - 1 < n && k < sizeof t - 1) {
				text_read(b->text, n - k - 1, t, k + 1);
				if (!memcmp(t, s, k) && t[k] == '\n') return b;
			}
		}
		loop_once(10);
	}
	CHECK(!"the make buffer never ended in the line expected");
	return NULL;
}

static size_t lines_of(Buf *b) { return text_lines(b->text); }

/* how many times the counting command ran */
static int runs(void)
{
	FILE *f = fopen("runs", "r");
	int n = 0;
	for (int c; f && (c = getc(f)) != EOF; ) n += c == '\n';
	if (f) fclose(f);
	return n;
}

/* the places in a line, as each tool writes them */
static void places(void)
{
	static const struct { const char *s, *path; long line, col; const char *msg; } t[] = {
		{ "a.c:2:5: error: no", "a.c", 2, 5, "error: no" }, { " --> src/a.rs:3", "src/a.rs", 3, 1, "" },
		{ "B.cs(2,3): error CS1002: ; expected", "B.cs", 2, 3, "error CS1002: ; expected" }, { "a.odin(4:9) Syntax", "a.odin", 4, 9, "Syntax" },
		{ "D:\\a\\1\\x.c:7: bad", "D:\\a\\1\\x.c", 7, 1, "bad" }, { "  at A.B() in C:\\s\\T.cs:line 20", "C:\\s\\T.cs", 20, 1, "" },
		{ "no place: 12 (3)", NULL, 0, 0, NULL }, { "x.c:0: none", NULL, 0, 0, NULL }, { "", NULL, 0, 0, NULL } };
	for (size_t i = 0; i < sizeof t / sizeof *t; i++) {
		Place p;
		size_t at = 0, n = strlen(t[i].s);
		int r = tools_place(t[i].s, n, &at, &p);
		if (r != !!t[i].path || (r && (p.z - p.a != strlen(t[i].path) || memcmp(t[i].s + p.a, t[i].path, p.z - p.a) || p.line != t[i].line
		                               || p.col != t[i].col || strcmp(t[i].s + p.msg, t[i].msg)))) {
			fprintf(stderr, "places: %s\n", t[i].s);
			exit(1);
		}
		CHECK(!r || !tools_place(t[i].s, n, &at, &p));
	}
}

int main(void)
{
	places();
	char dir[] = "/tmp/tools_makeXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	FILE *f = fopen("a.c", "w");
	CHECK(f && fputs("int a;\nint b;\nint c;\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("B.cs", "w")) && fputs("class B {\n  int x;\n}\n", f) >= 0 && !fclose(f));
	/* a drive letter's colon is part of the path (C:\x on Windows; a
	   directory named C: here) */
	CHECK(!mkdir("C:", 0700) && (f = fopen("C:/d.c", "w")) && fputs("x\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("other.txt", "w")) && fputs("x\n", f) >= 0 && !fclose(f));
	CHECK(!core_open(&e, "other.txt"));

	CHECK(tools_qf(&e, 1) == -1 && strstr(e.msg, "E42"));
	CHECK(tools_make(&e, NULL) == -1 && strstr(e.msg, "E471"));
	/* the errors, and lines that name none */
	CHECK(!tools_make(&e, "printf 'at 12:30:45 started\\nsee http://x.org:80/y\\nnot.c:1:1: missing\\n"
	                      "a.c:2:5: error: no\\n --> a.c:3\\nB.cs(2,3): error CS1002: ; expected\\nC:/d.c:1:1: drive\\n'; exit 2"));
	Buf *b = until("Compilation exited abnormally with code 2");
	CHECK(e.buf->path && !strcmp(e.buf->path, "other.txt"));    /* the cursor stays in its window */
	CHECK(lines_of(b) == 11);
	/* its window followed the output to the end, and it is read-only */
	CHECK(e.wins->next && e.wins->next->buf == b && e.wins->next->line == 10);
	CHECK(!core_win_goto(&e, 'j', 1));
	keys_input(&e, 'd', 0);
	keys_input(&e, 'd', 0);
	CHECK(strstr(e.msg, "E21") && lines_of(b) == 11 && !core_modified(b));
	/* every key that starts Insert mode: E21 and Normal mode, as Neovim
	   (nv_edit(), nv_Replace(), op_change(), n_opencmd());
	   gI starts it, then stop_arrow() refuses each key.  o, A or gI with
	   Enter, Tab or Backspace aborted once (PR 195's and PR 196's reviews) */
	size_t at = e.win->line, col = e.win->col;   /* column 0, where gI goes */
	for (const char *const *k = (const char *const[]){ "oxa\r", "Oxa\r", "A\rx\r", "i\r\x1b", "3A\r\x1b",
	                                                     "a", "I", "R\r", "S", "cc", "cw", "C", "s", "r\r", "gI\r\t\x7f\x1b", NULL }; *k; k++) {
		e.msg[0] = 0;
		for (const char *c = *k; *c; c++) keys_input(&e, *c, 0);
		CHECK(strstr(e.msg, "E21") && e.mode == MODE_NORMAL && lines_of(b) == 11 && !core_modified(b));
		CHECK(e.win->line == at && e.win->col == col);
	}
	/* block I and A with the cursor past the end ('virtualedit' block) pad
	   first, and so does A on a short top line: op_insert() stops at
	   u_save_cursor()'s E21 */
	for (const char *const *k = (const char *const[]){ "40l\x16kI", "40l\x16kA", "kkkk5|\x16j20|A", NULL }; *k; k++) {
		e.msg[0] = 0;
		for (const char *c = *k; *c; c++) keys_input(&e, *c, 0);
		size_t n;
		core_line(&e, e.win->line, &n);
		CHECK(strstr(e.msg, "E21") && e.mode == MODE_NORMAL && lines_of(b) == 11 && !core_modified(b) && (e.win->col < n || !e.win->col));
		CHECK(e.win->line == (**k == '4' ? 9 : 6) && e.win->col == (**k == '4' ? 0 : 9));   /* Neovim's, measured */
		keys_input(&e, 'G', 0);
		keys_input(&e, '0', 0);
	}
	/* stop_arrow() keeps refusing after a cursor key; a refused typed
	   character leaves the cursor; a refused linewise put stays on the last
	   line (do_put()'s goto end); s and cl on an empty line stop at the
	   empty change's E21 (Neovim's line and column, measured; the second
	   pass of PR 196's review) */
	static const int more[][9] = { { 'g', 'I', KEY_RIGHT, 'x', KEY_LEFT, 'y', '\r', KEY_ESC }, { 0x16, 'A', 'x', KEY_ESC },
	                               { 'y', 'y', 'p' }, { 'k', 's' }, { 'k', 'c', 'l' } };
	for (size_t i = 0; i < sizeof more / sizeof *more; i++) {
		e.msg[0] = 0;
		for (const int *c = more[i]; *c; c++) keys_input(&e, *c, 0);
		CHECK(strstr(e.msg, "E21") && e.mode == MODE_NORMAL && lines_of(b) == 11 && !core_modified(b));
		CHECK(e.win->line == (i < 3 ? 10 : 9) && e.win->col == 0);
		keys_input(&e, 'G', 0);
	}
	CHECK(!core_win_goto(&e, 'p', 1));

	/* ]q from the start: the first error, "(1 of 4)" */
	keys_input(&e, ']', 0);
	keys_input(&e, 'q', 0);
	CHECK(!strcmp(e.buf->path, "a.c") && e.win->line == 1 && e.win->col == 4 && strstr(e.msg, "(1 of 4): error: no"));
	CHECK(!tools_qf(&e, 1) && e.win->line == 2 && e.win->col == 0 && strstr(e.msg, "(2 of 4)"));
	CHECK(!tools_qf(&e, 1) && !strcmp(e.buf->path, "B.cs") && e.win->line == 1 && e.win->col == 2);
	CHECK(!tools_qf(&e, 1) && !strcmp(e.buf->path, "C:/d.c") && strstr(e.msg, "(4 of 4): drive"));
	CHECK(tools_qf(&e, 1) == -1 && strstr(e.msg, "E553"));
	for (const char *k = "3[q"; *k; k++) keys_input(&e, *k, 0);
	CHECK(!strcmp(e.buf->path, "a.c") && e.win->line == 1 && strstr(e.msg, "(1 of 4)"));
	/* the next error in the same file, changed and not saved: no reload,
	   no E37 (:cnext's buflist_getfile) */
	CHECK(!core_edit(&e, 0, 0, "int z;\n", 7) && !tools_qf(&e, 1));
	CHECK(strstr(e.msg, "(2 of 4)") && core_modified(e.buf) && core_lines(&e) == 4);
	CHECK(core_undo(&e, 0) >= 0 && !core_modified(e.buf));
	/* a count past the end goes as far as it can (qf_get_nth_entry) */
	CHECK(!tools_qf(&e, 5) && strstr(e.msg, "(4 of 4)"));
	CHECK(!tools_qf(&e, -1) && strstr(e.msg, "(3 of 4)"));

	/* Enter on the dotnet line of the make buffer opens it in the other window */
	CHECK(!core_win_goto(&e, 'j', 1) && e.buf == b);
	e.win->line = 7;     /* the command, a blank line, then the output: B.cs is its 6th line */
	CHECK(tools_key(&e, KEY_ENTER) && e.buf != b && !strcmp(e.buf->path, "B.cs") && e.win->line == 1);
	CHECK(!core_win_goto(&e, 'j', 1) && e.buf == b);
	e.win->line = 2;     /* a line that names no error: not taken */
	CHECK(!tools_key(&e, KEY_ENTER));
	CHECK(!core_win_goto(&e, 'p', 1));

	/* the one it replaces is stopped, and what it still says is not shown */
	/* asked for from a zoomed window, its output is seen; a write's is not */
	int h = e.win->h;
	core_zoom(&e);
	tools_written(&e, e.buf);
	CHECK(e.win->h > h);
	CHECK(!tools_make(&e, "sleep 5"));
	CHECK(e.win->h == h);
	CHECK(!tools_make(&e, "echo x >> runs; wc -l < runs"));
	b = until("Compilation finished");
	CHECK(lines_of(b) == 5 && runs() == 1);
	/* a write runs it again, on an emptied buffer and list */
	CHECK(!core_edit_file(&e, "other.txt", 0) && !core_write(&e, e.buf, 0));
	b = until("Compilation finished");
	CHECK(lines_of(b) == 5 && runs() == 2);    /* the old output went */
	for (int i = 0; i < 30; i++) loop_once(10);    /* sleep's end, if it came, said nothing */
	CHECK(lines_of(b) == 5);
	CHECK(tools_qf(&e, 1) == -1 && strstr(e.msg, "E42"));
	/* not once its window is closed */
	CHECK(!core_win_goto(&e, 'j', 1) && e.buf == b && !core_close(&e, 0));
	CHECK(!core_write(&e, e.buf, 0));
	for (int i = 0; i < 30; i++) loop_once(10);
	CHECK(runs() == 2);

	/* a CR LF's CR is not the message's, and an unended last line counts */
	CHECK(!tools_make(&e, "printf 'a.c:1:1: crlf\\r\\na.c:2:1: tail'"));
	b = until("Compilation finished");
	CHECK(!tools_qf(&e, 1) && strstr(e.msg, "(1 of 2): crlf") && e.msg[strlen(e.msg) - 1] == 'f');
	CHECK(!tools_qf(&e, 1) && strstr(e.msg, "(2 of 2): tail"));

	/* a list without its buffer (a build's errors): no window, nothing
	   opened, ]q goes through it */
	size_t nwin = 0, was = 0;
	for (Win *w = e.wins; w; w = w->next) nwin++;
	const Buf *here = e.buf;
	tools_locs(&e, (LspLoc[]){ { .path = "a.c", .text = "one", .line = 1, .col = 2 }, { .path = "B.cs", .text = "two" } }, 2, 2);
	for (Win *w = e.wins; w; w = w->next) was++;
	CHECK(was == nwin && e.buf == here);
	CHECK(!tools_qf(&e, 2) && !strcmp(e.buf->path, "B.cs") && strstr(e.msg, "(2 of 2): two"));
	CHECK(!tools_qf(&e, -1) && !strcmp(e.buf->path, "a.c") && e.win->line == 1 && e.win->col == 2);
	/* and a write still runs the command again */
	CHECK(!core_write(&e, e.buf, 0));
	b = until("Compilation finished");
	CHECK(!tools_qf(&e, 1) && strstr(e.msg, "(1 of 2): crlf"));

	/* stderr shows too */
	CHECK(!tools_make(&e, "echo out; echo err >&2"));
	b = until("Compilation finished");
	CHECK(lines_of(b) == 6);

	/* :mak alone runs the last command again, through the keys; with a
	   range it is E481 */
	CHECK(!core_win_goto(&e, 'j', 1) && e.buf == b && !core_close(&e, 0));
	for (const char *k = ":mak\r"; *k; k++) keys_input(&e, *k, 0);
	b = until("Compilation finished");
	CHECK(lines_of(b) == 6 && e.wins->next);
	CHECK(!tools_make(&e, "echo x >> runs; wc -l < runs"));
	b = until("Compilation finished");
	for (const char *k = ":1make\r"; *k; k++) keys_input(&e, *k, 0);
	CHECK(strstr(e.msg, "E481") && runs() == 3);
	/* SPC cC runs it again; SPC cc offers it to edit (Emacs's compile) */
	for (const char *k = " cC"; *k; k++) keys_input(&e, *k, 0);
	b = until("Compilation finished");
	CHECK(runs() == 4);
	for (const char *k = " cc"; *k; k++) keys_input(&e, *k, 0);
	const char *last = "make echo x >> runs; wc -l < runs";
	CHECK(e.mode == MODE_CMDLINE && e.cmdlen == strlen(last) && !memcmp(e.cmd, last, e.cmdlen));
	keys_input(&e, KEY_ESC, 0);

	/* a .NET stack frame (dotnet test's failed test): " in path:line n" */
	CHECK(!tools_make(&e, "printf '   at A.T() in B.cs:line 3\\n'"));
	until("Compilation finished");
	CHECK(!tools_qf(&e, 1) && !strcmp(e.buf->path, "B.cs") && e.win->line == 2 && strstr(e.msg, "(1 of 1)"));

	/* c in an empty read-only buffer: op_change()'s u_save_cursor() E21 */
	CHECK(!core_edit_file(&e, "empty", 0) && lines_of(e.buf) == 1);
	e.buf->nomodifiable = 1;
	for (const char *const *k = (const char *const[]){ "cc", "vc", NULL }; *k; k++) {
		e.msg[0] = 0;
		for (const char *c = *k; *c; c++) keys_input(&e, *c, 0);
		CHECK(strstr(e.msg, "E21") && e.mode == MODE_NORMAL && !core_modified(e.buf));
	}

	char rm[64];
	snprintf(rm, sizeof rm, "rm -rf %s", dir);
	CHECK(!system(rm));
	core_free(&e);
	printf("test_tools_make: ok\n");
	return 0;
}
