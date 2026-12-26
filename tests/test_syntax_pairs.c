/* requirements (design/FEATURES.md): F1.14 */
/* Bracket pairs by level (grid.h's FACE_BRACKET_1 to 8), in one text of
   each way syntax.c reads a language: 1 to 8 under a bracket is its level,
   a blank anything else.  T-SQL's are test_tsql.c's. */
#include <string.h>
#include "check.h"
#include "grid.h"
#include "syntax.h"
#include "text.h"

static const char *const cases[][3] = {
	/* tree-sitter: none in a string or a comment, nor C++'s < > */
	{ "a.c", "int f(int a[2]) { return g((a[0]), \"(\", '{'); /* ( */ }",
	         "     1     2 21 1         23 4 43          2          1" },
	{ "a.cc", "std::vector<int> v{f({1})};", "                  1 23 321" },
	{ "a.cs", "class A { int[] F() => new[] { G(1) }; }", "        1    22  22       22 2  3 3 2  1" },
	{ "a.lua", "f({ a[1], '(' }) -- (", " 12  3 3      21" },
	{ "a.rs", "fn f(a: &[u8]) { g!((1)); }", "    1    2  21 1   23 32  1" },
	{ "a.nix", "{ a = [ (f { }) ]; }", "1     2 3  4 43 2  1" },
	{ "a.rkt", "(define (f x) [g \"(\" x])", "1       2   2 2       21" },
	{ "a.odin", "package a\nf :: proc() { g(a[0]) }", "                   11 1  2 3 32 1" },
	{ "a.go", "func f(a []int) { g(a[0], T{1}, \"(\") }", "      1  22   1 1  2 3 3   3 3     2 1" },
	/* a language in another starts from its own first level; a link's keep
	   Markdown's */
	{ "a.md", "[a](b)\n```c\nint a[(1)];\n```\n", "                 12 21" },
	/* a closer too many is plain, and shifts nothing */
	{ "a.c", "void f() { ) g(1); }\nint a[1];\n", "      11 1    2 2  1      1 1" },
	{ "a.zig", "const a = f(.{ b[0], \"(\" }); // (\n", "           1 2  3 3      21" },
	{ "a.json", "{ \"(\": [1, {}], \"b\": [[]] }", "1      2   332       2332 1" },
	{ "a.dl", "p(x) :- q(x), { r([x]) }.", " 1 1     1 1  1  23 32 1" },
	/* Lean's anonymous constructors too, and s!'s braces keep their face */
	{ "a.lean", "#eval (\xe2\x9f\xa8[1], s!\"({f (x)})\"\xe2\x9f\xa9, {x}) -- (", "      12223 3         3 3   222  2 21" },
};

static unsigned char f[1 << 17];
static char got[256];

/* a syntax of t, its first parse done, and the faces from line l on into f,
   a window's as the core asks */
static Syntax *read_from(const char *path, const Text *t, size_t l)
{
	Syntax *s = syntax_open(path, t);
	size_t r1, r2, n = text_len(t), a = text_line_start(t, l);
	CHECK(s);
	syntax_faces(s, a, n, f + a);
	while (syntax_update(s, t, NULL, &r1, &r2) == 2) ;
	syntax_faces(s, a, n, f + a);
	return s;
}

/* the first n faces in f are the levels in want */
static void levels(const char *const *c, size_t n, const char *want)
{
	size_t k = 0;
	for (size_t j = 0; j < n; j++) {
		got[j] = BRACKET(f[j]) ? (char)('1' + f[j] - FACE_BRACKET_1) : ' ';
		if (got[j] != ' ') k = j + 1;
	}
	got[k] = 0;
	if (strcmp(got, want)) fprintf(stderr, "%s\n%s\nwant %s\ngot  %s\n", c[0], c[1], want, got);
	CHECK(!strcmp(got, want));
}

int main(void)
{
	for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
		size_t n = strlen(cases[i][1]), k = strlen(cases[i][2]) - 1;
		Text *t = text_new(cases[i][1], n);
		CHECK(t && !text_insert(t, n, "\n", 1));
		Syntax *s = read_from(cases[i][0], t, 0);
		levels(cases[i], n, cases[i][2]);
		/* a key before the last bracket: the frame before the next parse */
		char want[256];
		sprintf(want, "%.*s %s", (int)k, cases[i][2], cases[i][2] + k);
		CHECK(!text_insert(t, k, " ", 1));
		syntax_edit(s, t, k, 0, " ", 1);
		syntax_faces(s, 0, n + 1, f);
		levels(cases[i], n + 1, want);
		syntax_free(s);
		text_free(t);
	}
	/* a window far into a long list, past the children faces_pairs reads */
	static char b[1 << 16];
	size_t n = (size_t)sprintf(b, "int a[] = {\n");
	for (int i = 0; i < 3000; i++) n += (size_t)sprintf(b + n, "%d,\n", i);
	n += (size_t)sprintf(b + n, "(1) };\n");
	Text *t = text_new(b, n);
	CHECK(t);
	syntax_free(read_from("a.c", t, 2900));
	CHECK(f[n - 7] == FACE_BRACKET_2 && f[n - 5] == FACE_BRACKET_2 && f[n - 3] == FACE_BRACKET_1);
	text_free(t);
	printf("test_syntax_pairs: %zu texts' brackets by level, and a long list's end\n", sizeof cases / sizeof *cases);
	return 0;
}
