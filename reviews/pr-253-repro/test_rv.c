/* PR 253 review probes: prints what happens, checks nothing.
   cp to tests/test_rv.c; make test TESTS=rv */
#include <stdlib.h>
#include <unistd.h>
#include "grid.h"
#include "repl.h"
#include "bqn.h"
#include "session.h"

static const char *line(size_t l)
{
	static char t[256];
	size_t a = text_line_start(e.buf->text, l), z = text_line_start(e.buf->text, l + 1);
	t[text_read(e.buf->text, a, t, z - a < 255 ? z - a : 255)] = 0;
	return t;
}
static const char *pop(void)
{
	static char t[48];
	if (!e.pop) return "(no float)";
	t[text_read(e.pop->buf->text, 0, t, 40)] = 0;
	*strchrnul(t, '\n') = 0;
	return t;
}
static void put(const char *name, const char *s)
{
	FILE *f = fopen(name, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}
static void show(const char *what)
{
	printf("%-28s line %zu col %zu mode %d vis %d  [%s]  float: %s  msg: %s\n", what, e.win->line, e.win->col, e.mode, e.ks.visual, line(e.win->line), pop(), e.msg);
	e.msg[0] = 0;
	core_float(&e, NULL, 0, 0, NULL);
}

int main(void)
{
	char dir[] = "/tmp/rvXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	put("a.bqn", "aKb×c\n\n+ \\ \" ⋄ , ` \xff 𝕣 𝕤 𝕘 𝕗 𝕎 •\n");
	put("e.bqn", "");
	put("r.rkt", "#lang racket\n(+ 1 2)\n");
	put("t.txt", "× x\n");
	CHECK(!core_open(&e, "a.bqn"));
	type("fK"); show("fK");
	type("0rK"); show("0rK"); type("u");
	type("0f×K"); show("f×K");
	type("3K"); show("3K");
	type("\x1b" "0f×vK"); show("vK"); type("\x1b");
	type("0f×dK"); show("dK");
	type("jK"); show("empty line K");
	type("j0");
	for (int i = 0; i < 13; i++) { type("K"); show("glyph K"); type("w"); }
	type("ggqa igtranspose\n\x1bq"); show("recorded");
	type("@a"); show("@a");
	type("u"); show("u");
	type("u"); show("u");
	type("0 igtranspose\nxy\x1bj."); show("pick then j.");
	type("gg0 ig\x1b"); show("picker Esc");
	type(" ig"); type("zzzzqq\n"); show("no match Enter"); type("\x1b\x1b");
	show("after");
	type("A ig\x1b"); show("Insert SPC i g");
	type("v ig"); show("Visual SPC i g"); type("\x1b\x1b\x1b");
	CHECK(!core_edit_file(&e, "e.bqn", 1));
	type("K"); show("empty file K");
	type(" igpi\n\x1b"); show("empty file pick pi");
	CHECK(!core_edit_file(&e, "r.rkt", 1));
	printf("racket: repl_key K %d bqn_buf %d\n", repl_key(&e, 'K'), bqn_buf(e.buf));
	type("jlK"); show("racket K");
	CHECK(!core_edit_file(&e, "t.txt", 1));
	printf("txt: repl_key K %d bqn_buf %d\n", repl_key(&e, 'K'), bqn_buf(e.buf));
	type("K"); show("txt K");
	/* the session */
	CHECK(!core_edit_file(&e, "a.bqn", 1));
	type("ggdGi1+1\x1b");
	keys_input(&e, KEY_F5, 0);
	until("2\n   \n");
	CHECK(!core_win_goto(&e, 'j', 1));
	printf("session: bqn_buf %d\n", bqn_buf(e.buf));
	type("G igtable\n⟜\x1bK"); show("session pick+K");
	return 0;
}
