/* Lean's abbreviations (snip.c, package 19).  Replays the cases
   src/snip/conform/abbrev.py recorded from its model of VS Code's Lean
   extension (src/snip/conform/abbrev.txt): keys typed at the end of a line
   of a .lean buffer, one at a time as main.c feeds them, and after each the
   line and the cursor's byte must match; then again as typeahead (main.c's
   pending: a paste, fast typing), which must change nothing.  Then the
   underline: over the abbreviation being typed, gone once it is replaced;
   and what the random cases do not reach: a repeat and a macro, the other
   keys that leave Insert mode, a second buffer, more than fit, a change
   that comes between keys, a text past the longest abbreviation, the
   popup of a server (a fake one) closed by Tab. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keyname.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "snip.h"

static Editor e;

static void feed(int k, int pending) { if (e.ks.pending || !snip_key(&e, k, pending)) keys_feed(&e, k, pending); }   /* as main.c */

static void type(const char *k) { while (*k) feed(test_key(&k), 0); }

static void start_in(const char *path, const char *line)
{
	static int open;
	if (open) core_free(&e);
	memset(&e, 0, sizeof e), open = 1;
	CHECK(!core_open(&e, path));
	CHECK(!core_edit(&e, 0, 0, line, strlen(line)));
	feed('A', 0);
}

static void start(const char *line) { start_in("/tmp/homeros-abbrev.lean", line); }

/* the text of row 0's underlined cells, drawn as the core draws them */
static const char *underlined(void)
{
	static Grid g;
	static char b[64];
	size_t n = 0;
	CHECK(!grid_resize(&g, 5, 30));
	core_update(&e);
	core_draw(&e, NULL, &g);
	for (int c = 0; c < g.cols; c++)
		if (g.c[c].ul == FACE_MARKUP_UNDERLINE) memcpy(b + n, grid_text(&g.c[c]), g.c[c].len), n += g.c[c].len;
	b[n] = 0;
	return b;
}

static const char *line_at(size_t i)
{
	static char b[4096];
	size_t n;
	const unsigned char *l = core_line(&e, i, &n);
	CHECK(n < sizeof b);
	memcpy(b, l, n), b[n] = 0;
	return b;
}

static const char *line(void) { return line_at(0); }

/* the float's text (core_float), without the line end its buffer adds */
static const char *pop(void)
{
	static char b[1024];
	CHECK(e.pop);
	size_t n = text_read(e.pop->buf->text, 0, b, sizeof b);
	CHECK(n && n < sizeof b && b[n - 1] == '\n');
	b[n - 1] = 0;
	return b;
}

/* a fake Lean server: completion offers "alphabet" */
static const char fake[] =
	"import sys, json\n"
	"r, w = sys.stdin.buffer, sys.stdout.buffer\n"
	"opens = 0\n"
	"while True:\n"
	"    n = 0\n"
	"    while True:\n"
	"        l = r.readline()\n"
	"        if not l: sys.exit()\n"
	"        if l.strip() == b'': break\n"
	"        if l.lower().startswith(b'content-length:'): n = int(l.split(b':')[1])\n"
	"    m = json.loads(r.read(n))\n"
	"    opens += m.get('method') == 'textDocument/didOpen'\n"
	"    if 'id' not in m or 'method' not in m: continue\n"
	"    x = {'initialize': {'capabilities': {'completionProvider': {}}},\n"
	"         'textDocument/completion': {'isIncomplete': False, 'items': [{'label': 'alphabet%d' % opens}]}}.get(m['method'])\n"
	"    b = json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': x}).encode()\n"
	"    w.write(b'Content-Length: %d\\r\\n\\r\\n' % len(b) + b); w.flush()\n";

/* the cases of file path, each key with pending; how many keys */
static int replay(const char *path, int pending)
{
	FILE *f = fopen(path, "r");
	CHECK(f);
	char s[8192];
	int cases = 0, keys = 0;
	while (fgets(s, sizeof s, f)) {
		s[strcspn(s, "\n")] = 0;
		if (!strncmp(s, "case\t", 5)) { start(s + 5), cases++; continue; }
		char *col = strchr(s, '\t'), *want = col ? strchr(col + 1, '\t') : NULL;
		CHECK(want);
		*col = *want = 0;
		const char *k = s;
		feed(test_key(&k), pending), keys++;
		if (strcmp(line(), want + 1) || e.win->col != strtoul(col + 1, NULL, 10)) {
			fprintf(stderr, "test_snip_abbrev: case %d (pending %d), after %s: \"%s\" col %zu, want \"%s\" col %s\n",
			        cases, pending, s, line(), e.win->col, want + 1, col + 1);
			exit(1);
		}
	}
	fclose(f);
	return keys;
}

