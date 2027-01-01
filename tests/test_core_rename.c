/* core_buf_rename (core.h): the buffer of a file the file manager moved
   takes its new name with its watch, journal, language server, folds and
   branch, and is refused a name another buffer has. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "file.h"
#include "git.h"
#include "loop.h"
#include "lsp.h"
#include "text.h"

static Editor e;

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}

/* path's journal as a crash leaves it: 1 a text to recover, 0 none */
static int left(const char *path)
{
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	int r = journal_open(path, &j, &t, &st, &id);
	text_free(t);
	journal_close(j);
	return r;
}

int main(void)
{
	static const char *const argv[] = { "sleep", "60", NULL }, *const roots[] = { NULL };
	static const LspServer table[] = { { "text", "text", argv, roots, 0 }, { NULL, NULL, NULL, NULL, 0 } };
	char dir[] = "/tmp/core_renameXXXXXX";
	int st;
	CHECK(mkdtemp(dir) && !chdir(dir) && !setenv("HOME", dir, 1) && !setenv("XDG_STATE_HOME", dir, 1));
	lsp_servers = table;
	put("a.nix", "{\n  a = {\n    b = 1;\n  };\n}\n"), put("other", "o\n");
	CHECK(!system("mkdir repo && git init -q -b main repo && cp a.nix repo/a.txt"));

	/* a crashed session's unsaved text under the new name is of another
	   file: gone, and an unchanged buffer leaves none itself */
	fflush(stdout);
	pid_t p = fork();
	if (!p) {
		Journal *j;
		Text *t, *x = text_new("x\n", 2);
		unsigned state;
		FileId id = { 0 };
		CHECK(!journal_open("repo/a.txt", &j, &t, &state, &id) && !journal_base(j, x, 0, &id) && !journal_edit(j, 0, 0, "y", 1, 0));
		_exit(0);
	}
	CHECK(waitpid(p, &st, 0) == p && !st);
	fflush(stdout);
	if (!(p = fork())) {
		CHECK(!core_open(&e, "a.nix") && !core_buf_rename(&e, e.buf, "repo/a.txt"));
		_exit(0);
	}
	CHECK(waitpid(p, &st, 0) == p && !st && !left("repo/a.txt"));

	CHECK(!core_open(&e, "other"));
	CHECK(!core_edit_file(&e, "a.nix", 0));
	Buf *b = e.buf;
	CHECK(e.win->fold && !b->lsp && !git_branch(b));
	/* another buffer's name: refused, b as it was */
	CHECK(core_buf_rename(&e, b, "other") && !strcmp(b->path, "a.nix"));
	/* a copy in a repository, as a move to another file system makes */
	CHECK(!core_buf_rename(&e, b, "repo/a.txt") && !strcmp(b->path, "repo/a.txt"));
	CHECK(!e.win->fold && b->lsp && b->faces);
	for (int i = 0; i < 200 && !git_branch(b); i++) loop_once(20);
	CHECK(git_branch(b) && !strcmp(git_branch(b), "main"));
	/* unchanged, so :w takes the file there as its own */
	CHECK(!core_edit(&e, 0, 0, "x", 1) && !core_write(&e, b, 0));
	/* a change from outside shows */
	put("repo/a.txt", "outside\n");
	for (int i = 0; i < 200 && !text_has(b->text, 0, "outside\n", 8); i++) loop_once(20);
	CHECK(text_has(b->text, 0, "outside\n", 8));
	/* so does one the loop has not read before a move, of the file, as long
	   as it was, or of a longer and a shorter copy */
	for (int copy = 0; copy < 3; copy++) {
		const char *s = (const char *[]){ "unseen!\n", "unseen, a copy\n", "short\n" }[copy];
		put("repo/a.txt", s);
		CHECK(!system(copy ? "cp repo/a.txt b.txt" : "mv repo/a.txt b.txt") && !core_buf_rename(&e, b, "b.txt"));
		for (int i = 0; i < 100 && !text_has(b->text, 0, s, strlen(s)); i++) loop_once(20);
		CHECK(text_has(b->text, 0, s, strlen(s)) && !rename("b.txt", "repo/a.txt") && !core_buf_rename(&e, b, "repo/a.txt"));
	}
	/* one the buffer has not taken is still refused after a move, also by a
	   copy of the same length */
	CHECK(!core_edit(&e, 0, 0, "x", 1));
	put("repo/a.txt", "other\n");   /* as long as the last one */
	for (int i = 0; i < 200 && !b->changed; i++) loop_once(20);
	CHECK(b->changed && !system("cp repo/a.txt c.txt") && !core_buf_rename(&e, b, "c.txt"));
	CHECK(core_write(&e, b, 0));
	core_free(&e);
	return 0;
}
