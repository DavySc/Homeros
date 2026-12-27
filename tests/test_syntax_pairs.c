/* requirements (design/FEATURES.md): F1.14 */
/* Bracket pairs by level (grid.h's FACE_BRACKET_1 to 8), in one text of
   each way syntax.c reads a language: 1 to 8 under a bracket is its level,
   a blank anything else.  T-SQL's are test_tsql.c's. */
#include <string.h>
#include "check.h"
#include "grid.h"
#include "syntax.h"
#include "text.h"
#include "../src/syntax/index.h"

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
	/* the brackets open at a line's end are open on the next */
	{ "a.lean", "def f := (1 +\n  [2, (3)]\n  )", "         1      2   3 32   1" },
	/* Nix's ${ opens what its } closes */
	{ "a.nix", "{ a = \"${f (b)}\"; c = [ ]; }", "1          3 3        2 2  1" },
	/* a bracket left open ends with the block around it, where the grammar
	   parses the rest as one more call or not */
	{ "a.c", "int f() { int x = g(1, \n}\nint k(int a) { return (a); }",
	         "     11 1          2    1      1     1 1        2 2  1" },
	/* a closer too many is plain, and shifts nothing */
	{ "a.c", "void f() { ) g(1); }\nint a[1];\n", "      11 1    2 2  1      1 1" },
	{ "a.zig", "const a = f(.{ b[0], \"(\" }); // (\n", "           1 2  3 3      21" },
	{ "a.json", "{ \"(\": [1, {}], \"b\": [[]] }", "1      2   332       2332 1" },
	{ "a.dl", "p(x) :- q(x), { r([x]) }.", " 1 1     1 1  1  23 32 1" },
	/* Lean's anonymous constructors too, and s!'s braces keep their face */
	{ "a.lean", "#eval (\xe2\x9f\xa8[1], s!\"({f (x)})\"\xe2\x9f\xa9, {x}) -- (", "      12223 3         3 3   222  2 21" },
};

/* every line of this is cut short at every column (halves()) */
static const char half[] =
	"static int a[2] = { (1), 2 };\n"
	"int f(int x, char *s) {\n"
	"\tif (x > (2)) { return g(a[x], (h(1))); }\n"
	"\tfor (int i = 0; i < n[1]; i++) {\n"
	"\t\tswitch (s[i]) { case '(': p((1), \")\"); }\n"
	"\t}\n"
	"\treturn (int[]){ 1, 2 }[x];\n"
	"}\n"
	"struct S { int (*q)(void); } t = { f };\n"
	"int k(int b) { return (b); }\n";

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

/* While a line is half typed, a bracket's level still counts the brackets
   before it, so a pair keeps one colour whatever tree error recovery makes;
   read from the first line on and from a later one. */
static void halves(void)
{
	int cuts = 0;
	for (size_t c = 0; half[c]; c++) {
		if (half[c] == '\n') continue;
		char b[sizeof half];
		const char *e = strchr(half + c, '\n');
		size_t n = (size_t)sprintf(b, "%.*s%s", (int)c, half, e);
		Text *t = text_new(b, n);
		CHECK(t);
		Pairs p = { 0 };
		static unsigned char all[sizeof half];
		syntax_free(read_from("a.c", t, 0));
		memcpy(all, f, n);
		for (size_t i = 0; i < n; i++) {
			if (NVIM_FACE(f[i]) != FACE_PUNCTUATION_BRACKET) continue;
			unsigned char l = pairs_face(&p, (unsigned char)b[i]);
			if (f[i] != (l ? l : FACE_PUNCTUATION_BRACKET)) fprintf(stderr, "%s\nbyte %zu: face %d, want %d\n", b, i, f[i], l);
			CHECK(f[i] == (l ? l : FACE_PUNCTUATION_BRACKET));
		}
		for (size_t l = 1; l < text_lines(t); l++) {
			size_t a = text_line_start(t, l);
			Syntax *s = read_from("a.c", t, l);
			CHECK(!memcmp(f + a, all + a, n - a));
			/* and moved by a bracket typed above it, before the next
			   parse; and after it as a count from the first line */
			static const char sp[] = "                                       (";
			static unsigned char g[sizeof half];
			size_t r1, r2;
			CHECK(!text_insert(t, 0, sp, 40));
			syntax_edit(s, t, 0, 0, sp, 40);
			syntax_faces(s, a + 40, n + 40, f);
			CHECK(!memcmp(f, all + a, n - a));
			while (syntax_update(s, t, NULL, &r1, &r2) == 2) ;
			syntax_faces(s, a + 40, n + 40, g);
			syntax_faces(s, 0, n + 40, f);
			syntax_free(s);
			CHECK(!memcmp(g, f + a + 40, n - a));
			/* and the bracket deleted: the parse then starts at or past
			   where the last one's count did, and must not go on from it */
			s = read_from("a.c", t, l);
			CHECK(!text_delete(t, 0, 40));
			syntax_edit(s, t, 0, 40, "", 0);
			while (syntax_update(s, t, NULL, &r1, &r2) == 2) ;
			a = text_line_start(t, text_line_of(t, a + 40 < n ? a + 40 : n - 1));
			syntax_faces(s, a, n, g);
			syntax_free(s);
			CHECK(!memcmp(g, all + a, n - a));
		}
		text_free(t);
		cuts++;
	}
	printf("test_syntax_pairs: %d half-typed texts, every pair in one colour\n", cuts);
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
	halves();
	/* a window far into a long list, past the children pairs() reads,
	   into one with a bracket left open on the way, and into a list in it */
	static const char *const way[][2] = { { "2000,\n", "(1) };\n" }, { "[,\n", "(1) };\n" }, { "{\n", "(1) }};\n" } };
	for (int c = 0; c < 3; c++) {
		static char b[1 << 16];
		size_t n = (size_t)sprintf(b, "int a[] = {\n");
		for (int i = 0; i < 3000; i++) n += (size_t)(i == 2000 ? sprintf(b + n, "%s", way[c][0]) : sprintf(b + n, "%d,\n", i));
		size_t q = n;
		n += (size_t)sprintf(b + n, "%s", way[c][1]);
		Text *t = text_new(b, n);
		CHECK(t);
		size_t a = text_line_start(t, 2900);
		for (size_t l = 0; l <= 2900; l += 2900) {   /* scrolled there from the top, and opened there */
			Syntax *s = read_from("a.c", t, l);
			syntax_faces(s, a, n, f + a);
			syntax_free(s);
			CHECK(f[q] == FACE_BRACKET_2 + !!c && f[q + 2] == f[q] && f[n - 3] == FACE_BRACKET_1);
		}
		text_free(t);
	}
	printf("test_syntax_pairs: %zu texts' brackets by level, and a long list's end\n", sizeof cases / sizeof *cases);
	return 0;
}