int main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : "src/snip/conform/abbrev.txt";
	/* no real server (a Lean on PATH), until the fake one below */
	static const LspServer none[] = { { 0 } };
	lsp_servers = none;
	int keys = replay(path, 0);
	CHECK(replay(path, 1) == keys);
	/* the underline over "\alp" (with its '\'), none once replaced */
	start("x ");
	feed('\\', 0), feed('a', 0), feed('l', 0), feed('p', 0);
	CHECK(!strcmp(underlined(), "\\alp"));
	feed(KEY_TAB, 0);
	CHECK(!strcmp(line(), "x α") && !*underlined());
	/* the cursor before the '\' replaces it at once; a deleted '\' ends
	   it; a '\' in a file that is not Lean starts none */
	start("x ");
	type("\\alp<Left><Left><Left><Left>");
	CHECK(!strcmp(line(), "x \\alp"));
	type("<Left>");
	CHECK(!strcmp(line(), "x α"));
	start("");
	type("\\<BS>ab");
	CHECK(!*underlined());
	type("<BS><BS>\\<BS><Tab>");
	CHECK(*line());   /* Tab typed, not taken to convert */
	start_in("/tmp/homeros-abbrev.sql", "");
	type("\\alpha ");
	CHECK(!strcmp(line(), "\\alpha "));
	/* a repeat and a macro give what the keys gave */
	start("ab\ncd\nef\n");
	type("<Esc>A \\to x<Esc>j.j.");
	CHECK(!strcmp(line_at(1), "cd → x") && !strcmp(line_at(2), "ef → x"));
	start("ab\ncd\nef\n");
	type("<Esc>A f \\<>a<Esc>j.");
	CHECK(!strcmp(line_at(1), "cd f ⟨a⟩"));
	start("ab\ncd\nef\n");
	type("<Esc>0jcw\\al<Esc>j.");
	CHECK(!strcmp(line_at(1), "∀") && !strcmp(line_at(2), "∀"));
	start("ab\ncd\nef\n");
	type("<Esc>qqA \\to x<Esc>jq@q");
	CHECK(!strcmp(line_at(1), "cd → x"));
	/* Ctrl-C converts as Esc does, before the cursor steps back; so does
	   Ctrl-O, as Insert mode is left */
	start("");
	type("\\al<C-c>");
	CHECK(!strcmp(line(), "∀") && e.win->col == 0);
	start("");
	type("\\al<C-o>0");
	CHECK(!strcmp(line(), "∀"));
	/* a repeat's Esc converts before the cursor steps back, onto the symbol */
	start("ab\ncd\n");
	type("<Esc>A \\al<Esc>j.");
	CHECK(!strcmp(line_at(1), "cd ∀") && e.win->col == 3);
	/* the underline is the oldest's: a '\\' put right before one from
	   outside the keys starts a second, the cursor between them */
	start("");
	type("\\a");
	CHECK(!core_edit(&e, 0, 0, "\\", 1));
	e.win->col = 1;
	snip_after(&e);
	CHECK(!strcmp(underlined(), "\\a"));
	/* keys is told of the text a conversion changed between its keys (a
	   <Del> at a line's end otherwise joins what is no longer there) */
	start("");
	type("<Esc>o\\f<Del><C-c>");
	CHECK(!strcmp(line_at(0), "") && !strcmp(line_at(1), "‹"));
	start("");
	type("<Esc>o\\f<Del><Esc>3.");
	for (int i = 1; i <= 4; i++) CHECK(!strcmp(line_at(i), "‹"));
	/* Replace mode keeps none (VS Code has none; keys' Replace state holds
	   what it overtyped): a counted repeat of it stays as Vim types it */
	start("abc");
	type("<Esc>0R\\to x<Esc>");
	CHECK(!strcmp(line(), "\\to x"));
	start("");
	type("<Esc>R<CR>\\r<Del><Esc>2.");
	CHECK(!strcmp(line_at(1), "\\") && !strcmp(line_at(2), "\\r"));   /* as in a .txt buffer */
	/* past the longest abbreviation: the start that names one converts
	   (abbrev.py's result) */
	start("");
	type("\\a<Left>xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx<Tab>");
	CHECK(!strcmp(line(), "×xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxa") && e.win->col == 44);
	start("");
	type("\\a<Left>xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx<Right>y");
	CHECK(!strcmp(line(), "×xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxay") && e.win->col == 45);
	/* a change between keys (a server's edit, autoread) inside a finished
	   one makes it unfinished again (processChange): it stays as typed */
	start("");
	type("\\alp");
	CHECK(!core_edit(&e, 4, 0, " ", 1) && !core_edit(&e, 2, 0, "x", 1));
	type("<Left>");
	CHECK(!strcmp(line(), "\\axlp "));
	/* more '\' than are tracked at once (changes between keys): the
	   oldest is dropped */
	start("");
	for (int i = 0; i < 6; i++) CHECK(!core_edit(&e, 0, 0, "\\", 1));
	type("a");
	/* another buffer's change moves nothing here; in it Tab is a Tab and
	   this one's are dropped, not written there */
	char dir[] = "/tmp/homeros-abbrevXXXXXX", a[64], b[64];
	CHECK(mkdtemp(dir));
	snprintf(a, sizeof a, "%s/a.lean", dir), snprintf(b, sizeof b, "%s/b.lean", dir);
	start_in(a, "");
	type("\\al");
	CHECK(!core_edit_file(&e, b, 1) && !core_edit(&e, 0, 0, "abcdef", 6));
	CHECK(!core_edit_file(&e, a, 1));
	type("<Tab>");
	CHECK(!strcmp(line(), "∀"));
	type("\\al");
	CHECK(!core_edit_file(&e, b, 1));
	e.win->col = 6;
	type("<Tab>");
	CHECK(!strncmp(line(), "abcdef", 6) && strcmp(line(), "abcdef"));
	/* Esc there converts none of the other buffer's in this one (where its
	   place holds "xx", which would become "×x") */
	CHECK(!core_edit(&e, 0, 0, "xxxxxxxxxxxx", 12));
	char was[64];
	snprintf(was, sizeof was, "%s", line());
	CHECK(!core_edit_file(&e, a, 1));
	type("\\al");
	CHECK(!core_edit_file(&e, b, 1));
	type("<Esc>");
	CHECK(!strcmp(line(), was));
	/* lean.nvim's local leader keys, in a Lean file only: \\ says how to
	   type each symbol at the cursor, as VS Code's hover (every symbol
	   the text starts with, the table's order), in a float; elsewhere \
	   does nothing (Vim's) and r replaces */
	start("q→y");
	type("<Esc>0l");
	keys_input(&e, '\\', 0), keys_input(&e, '\\', 0);
	CHECK(!strcmp(pop(), "Type → using \\r or \\imp or \\-> or \\to or \\r- or \\rightarrow"));
	start("⋂₀");   /* ⋂ too, first, as the table has it first */
	type("<Esc>0");
	keys_input(&e, '\\', 0), keys_input(&e, '\\', 0);
	CHECK(!strcmp(pop(), "Type ⋂ using \\I or \\Inter or \\bInter or \\bigcap\n\nType ⋂₀ using \\I0 or \\sInter"));
	start("q");
	type("<Esc>0");
	keys_input(&e, '\\', 0), keys_input(&e, '\\', 0);
	CHECK(!e.pop);   /* VS Code shows no hover */
	start_in("/tmp/homeros-abbrev.txt", "ab");
	type("<Esc>0");
	keys_input(&e, '\\', 0), keys_input(&e, 'r', 0), keys_input(&e, 'x', 0);
	CHECK(!strcmp(line(), "xb"));
	/* Tab closes a server's popup as it converts */
	char root[80];
	snprintf(root, sizeof root, "%s/lakefile.lean", dir);
	FILE *f = fopen(root, "w");
	CHECK(f && !fclose(f));
	static const char *const sargv[] = { "python3", "-c", fake, NULL }, *const roots[] = { "lakefile.lean", NULL };
	static const LspServer table[] = { { "lean", "lean4", sargv, roots, 0 }, { 0 } };
	lsp_servers = table;
	snprintf(a, sizeof a, "%s/c.lean", dir);
	start_in(a, "");
	type("\\alp");
	for (int i = 0; i < 1000 && !e.pum; i++) loop_once(10), type("<BS>p");
	CHECK(e.pum);
	type("<Tab>");
	CHECK(!strcmp(line(), "α") && !e.pum);
	/* \r (lean.nvim's restart file): the server is told of the file again */
	type("<Esc>");
	keys_input(&e, '\\', 0), keys_input(&e, 'r', 0);
	type("a al");
	for (int i = 0; i < 1000 && !(e.pum && !strcmp(e.pum[0].word, "alphabet2")); i++) loop_once(10), type("<BS>l");
	CHECK(e.pum && !strcmp(e.pum[0].word, "alphabet2"));
	printf("test_snip_abbrev: %d keys as VS Code's Lean extension, typed and as typeahead\n", keys);
	core_free(&e);
	return 0;
}
