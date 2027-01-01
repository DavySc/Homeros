/* requirements (design/FEATURES.md): F5.2 F5.8 F5.9 F5.12 */
/* SPC m m, m g, m b and :CMake (tools.h): each step of
   tests/test_tools_cmake.txt runs what Davy's my-nvim runs there (recorded
   by tests/test_tools_cmake.lua), in the same directory, through stand-ins
   for cmake and the compilers that log how they were called; then real
   cmake, ninja and g++ build a project and a file, their errors (a CMake
   one relative to the project) the quickfix list. */
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "grid.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "str.h"
#include "text.h"
#include "tools.h"

static Editor e;
static char T[PATH_MAX], path[3 * PATH_MAX];

static void put(const char *f, const char *s)
{
	char c[2 * PATH_MAX];
	snprintf(c, sizeof c, "/bin/mkdir -p \"$(/usr/bin/dirname \"%s\")\"", f);
	CHECK(!system(c));
	FILE *o = fopen(f, "w");
	CHECK(o && fputs(s, o) >= 0 && !fclose(o));
}

static void feed(const char *k) { for (; *k; k++) keys_input(&e, *k, 0); }

/* s with T as $T into out (600 bytes) */
static void norm(char *out, const char *s)
{
	*out = 0;
	for (const char *t; (t = strstr(s, T)); s = t + strlen(T)) strcat(strncat(out, s, (size_t)(t - s)), "$T");
	strncat(out, s, 599 - strlen(out));
}

/* the log's lines, normalized, with a compiler's output file or the
   program run from it as OUT */
static int logged(char l[][512], int max)
{
	char lp[PATH_MAX + 8];
	snprintf(lp, sizeof lp, "%s/log", T);
	FILE *f = fopen(lp, "r");
	int n = 0;
	for (char s[512], m[600]; f && n < max && fgets(s, sizeof s, f); n++) {
		s[strcspn(s, "\n")] = 0;
		char *o = strstr(s, " -o ");
		if (o) strcpy(o + 4, "OUT");
		else if (strstr(s, "/homeros/cpp/")) strcpy(strchr(s, '|') + 1, "OUT");
		norm(m, s);
		snprintf(l[n], 512, "%.511s", m);
	}
	if (f) fclose(f);
	return n;
}

/* the picker is open: it draws over the windows; what it draws, one
   byte a cell ('?' past ASCII), into shown */
static char shown[24 * 80 + 1];
static int picking(void)
{
	static Grid g;
	Cell blank;
	int k = 0;
	CHECK(!grid_resize(&g, e.rows, e.cols) && e.rows * e.cols < (int)sizeof shown);
	blank = g.c[0];
	tools_draw(&e, &g);
	for (int i = 0; i < e.rows * e.cols; i++) {
		shown[i] = g.c[i].len == 1 ? (char)g.c[i].ch[0] : '?';
		k |= !grid_cell_eq(&g.c[i], &blank);
	}
	shown[e.rows * e.cols] = 0;
	return k;
}

/* runs the loop until the make buffer's last line is s */
static void until(const char *s)
{
	for (int i = 0; i < 6000; i++) {
		for (Win *w = e.wins; w; w = w->next)
			if (w->buf->nonumber) {
				size_t n = text_len(w->buf->text), k = strlen(s);
				char t[256];
				if (n > k && k < sizeof t - 1 && (text_read(w->buf->text, n - k - 1, t, k + 1), !memcmp(t, s, k))) return;
			}
		loop_once(10);
	}
	printf("never: %s (%s)\n", s, e.msg);
	CHECK(!"the make buffer never ended in the line expected");
}

/* the make buffer holds s */
static int has(const char *s)
{
	for (Win *w = e.wins; w; w = w->next)
		if (w->buf->nonumber) {
			size_t n = text_len(w->buf->text);
			char *t = malloc(n + 1);
			CHECK(t && text_read(w->buf->text, 0, t, n) == n);
			t[n] = 0;
			int k = strstr(t, s) != NULL;
			free(t);
			return k;
		}
	return 0;
}

/* Zig's SPC m m, r, t and n: each key runs, in the directory it should,
   what Neovim's compiler/zig_build.vim and zig_test.vim (a project) or
   Doom's zig-mode (a file alone) run, through a stand-in zig that logs its
   arguments and directory; SPC m n the test the cursor is in, from each
   line of a file of tests as zig fmt lays them out.  Real zig runs in
   tests/flow_zig.txt. */

/* the log's lines joined by " / ", once n lines are there (or 5 s
   passed) and the editor is idle; then the log goes */
static const char *zlogged(int n)
{
	static char out[2048];
	char l[8][512];
	for (int i = 0; i < 500 && logged(l, 8) < n; i++) loop_once(10);
	for (int i = 0; i < 20; i++) loop_once(10);
	*out = 0;
	for (int i = 0, m = logged(l, 8); i < m; i++) strcat(strcat(out, i ? " / " : ""), l[i]);
	snprintf(path, sizeof path, "%s/log", T);
	remove(path);
	return out;
}

/* key in file f gives log want (n lines) */
static void zkey(const char *f, const char *key, int n, const char *want)
{
	CHECK(!core_edit_file(&e, f, 0));
	feed(key);
	const char *got = zlogged(n);
	if (strcmp(got, want)) fprintf(stderr, "%s %s: %s\n   not %s (%s)\n", f, key, got, want, e.msg);
	CHECK(!strcmp(got, want));
}

static const char ztests[] =
	"const std = @import(\"std\");\n"                  /* 1 */
	"\n"
	"test \"one\" {\n"                                 /* 3 */
	"    if (true) {\n"
	"        try std.testing.expect(true);\n"
	"    }\n"                                          /* 6: a } deeper than the test's */
	"}\n"                                              /* 7 */
	"\n"                                               /* 8: between */
	"fn two() void {}\n"                               /* 9 */
	"\n"
	"test two {\n"                                     /* 11: a decltest */
	"    two();\n"
	"}\n"
	"\n"
	"const S = struct {\n"                             /* 15 */
	"    test \"inner \\\"q\\\"\" {\n"                 /* 16 */
	"        try std.testing.expect(true);\n"
	"    }\n"                                          /* 18 */
	"    fn f() void {}\n"                             /* 19: in S, after the test */
	"};\n"
	"\n"
	"test {\n"                                         /* 22 */
	"    _ = S;\n"
	"}\n"
	"test \"c\" { // why\r\n"                          /* 25: a comment after {, a CRLF line */
	"    _ = 1;\r\n"
	"}\r\n"
	"test \"e\" {}\n"                                  /* 28: a test of one line */
	"const z = 1;\n"                                  /* 29: after it */
	"test \"a\\tb\" {\n"                               /* 30: an escape zig reads as a tab */
	"}\n";

static void zig_keys(void)
{
	char p[PATH_MAX + 32];
	CHECK(!chdir(T));
	put("zbin/zig", "#!/bin/sh\n[ \"$1\" = version ] && echo 0.17.1 && exit\necho \"$PWD|$*\" | sed 's|-femit-bin=.*|-femit-bin=OUT|' >> \"$T/log\"\n"
	                "for a; do case \"$a\" in -femit-bin=*) printf '#!/bin/sh\\necho \"$PWD|ran$*\" >> \"$T/log\"\\n' > \"${a#-femit-bin=}\"; chmod +x \"${a#-femit-bin=}\";; esac; done\n");
	CHECK(!chmod("zbin/zig", 0755));
	snprintf(p, sizeof p, "%s/zbin:/bin:/usr/bin", T);
	setenv("PATH", p, 1);
	zlogged(0);   /* the C# part's log gone; its last key left dotnet's runs on (net), so zig's run must turn them off */

	/* a project: its root, the nearest build.zig; SPC m r runs zig build run on its terminal */
	put("zp/build.zig", "");
	put("zp/src/a.zig", ztests);
	zkey("zp/src/a.zig", " mm", 1, "$T/zp|build");
	zkey("zp/src/a.zig", " mt", 1, "$T/zp|build test");
	zkey("zp/src/a.zig", " mr", 2, "$T/zp|build / $T/zp|build run");
	/* a file alone, after a run with arguments and a debugging one: built into its
	   scratch binary, then run alone, in its directory, its path quoted */
	put("it's/b.zig", "pub fn main() void {}\n");
	zkey("it's/b.zig", " mm", 1, "$T/it's|build-exe $T/it's/b.zig -femit-bin=OUT");
	feed(":CMake debug a b\r");   /* :CMake's, not zig's: it finds no CMake project, but leaves the next run debugged, with arguments */
	CHECK(!strcmp(zlogged(0), ""));
	zkey("it's/b.zig", " mr", 2, "$T/it's|build-exe $T/it's/b.zig -femit-bin=OUT / $T/it's|ran");
	zkey("it's/b.zig", " mt", 1, "$T/it's|test $T/it's/b.zig");
	/* the file is written first, as zig reads it from disk */
	CHECK(!core_edit_file(&e, "it's/b.zig", 0));
	feed("Oconst x = 1;\033");
	feed(" mm");
	zlogged(1);
	FILE *f = fopen("it's/b.zig", "r");
	char l[64];
	CHECK(f && fgets(l, sizeof l, f) && !strcmp(l, "const x = 1;\n") && !fclose(f));

	/* SPC m n from every line: the test the cursor is in; "!" a name zig would read otherwise */
	static const char *const want[] = {
		NULL, NULL, "one", "one", "one", "one", "one", NULL, NULL, NULL,
		"two", "two", "two", NULL, NULL, "inner \"q\"", "inner \"q\"", "inner \"q\"", NULL, NULL,
		NULL, "", "", "", "c", "c", "c", "e", NULL, "!", "!",
	};
	for (int i = 0; i < (int)(sizeof want / sizeof *want); i++) {
		char k[32], w[256];
		snprintf(k, sizeof k, "%dG mn", i + 1);
		if (!want[i] || *want[i] == '!') {
			const char *m = want[i] ? "zig: a test name with escapes cannot be filtered" : "zig: the cursor is in no test";
			CHECK(!core_edit_file(&e, "zp/src/a.zig", 0));
			feed(k);
			if (strcmp(e.msg, m)) printf("line %d: %s\n", i + 1, e.msg);
			CHECK(!strcmp(e.msg, m) && !*zlogged(0));
			continue;
		}
		snprintf(w, sizeof w, "$T/zp|test $T/zp/src/a.zig%s%s", *want[i] ? " --test-filter " : "", want[i]);
		zkey("zp/src/a.zig", k, 1, w);
	}
	/* C++'s keys are not Zig's */
	CHECK(!core_edit_file(&e, "zp/src/a.zig", 0));
	feed(" mg");
	CHECK(!*zlogged(0));
}

/* Davy's Lean keys SPC m c, m m and m r (his my-nvim keymaps): lake
   exe cache get and lake build in the root of the nearest lakefile, the
   file written first; the file's main by lake env lean --run there, or
   by lean --run in a file's folder outside a project; through stand-ins
   that log as zig's does */
static void lean_keys(void)
{
	static const LspServer none[1];
	lsp_servers = none;                       /* no Lean server: the stand-in lake is not one */
	put("zbin/lake", "#!/bin/sh\necho \"$PWD|$*\" >> \"$T/log\"\n");
	put("zbin/lean", "#!/bin/sh\necho \"$PWD|lean $*\" >> \"$T/log\"\n");
	CHECK(!chmod("zbin/lake", 0755) && !chmod("zbin/lean", 0755));
	put("lp/lakefile.toml", "name = \"lp\"\n");
	put("lp/A/B.lean", "def main : IO Unit := pure ()\n");
	zkey("lp/A/B.lean", " mm", 1, "$T/lp|build");
	zkey("lp/A/B.lean", " mc", 1, "$T/lp|exe cache get");
	zkey("lp/A/B.lean", " mr", 1, "$T/lp|env lean --run $T/lp/A/B.lean");
	put("lq/lakefile.lean", "");
	put("lq/C.lean", "");
	zkey("lq/C.lean", " mm", 1, "$T/lq|build");
	put("it's/c.lean", "def main : IO Unit := pure ()\n");
	zkey("it's/c.lean", " mr", 1, "$T/it's|lean --run $T/it's/c.lean");
	zkey("it's/c.lean", " mm", 0, "");
	CHECK(!strcmp(e.msg, "lake: no lakefile above this buffer"));
	/* written first, as lake reads the file from disk; not for the cache */
	CHECK(!core_edit_file(&e, "lp/A/B.lean", 0));
	feed("O-- x\033 mc");
	CHECK(!strcmp(zlogged(1), "$T/lp|exe cache get") && core_modified(e.buf));
	feed(" mm");
	CHECK(!strcmp(zlogged(1), "$T/lp|build") && !core_modified(e.buf));
	char b[64] = "";
	FILE *f = fopen("lp/A/B.lean", "r");
	CHECK(f && fgets(b, sizeof b, f) && !strcmp(b, "-- x\n"));
	fclose(f);
	/* m r writes first too; it leaves a file alone's run still owed its
	   build (another file's SPC m r, with nothing to write, as a write
	   builds again: tools_written) */
	feed("O-- y\033 mr");
	CHECK(strstr(zlogged(1), "$T/lp|env lean --run") && !core_modified(e.buf));
	CHECK(!core_edit_file(&e, "it's/b.zig", 0));
	feed(" mr");
	CHECK(!core_edit_file(&e, "lp/A/B.lean", 0));
	feed(" mr");
	CHECK(strstr(zlogged(3), "$T/it's|ran"));
}

/* Go's SPC m m, r, t, T, n and a, through a stand-in go that logs its
   directory and arguments; real go runs in tests/flow_go.txt.  gotests: a
   file of tests as gofmt lays them out, each line with the test SPC m n
   runs from it (B before it: a benchmark), NULL none. */
static const struct { const char *line, *want; } gotests[] = {
	{ "package a", NULL },
	{ "", NULL },
	{ "// TestDoc's ` key", NULL },
	{ "func TestOne(t *testing.T) {", "^TestOne$" },
	{ "\tif err := exec.Command(\"x\").Run(); err != nil {", "^TestOne$" },
	{ "\t\tt.Fatal(err)", "^TestOne$" },
	{ "\t}", "^TestOne$" },
	{ "\tt.Run(\"a b\", func(t *testing.T) {", "^TestOne$/^a b$" },
	{ "\t\tt.Run(\"c+(d)\", func(t *testing.T) {", "^TestOne$/^a b$/^c\\+\\(d\\)$" },
	{ "\t\t\tt.Log(1)", "^TestOne$/^a b$/^c\\+\\(d\\)$" },
	{ "\t\t})", "^TestOne$/^a b$/^c\\+\\(d\\)$" },
	{ "\t\tt.Log(2)", "^TestOne$/^a b$" },
	{ "\t})", "^TestOne$/^a b$" },
	{ "\tt.Run(`e\\f`, func(t *testing.T) {", "^TestOne$/^e\\\\f$" },
	{ "\t})", "^TestOne$/^e\\\\f$" },
	{ "\tt.Run(\"g\\\"h\", func(t *testing.T) {", "^TestOne$/^g.*" },
	{ "\t})", "^TestOne$/^g.*" },
	{ "}", "^TestOne$" },
	{ "", NULL },
	{ "func helper() {", NULL },
	{ "\tx()", NULL },
	{ "}", NULL },
	{ "func TestTable(t *testing.T) {", "^TestTable$" },
	{ "\ttests := []struct {", "^TestTable$" },
	{ "\t\tin   []int", "^TestTable$" },
	{ "\t\tname string", "^TestTable$" },
	{ "\t}{", "^TestTable$" },
	{ "\t\t{in: nil, name: \"one line\"},", "^TestTable$/^one line$" },
	{ "\t\t{", "^TestTable$/^many$" },
	{ "\t\t\tin: []int{", "^TestTable$/^many$" },
	{ "\t\t\t\t1,", "^TestTable$/^many$" },
	{ "\t\t\t},", "^TestTable$/^many$" },
	{ "\t\t\tname: \"many\",", "^TestTable$/^many$" },
	{ "\t\t},", "^TestTable$/^many$" },
	{ "\t\t{nil, \"first\"},", "^TestTable$/^first$" },
	{ "\t\t{in: nil},", "^TestTable$" },
	{ "\t}", "^TestTable$" },
	{ "\tfor _, tt := range tests {", "^TestTable$" },
	{ "\t\tcmd.Run()", "^TestTable$" },
	{ "\t\tt.Run(tt.name, func(t *testing.T) {", "^TestTable$" },
	{ "\t\t\tt.Run(\"in\", func(t *testing.T) {", "^TestTable$" },
	{ "\t\t\t})", "^TestTable$" },
	{ "\t\t})", "^TestTable$" },
	{ "\t}", "^TestTable$" },
	{ "}", "^TestTable$" },
	{ "func TestMap(t *testing.T) {", "^TestMap$" },
	{ "\tfor name, tt := range map[string]struct{ raw string }{", "^TestMap$" },
	{ "\t\t\"k.1\": {", "^TestMap$/^k\\.1$" },
	{ "\t\t\traw: `{", "^TestMap$/^k\\.1$" },
	{ "}", "^TestMap$/^k\\.1$" },
	{ "func no() {", "^TestMap$/^k\\.1$" },
	{ "`,", "^TestMap$/^k\\.1$" },
	{ "\t\t},", "^TestMap$/^k\\.1$" },
	{ "\t} {", "^TestMap$" },
	{ "\t\tt.Run(name, func(t *testing.T) {", "^TestMap$" },
	{ "\t\t})", "^TestMap$" },
	{ "\t}", "^TestMap$" },
	{ "}", "^TestMap$" },
	/* what no name ties to a subtest runs the whole test */
	{ "func TestTies(t *testing.T) {", "^TestTies$" },
	{ "\targs := []string{", "^TestTies$" },
	{ "\t\t\"--port\",", "^TestTies$" },
	{ "\t}", "^TestTies$" },
	{ "\tt.Run(\"get\", func(t *testing.T) {})", "^TestTies$/^get$" },
	{ "\tfor _, tt := range []struct{ a, name, b string }{", "^TestTies$" },
	{ "\t\t{\"2*2\", \"product\", \"\"},", "^TestTies$/^product$" },
	{ "\t} {", "^TestTies$" },
	{ "\t\tt.Run(tt.name, f)", "^TestTies$" },
	{ "\t}", "^TestTies$" },
	{ "\tfor i, tt := range []struct{ in string }{", "^TestTies$" },
	{ "\t\t{\"1+1\"},", "^TestTies$" },
	{ "\t} {", "^TestTies$" },
	{ "\t\tt.Run(fmt.Sprint(tt.in, i), f)", "^TestTies$" },
	{ "\t}", "^TestTies$" },
	{ "\tsrv.Run(\"addr\")", "^TestTies$" },
	{ "\tothers := []string{", "^TestTies$" },
	{ "\t\t\"y\",", "^TestTies$" },
	{ "\t}", "^TestTies$" },
	{ "\tcalls := []T{", "^TestTies$" },
	{ "\t\t{\"a\", func() {", "^TestTies$" },
	{ "\t\t\tt.Run(\"in\", f)", "^TestTies$" },
	{ "\t\t}},", "^TestTies$" },
	{ "\t}", "^TestTies$" },
	{ "\tvar names = []string{", "^TestTies$" },
	{ "\t\t\"x\",", "^TestTies$/^x$" },
	{ "\t}", "^TestTies$" },
	{ "\tfor _, n := range names {", "^TestTies$" },
	{ "\t\tt.Run(n, f)", "^TestTies$" },
	{ "\t}", "^TestTies$" },
	{ "\tfor _, tt := range []T{", "^TestTies$" },
	{ "\t\t{\"a\", \"b\"},", "^TestTies$" },
	{ "\t\tT{name: \"typed\", f: func(t *testing.T) {", "^TestTies$/^typed$" },
	{ "\t\t\tt.Run(\"in\", f)", "^TestTies$/^typed$/^in$" },
	{ "\t\t}},", "^TestTies$/^typed$" },
	{ "\t} {", "^TestTies$" },
	{ "\t\tt.Run(tt.name, tt.f)", "^TestTies$" },
	{ "\t}", "^TestTies$" },
	{ "}", "^TestTies$" },
	{ "func BenchmarkB(b *testing.B) {", "B^BenchmarkB$" },
	{ "}", "B^BenchmarkB$" },
	{ "func FuzzF(f *testing.F) {", "^FuzzF$" },
	{ "}", "^FuzzF$" },
	{ "func ExampleE() {", "^ExampleE$" },
	{ "}", "^ExampleE$" },
	{ "func (s *S) TestM() {", NULL },
	{ "}", NULL },
};

static void go_keys(void)
{
	char p[PATH_MAX + 32], w[256];
	CHECK(!chdir(T));
	put("gbin/go", "#!/bin/sh\nprintf '%s\\n' \"$PWD|$*\" | sed \"s| -o $T/[^ ]*| OUT|; s| -o /dev/null| NUL|\" >> \"$T/log\"\n"
	               "[ \"$2\" = -o ] && [ \"$3\" != /dev/null ] && printf '#!/bin/sh\\necho \"$PWD|ran$*\" >> \"$T/log\"\\n' > \"$3\" && chmod +x \"$3\"\ntrue\n");
	CHECK(!chmod("gbin/go", 0755));
	snprintf(p, sizeof p, "%s/gbin:/bin:/usr/bin", T);
	setenv("PATH", p, 1);
	Str s = { 0 };
	enum { N = sizeof gotests / sizeof *gotests };
	for (int i = 0; i < N; i++) str_addz(&s, gotests[i].line), str_addz(&s, "\n");
	put("gm/go.mod", "module m\n");
	put("gm/lib/a_test.go", s.s);
	str_free(&s);
	put("gm/lib/a.go", "// package main\npackage mainly\n");
	put("gm/cmd/main.go", "// The program.\npackage main // it\n");

	/* no program yet to run from a library */
	CHECK(!core_edit_file(&e, "gm/lib/a.go", 0));
	feed(" mr");
	CHECK(!strcmp(e.msg, "go: not package main: SPC m r in the program's file first") && !*zlogged(0));
	zkey("gm/lib/a.go", " mm", 1, "$T/gm|build NUL ./...");
	zkey("gm/lib/a.go", " mt", 1, "$T/gm/lib|test -fullpath .");
	zkey("gm/lib/a.go", " mT", 1, "$T/gm|test -fullpath ./...");
	zkey("gm/cmd/main.go", " mr", 2, "$T/gm/cmd|build OUT . / $T/gm/cmd|ran");
	/* now from the library and its test too */
	zkey("gm/lib/a.go", " mr", 2, "$T/gm/cmd|build OUT . / $T/gm/cmd|ran");
	zkey("gm/lib/a_test.go", " mr", 2, "$T/gm/cmd|build OUT . / $T/gm/cmd|ran");
	/* a file alone */
	put("it's/c.go", "package main\n");
	zkey("it's/c.go", " mm", 1, "$T/it's|build NUL $T/it's/c.go");
	zkey("it's/c.go", " mr", 2, "$T/it's|build OUT $T/it's/c.go / $T/it's|ran");
	zkey("it's/c.go", " mt", 1, "$T/it's|test -fullpath $T/it's/c.go");
	put("it's/c_test.go", "package main\n\nfunc TestC(t *testing.T) {}\n");   /* a test with what it tests */
	zkey("it's/c.go", " mt", 1, "$T/it's|test -fullpath $T/it's/c.go $T/it's/c_test.go");
	zkey("it's/c_test.go", "3G mn", 1, "$T/it's|test -v -run ^TestC$ $T/it's/c_test.go $T/it's/c.go");
	/* a file and its test, the test new */
	CHECK(!core_edit_file(&e, "gm/lib/a_test.go", 0));
	feed(" ma");
	CHECK(!strcmp(strrchr(e.buf->full, '/'), "/a.go"));
	feed(" ma");
	CHECK(!strcmp(strrchr(e.buf->full, '/'), "/a_test.go"));
	CHECK(!core_edit_file(&e, "gm/cmd/main.go", 0));
	feed(" ma");
	CHECK(!strcmp(strrchr(e.buf->full, '/'), "/main_test.go"));

	for (int i = 0; i < N; i++) {
		char k[32];
		const char *t = gotests[i].want;
		snprintf(k, sizeof k, "%dG mn", i + 1);
		if (!t) {
			CHECK(!core_edit_file(&e, "gm/lib/a_test.go", 0));
			feed(k);
			if (strcmp(e.msg, "go: the cursor is in no test")) printf("line %d: %s\n", i + 1, e.msg);
			CHECK(!strcmp(e.msg, "go: the cursor is in no test") && !*zlogged(0));
			continue;
		}
		if (*t == 'B') snprintf(w, sizeof w, "$T/gm/lib|test -run ^$ -benchmem -bench %s .", t + 1);
		else snprintf(w, sizeof w, "$T/gm/lib|test -v -run %s .", t);
		zkey("gm/lib/a_test.go", k, 1, w);
	}
}

int main(void)
{
	FILE *f = fopen("tests/test_tools_cmake.txt", "r");
	CHECK(f != NULL);
	char csls[PATH_MAX];   /* the stand-in csharp-ls */
	CHECK(realpath("tests/test_tools_cmake_csls.py", csls));
	char tmp[] = "/tmp/tools_cmakeXXXXXX";
	CHECK(mkdtemp(tmp) && realpath(tmp, T) && !chdir(T));
	setenv("SHELL", "/bin/sh", 1);
	setenv("T", T, 1);
	setenv("XDG_STATE_HOME", T, 1);
	char *path0 = strdup(getenv("PATH"));
	setenv("PATH", "/nonexistent", 1);

	/* the recording: a step's lines follow it, in the order they happen */
	char want[24][512], got[64][512], s[512];
	int nw = 0, pick = 0, steps = 0;
	e.rows = 24, e.cols = 80;   /* the terminal's float */
	CHECK(!core_open(&e, NULL));

	/* first of all, no project seen yet: SPC m r on a file alone runs its
	   binary; then a C# buffer looked at while it builds leaves its end
	   the file's (MakeRun.tla) */
	struct stat st;
	setenv("PATH", path0, 1);
	put("a/one.cpp", "#include <stdio.h>\nint main(void) { FILE *f = fopen(\"ran1\", \"a\"); return !f || fclose(f); }\n");
	put("a2/S.sln", "");
	put("a2/P.cs", "");
	for (const char *const *k = (const char *const[]){ " mr", " mr:e a2/P.cs\r:CMake info\r", NULL }; *k; k++) {
		CHECK(!core_edit_file(&e, "a/one.cpp", 0));
		feed(*k);
		for (int i = 0; i < 1000 && stat("a/ran1", &st); i++) loop_once(10);
		if (stat("a/ran1", &st)) printf("file alone (%s): never ran; said %s; finished %d failed %d\n", *k, e.msg, has("finished"), has("exited"));
		CHECK(!remove("a/ran1"));
		for (int i = 0; i < 500 && tools_term(); i++) loop_once(10);
	}
	setenv("PATH", "/nonexistent", 1);
	/* and the first startup projects listed: none */
	put("w/W.sln", "Project(\"{FAE04EC0}\") = \"Lib\", \"Lib.csproj\", \"{1}\"\n"), put("w/Lib.csproj", "<Project></Project>\n"), put("w/a.cs", "");
	CHECK(!core_edit_file(&e, "w/a.cs", 0));
	feed(" mt");
	CHECK(!strcmp(e.msg, "dotnet: no project here builds a program"));

	for (int more = 1; more; ) {
		more = fgets(s, sizeof s, f) != NULL;
		if (more && *s == '#') continue;
		s[strcspn(s, "\n")] = 0;
		if (more && *s != '>') { CHECK(nw < 24); strcpy(want[nw++], s); continue; }
		/* the step before: what it ran, said and asked, each waited for */
		int j = 0;
		for (int i = 0; i < nw; i++) {
			if (*want[i] == '?') {
				for (int k = 0; k < 500 && !picking(); k++) loop_once(10);
				CHECK(picking());
				for (int k = 1; k < pick; k++) keys_input(&e, 14, 0);   /* C-n */
				keys_input(&e, '\r', 0);
				continue;
			}
			char m[600];
			for (int k = 0; k < 500; k++, loop_once(10)) {
				if (*want[i] != '!' && logged(got, 64) > j) break;
				if (*want[i] == '!' && (norm(m, e.msg), !strcmp(m, want[i] + 2))) break;
			}
			if (*want[i] == '!') { if (strcmp(m, want[i] + 2)) printf("step %d: said %s\n", steps, m); CHECK(!strcmp(m, want[i] + 2)); continue; }
			if (logged(got, 64) <= j) printf("step %d: nothing for %s; msg %s\n", steps, want[i], e.msg);
			CHECK(logged(got, 64) > j);
			if (strcmp(got[j], want[i])) printf("step %d: %s\n   not %s\n", steps, got[j], want[i]);
			CHECK(!strcmp(got[j++], want[i]));
		}
		for (int i = 0; i < 10; i++) loop_once(10);
		CHECK(logged(got, 64) == j);   /* nothing more ran */
		nw = 0;
		snprintf(path, sizeof path, "%s/log", T);
		remove(path);
		if (!more) break;
		steps++;
		char *a = s + 2, *w = strchr(a, ' ');
		if (w) *w++ = 0;
		e.msg[0] = 0;
		if (!strcmp(a, "files")) for (char *t = strtok(w, " "); t; t = strtok(NULL, " ")) put(t, "");
		else if (!strcmp(a, "write")) {
			char *c = strchr(w, ' '), x[1024] = "", *t;
			*c++ = 0;
			for (; (t = strstr(c, "$T")); c = t + 2) strcat(strncat(x, c, (size_t)(t - c)), T);
			put(w, strcat(x, c));
		} else if (!strcmp(a, "exe")) {
			put(w, "#!/bin/sh\necho \"$PWD|$0\" \"$@\" >> \"$T/log\"\n");
			CHECK(!chmod(w, 0755));
		} else if (!strcmp(a, "dir")) CHECK(!mkdir(w, 0700));
		else if (!strcmp(a, "cd")) { snprintf(path, sizeof path, "%s/%s", T, w); CHECK(!chdir(path)); }
		else if (!strcmp(a, "new")) CHECK(!core_edit_file(&e, "", 0));
		else if (!strcmp(a, "tools")) {
			CHECK(!system("/bin/rm -rf bin && /bin/mkdir bin"));
			for (char *t = strtok(w, " "); t; t = strtok(NULL, " ")) {
				snprintf(path, sizeof path, "bin/%s", t);
				/* cmake's configure leaves a cache; a compiler a binary that logs */
				put(path, "#!/bin/sh\necho \"$PWD|${0##*/} $*\" >> \"$T/log\"\n"
				          "[ \"$1\" = -S ] && /bin/mkdir -p build && : > build/CMakeCache.txt\n"
				          "while [ $# -gt 1 ]; do [ \"$1\" = -o ] && printf '#!/bin/sh\\necho \"$PWD|$0\" >> \"$T/log\"\\n' > \"$2\" && /bin/chmod +x \"$2\"; shift; done\n"
				          "exit 0\n");
				CHECK(!chmod(path, 0755));
			}
			snprintf(path, sizeof path, "%s/bin", T);
			setenv("PATH", path, 1);
		} else if (!strcmp(a, "edit")) CHECK(!core_edit_file(&e, w, 0));
		else if (!strcmp(a, "pick")) pick = atoi(w);
		else if (*a == 'c') feed(":CMake"), feed(w ? " " : ""), feed(w ? w : ""), feed("\r");
		else feed(" m"), feed(w);
	}
	fclose(f);
	CHECK(steps > 80);
	/* each project keeps its build type (Release, picked above) */
	CHECK(!core_edit_file(&e, "p/src/deep/x.cpp", 0));
	feed(":CMake info\r");
	snprintf(path, sizeof path, "root: %s/p  build: %s/p/build  type: Release  target: hello", T, T);
	CHECK(!strcmp(e.msg, path));

	/* where this differs from my-nvim: an executable outside build/ (an
	   absolute path in the reply; my-nvim joins it to build/ and says it
	   does not exist) runs, and a target name too long to keep is left out */
	put("v/CMakeLists.txt", "");
	put("v/build/CMakeCache.txt", "");
	put("v/build/.cmake/api/v1/reply/index-1.json", "{\"objects\":[{\"kind\":\"codemodel\",\"jsonFile\":\"m.json\"}]}");
	put("v/build/.cmake/api/v1/reply/m.json", "{\"configurations\":[{\"name\":\"Debug\",\"targets\":"
	    "[{\"name\":\"long\",\"jsonFile\":\"l.json\"},{\"name\":\"out\",\"jsonFile\":\"o.json\"}]}]}");
	char json[PATH_MAX + 400];
	snprintf(json, sizeof json, "{\"name\":\"%0300d\",\"type\":\"EXECUTABLE\",\"artifacts\":[{\"path\":\"x\"}]}", 0);
	put("v/build/.cmake/api/v1/reply/l.json", json);
	snprintf(json, sizeof json, "{\"name\":\"out\",\"type\":\"EXECUTABLE\",\"artifacts\":[{\"path\":\"%s/v/bin/out\"}]}", T);
	put("v/build/.cmake/api/v1/reply/o.json", json);
	put("v/bin/out", "#!/bin/sh\necho \"$PWD|$0\" \"$@\" >> \"$T/log\"\n");
	CHECK(!chmod("v/bin/out", 0755));
	put("v/a.cpp", "");
	CHECK(!core_edit_file(&e, "v/a.cpp", 0));
	feed(" mr");
	/* another project looked up while the build runs: the build's end
	   still runs its own project's target (MakeRun.tla) */
	CHECK(!core_edit_file(&e, "p/src/deep/x.cpp", 0));
	feed(":CMake info\r");
	snprintf(path, sizeof path, "$T/v|$T/v/bin/out");
	for (int i = 0; i < 500 && logged(got, 64) < 2; i++) loop_once(10);
	CHECK(logged(got, 64) == 2 && !strcmp(got[1], path));
	for (int i = 0; i < 500 && tools_term(); i++) loop_once(10);
	CHECK(!tools_term());
	snprintf(path, sizeof path, "%s/log", T);
	remove(path);

	/* no compiler on $PATH: gcc, which then says so (pick_compiler()) */
	setenv("PATH", "/nonexistent", 1);
	CHECK(!core_edit_file(&e, "r/z.c", 0));
	feed(" mm");
	until("Compilation exited abnormally with code 127");
	for (Win *w = e.wins; w; w = w->next)
		if (w->buf->nonumber) CHECK(text_read(w->buf->text, 0, path, 18) == 18 && !memcmp(path, "gcc -std=c23 -Wall", 18));

	/* real tools: a project configured and built by ninja, its
	   compile_commands.json in build/, where clangd looks; a compiler's
	   error (an absolute path) and CMake's (relative to the project, not
	   to the editor's directory) in the quickfix list */
	setenv("PATH", path0, 1);
	put("e/CMakeLists.txt", "cmake_minimum_required(VERSION 3.16)\nproject(e CXX)\nadd_subdirectory(src)\n");
	put("e/src/CMakeLists.txt", "add_executable(hi main.cpp)\n");
	put("e/src/main.cpp", "#include <stdio.h>\nint main(void) { FILE *f = fopen(\"ran\", \"a\"); return !f || fputs(\"x\\n\", f) < 0 || fclose(f); }\n");
	put("e/src/a.h", "");
	CHECK(!core_edit_file(&e, "e/src/a.h", 0));
	feed(" mm");
	until("Compilation finished");
	CHECK(!stat("e/build/compile_commands.json", &st) && !stat("e/build/build.ninja", &st) && !stat("e/build/src/hi", &st));
	put("e/src/main.cpp", "int main() { return x; }\n");
	feed(":CMake build\r");
	until("Compilation exited abnormally with code 1");
	CHECK(!tools_qf(&e, 1) && strstr(e.buf->full, "/e/src/main.cpp") && e.win->line == 0 && e.win->col == 20);
	CHECK(!core_edit_file(&e, "e/src/a.h", 0));
	put("e/src/CMakeLists.txt", "add_executable(hi main.cpp)\nfoo_bad()\n");
	feed(" mg");
	until("Compilation exited abnormally with code 1");
	CHECK(!tools_qf(&e, 1) && !strcmp(e.buf->full + strlen(T), "/e/src/CMakeLists.txt") && e.win->line == 1);
	/* SPC m r: nothing runs after a failed build; after a good one the
	   project's one executable runs in the terminal, in the project's
	   directory, and SPC c C or a write builds again without running it */
	put("e/src/CMakeLists.txt", "add_executable(hi main.cpp)\n");
	CHECK(!core_edit_file(&e, "e/src/a.h", 0));
	feed(" mr");
	until("Compilation exited abnormally with code 1");
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(!tools_term() && stat("e/ran", &st));
	/* a program that fails: its terminal stays until a key */
	put("e/src/main.cpp", "#include <stdio.h>\nint main(void) { FILE *f = fopen(\"ran\", \"a\"); return !f || fputs(\"x\\n\", f) < 0 || fclose(f) || 3; }\n");
	feed(" mr");
	until("Compilation finished");
	for (int i = 0; i < 500 && stat("e/ran", &st); i++) loop_once(10);
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(tools_term() && !stat("e/ran", &st) && st.st_size == 2);
	keys_input(&e, 'q', 0);
	CHECK(!tools_term());
	CHECK(!core_write(&e, e.buf, 0));   /* a write runs the build again, not the program */
	until("Compilation finished");
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(!tools_term() && !stat("e/ran", &st) && st.st_size == 2);
	feed(" cC");
	until("Compilation finished");
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(!tools_term() && !stat("e/ran", &st) && st.st_size == 2);
	/* SPC c c offers it: Enter runs it in the project, not here, unchanged
	   or with words added to its end */
	feed(" cc\r");
	until("Compilation finished");
	feed(" cc --verbose\r");
	until("Compilation finished");
	/* another command, though it begins as the offered one: here, as :make */
	feed(":make cmake --build build\r");
	until("Compilation exited abnormally with code 1");
	/* one that ends with 0: its terminal closes by itself; :CMake run's
	   arguments reach it though another :CMake came during its build */
	put("e/src/main.cpp", "#include <stdio.h>\nint main(int argc, char **) { FILE *f = fopen(\"ran\", \"a\"); return argc != 3 || !f || fputs(\"x\\n\", f) < 0 || fclose(f); }\n");
	feed(":CMake run a b\r:CMake info\r");
	until("Compilation finished");
	for (int i = 0; i < 500 && (stat("e/ran", &st) || st.st_size < 4 || tools_term()); i++) loop_once(10);
	CHECK(!tools_term() && !stat("e/ran", &st) && st.st_size == 4);
	/* run again while it waits for a line: the first is stopped, its end
	   leaves the new one's terminal alone, which takes the keys till Enter;
	   Ctrl+. goes to the shell, hides, and brings the program back */
	put("e/src/main.cpp", "#include <stdio.h>\n#include <unistd.h>\nint main(void) { FILE *f = fopen(\"ran\", \"a\"); if (!f || fprintf(f, \"%d\\n\", (int)getpid() % 10) < 0 || fclose(f)) return 1; if (!(f = fopen(\"pids\", \"a\")) || fprintf(f, \"%d\\n\", (int)getpid()) < 0 || fclose(f)) return 1; for (int c; (c = getchar()) != EOF && c != '\\n';); }\n");
	feed(" mr");
	until("Compilation finished");
	for (int i = 0; i < 500 && (stat("e/ran", &st) || st.st_size < 6); i++) loop_once(10);
	tools_cmake(&e, 'r', NULL);
	for (int i = 0; i < 500 && (stat("e/ran", &st) || st.st_size < 8); i++) loop_once(10);
	FILE *pf = fopen("e/pids", "r");
	int pid = 0;
	CHECK(pf && fscanf(pf, "%d", &pid) == 1 && !fclose(pf) && pid > 0);
	for (int i = 0; i < 500 && !kill(pid, 0); i++) loop_once(10);
	CHECK(kill(pid, 0));
	for (int i = 0; i < 50; i++) loop_once(10);
	keys_input(&e, KEY_CTRL_DOT, 0);
	CHECK(tools_term());
	keys_input(&e, KEY_CTRL_DOT, 0);
	CHECK(!tools_term());
	keys_input(&e, KEY_CTRL_DOT, 0);
	keys_input(&e, 'q', 0);
	CHECK(tools_term());
	keys_input(&e, '\r', 0);
	for (int i = 0; i < 500 && tools_term(); i++) loop_once(10);
	CHECK(!tools_term() && !stat("e/ran", &st) && st.st_size == 8);
	/* F5 with no debugging session, in a C or C++ file, is SPC m d: the
	   build, then the target and :CMake debug's arguments under the
	   debugger, which runs it to its end (it has no breakpoint) */
	put("e/notes.txt", "");
	put("e/q.sql", "SELECT 1\n");
	put("e/m.odin", "package m\n");   /* Odin has no debugger yet: F5 runs no odin, whose stand-in logs */
	put("obin/odin", "#!/bin/sh\necho \"$PWD|odin $*\" >> \"$T/log\"\n");
	CHECK(!chmod("obin/odin", 0755));
	char *path1 = strdup(getenv("PATH"));
	snprintf(path, sizeof path, "%s/obin:%s", T, path1);
	setenv("PATH", path, 1);
	snprintf(path, sizeof path, "%s/log", T);
	remove(path);
	for (const char *const *f = (const char *const[]){ "e/notes.txt", "e/m.odin", "e/q.sql", NULL }; *f; f++) {
		CHECK(!core_edit_file(&e, *f, 0));
		e.msg[0] = 0;
		keys_input(&e, KEY_F5, 0);   /* not in other files; in a .sql one it is SQL's */
		for (int i = 0; i < 20; i++) loop_once(10);
		if (f[1] ? !!e.msg[0] : !strstr(e.msg, "onnect")) { fprintf(stderr, "F5 in %s: %s\n", *f, e.msg); CHECK(0); }
	}
	{   /* ols, where it is installed, runs odin root as the file opens: only a build counts */
		char got[8][512];
		for (int i = 0, n = logged(got, 8); i < n; i++) CHECK(!strstr(got[i], "odin build") && !strstr(got[i], "odin test"));
	}
	setenv("PATH", path1, 1), free(path1);
	put("e/src/main.cpp", "int main(int argc, char **) { return argc; }\n");   /* its arguments reach it */
	CHECK(!core_edit_file(&e, "e/src/main.cpp", 0));
	for (int k = 0; k < 2; k++) {
		k ? feed(":CMake debug a  b\r") : keys_input(&e, KEY_F5, 0);
		for (int i = 0; i < 6000 && strncmp(e.msg, "debug: ", 7); i++) loop_once(10);
		snprintf(path, sizeof path, "debug: starting \"%s/e/build/src/hi\"%s", T, k ? " a  b" : " ");
		if (strcmp(e.msg, path)) { fprintf(stderr, "F5: %s\n", e.msg); CHECK(0); }
		for (int i = 0; i < 500 && !strstr(e.msg, "ended"); i++) loop_once(10);
		if (strcmp(e.msg, k ? "debug: the program ended with code 3" : "debug: the program ended with code 1")) { fprintf(stderr, "F5 end: %s\n", e.msg); CHECK(0); }
	}

	/* :CMake test: the build, then CTest, the rest its arguments, for the build type */
	put("e/CMakeLists.txt", "cmake_minimum_required(VERSION 3.16)\nproject(e CXX)\nenable_testing()\nadd_subdirectory(src)\n");
	put("e/src/CMakeLists.txt", "add_executable(hi main.cpp)\nadd_test(NAME two COMMAND hi a b)\nadd_test(NAME none COMMAND hi CONFIGURATIONS Debug)\n");
	put("e/src/main.cpp", "#include <stdio.h>\nint main(int argc, char **) { return argc != 3 && puts(\"no arguments\"); }\n");
	feed(":CMake test\r");
	until("Compilation exited abnormally with code 8");
	CHECK(has("no arguments"));   /* the failed test's output */
	feed(":CMake test -R two\r");
	until("Compilation finished");
	/* CTest for the project's build type: in Release, the Debug-only test is none of its */
	feed(":CMake type\r");
	for (int k = 0; k < 500 && !picking(); k++) loop_once(10);
	keys_input(&e, 14, 0), keys_input(&e, 14, 0), keys_input(&e, '\r', 0);   /* C-n twice: Release */
	feed(":CMake test\r");
	until("Compilation finished");

	/* the build directory .clangd names, for each command; build for a
	   value that is not a plain relative path, a comment or clangd's words */
	put("g/CMakeLists.txt", "cmake_minimum_required(VERSION 3.16)\nproject(g CXX)\nenable_testing()\nadd_executable(hi m.cpp)\nadd_test(NAME hi COMMAND hi)\n");
	put("g/m.cpp", "#include <stdio.h>\nint main() { FILE *f = fopen(\"ran\", \"a\"); return !f || fclose(f); }\n");
	put("g/.clangd", "CompileFlags:\n  CompilationDatabase: out/dbg\n");
	CHECK(!core_edit_file(&e, "g/m.cpp", 0));
	feed(":CMake test\r");
	until("Compilation finished");
	CHECK(!stat("g/out/dbg/compile_commands.json", &st) && !stat("g/out/dbg/hi", &st) && stat("g/build", &st));
	CHECK(has("Configuring done"));
	feed(":CMake test\r");   /* its cache is found there: not configured again */
	until("Compilation finished");
	CHECK(!has("Configuring done"));
	CHECK(!remove("g/out/dbg/ran"));   /* CTest runs it in the build directory */
	feed(" mr");
	for (int i = 0; i < 1000 && (stat("g/ran", &st) || tools_term()); i++) loop_once(10);
	CHECK(!stat("g/ran", &st) && !tools_term() && stat("g/build", &st));
	/* F5's command after .clangd names another directory, then the first again,
	   configured already: that one's executable, not the one kept */
	for (int k = 0; k < 2; k++) {
		put("g/.clangd", k ? "CompileFlags:\n  CompilationDatabase: out/dbg\n" : "CompileFlags:\n  CompilationDatabase: ../g2\r\n");
		feed(":CMake debug\r");
		for (int i = 0; i < 6000 && strncmp(e.msg, "debug: ", 7); i++) loop_once(10);
		snprintf(path, sizeof path, "debug: starting \"%s/g/%s/hi\" ", T, k ? "out/dbg" : "../g2");
		if (strcmp(e.msg, path)) { fprintf(stderr, "F5 in %s: %s\n", k ? "out/dbg" : "../g2", e.msg); CHECK(0); }
		for (int i = 0; i < 500 && !strstr(e.msg, "ended"); i++) loop_once(10);
		CHECK(!strcmp(e.msg, "debug: the program ended with code 0"));
	}
	/* YAML's quotes, and blanks and a comment after the value, as clangd reads them */
	for (const char *const *k = (const char *const[]){ "out/dbg \t", "out/dbg # c", "\"out/dbg\"", "'out/dbg' # c", NULL }; *k; k++) {
		snprintf(path, sizeof path, "CompileFlags:\n  CompilationDatabase: %s\n", *k);
		put("g/.clangd", path);
		feed(":CMake info\r");
		if (!strstr(e.msg, "/g/out/dbg  type")) { fprintf(stderr, ".clangd %s: %s\n", *k, e.msg); CHECK(0); }
	}
	/* the longest taken, 63 bytes, and one more; no line end after them */
	for (int k = 63; k < 65; k++) {
		snprintf(path, sizeof path, "CompileFlags:\n  CompilationDatabase: %0*d", k, 1);
		put("g/.clangd", path);
		feed(":CMake info\r");
		if (!strstr(e.msg, k == 63 ? "1  type" : "/g/build  type")) { fprintf(stderr, ".clangd of %d bytes: %s\n", k, e.msg); CHECK(0); }
	}
	for (const char *const *k = (const char *const[]){ "a#b", "\"a", "'a\"", "a;b", "/abs", "-x", "C:/x", "a b", ".", "./", "None", "Ancestors", "", NULL }; *k; k++) {
		snprintf(path, sizeof path, "# CompilationDatabase: no\nCompileFlags:\n  CompilationDatabase: %s\n", *k);
		put("g/.clangd", path);
		feed(":CMake info\r");
		if (!strstr(e.msg, "/g/build  type")) { fprintf(stderr, ".clangd %s: %s\n", *k, e.msg); CHECK(0); }
	}

	/* a file outside a project, its name quoted for the shell, into
	   stdpath("state")/cpp as <name>-<8 hex digits>; two files whose
	   paths differ only in a separator and %, and a path longer than a
	   file name may be, each get their own; SPC m r writes the file first,
	   then runs it in its own directory */
	put("r/it's a.cpp", "int main() { return 3; }\n");
	put("r/a%b.cpp", "int main() { return 0; }\n");
	put("r/a/b.cpp", "int main() { return 0; }\n");
	char deep[400] = "r/";
	for (int i = 0; i < 4; i++) strcat(deep, "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd/");
	strcat(deep, "w.cpp");
	put(deep, "#include <stdio.h>\nint main(void) { FILE *f = fopen(\"ran\", \"a\"); return !f || fclose(f); }\n");
	for (const char *const *k = (const char *const[]){ "r/it's a.cpp", "r/a%b.cpp", "r/a/b.cpp", deep, NULL }; *k; k++) {
		CHECK(!core_edit_file(&e, *k, 0));
		feed(" mm");
		until("Compilation finished");
	}
	CHECK(!core_edit(&e, 0, 0, "\n", 1) && core_modified(e.buf));
	feed(" mr");
	until("Compilation finished");
	CHECK(!core_modified(e.buf));
	snprintf(path, sizeof path, "%s/r/dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd", T);
	strcpy(deep + strlen(deep) - 5, "ran");
	for (int i = 0; i < 500 && stat(deep, &st); i++) loop_once(10);
	CHECK(!stat(deep, &st));
	snprintf(path, sizeof path, "cd '%s/homeros/cpp' && [ $(/bin/ls | /bin/grep -cE '^(it.s a|a%%b|b)-[0-9a-f]{8}$') = 3 ] && [ $(/bin/ls | /bin/grep -c '^w-') = 2 ]", T);
	CHECK(!system(path));
	/* and F5 on a file alone builds it, then debugs its binary */
	for (int i = 0; i < 500 && tools_term(); i++) loop_once(10);
	CHECK(!tools_term() && !core_edit_file(&e, "r/a%b.cpp", 0));
	CHECK(!core_edit(&e, 0, 0, "\n", 1) && core_modified(e.buf));   /* written first */
	keys_input(&e, KEY_F5, 0);
	for (int i = 0; i < 6000 && strncmp(e.msg, "debug: ", 7); i++) loop_once(10);
	snprintf(path, sizeof path, "debug: starting \"%s/homeros/cpp/a%%b-", T);
	if (strncmp(e.msg, path, strlen(path)) || strlen(e.msg) != strlen(path) + 10) { fprintf(stderr, "F5 alone: %s\n", e.msg); CHECK(0); }
	for (int i = 0; i < 500 && !strstr(e.msg, "ended"); i++) loop_once(10);
	CHECK(!strcmp(e.msg, "debug: the program ended with code 0") && !core_modified(e.buf));
	for (int i = 0; i < 500 && tools_term(); i++) loop_once(10);

	/* C#: the same keys drive the dotnet CLI on Visual Studio's solution,
	   the nearest .slnx or .sln above the file, else the nearest .csproj;
	   first through a stand-in that logs how it was called */
	snprintf(path, sizeof path, "%s/log", T);
	remove(path);
	put("bin/dotnet", "#!/bin/sh\necho \"$PWD|${0##*/} $*\" >> \"$T/log\"\ncase \"$1 $*\" in msbuild*=Debug) ;; msbuild*) echo \"$T/x y/App.dll\";; esac\nexit 0\n");   /* MSBuild names no Debug assembly */
	setenv("HOMEROS_DBGSHIM", "/none", 1);   /* homeros-clr starts nothing: no dbgshim */
	CHECK(!chmod("bin/dotnet", 0755));
	snprintf(path, sizeof path, "%s/bin", T);
	setenv("PATH", path, 1);
	put("s/S.sln", "Project(\"{FAE04EC0}\") = \"App\", \"app\\App.csproj\", \"{1}\"\nProject(\"{FAE04EC0}\") = \"Lib\", \"lib\\Lib.csproj\", \"{2}\"\n"
	    "Project(\"{FAE04EC0}\") = \"T\", \"tests\\T.csproj\", \"{3}\"\n");
	put("s/app/App.csproj", "<Project><PropertyGroup><OutputType>Exe</OutputType></PropertyGroup></Project>\n");
	put("s/lib/Lib.csproj", "<Project></Project>\n");
	put("s/tests/T.csproj", "<Project><PropertyGroup><OutputType>Exe</OutputType><IsTestProject>true</IsTestProject></PropertyGroup></Project>\n");
	put("s/app/Program.cs", "");
	put("x/X.slnx", "<Solution>\n  <Project Path=\"b/B.csproj\" />\n  <Project Path=\"a/A.csproj\" />\n</Solution>\n");
	put("x/a/A.csproj", "<Project><PropertyGroup><OutputType>WinExe</OutputType></PropertyGroup></Project>\n");
	put("x/b/B.csproj", "<Project><PropertyGroup><OutputType>Exe</OutputType></PropertyGroup></Project>\n");
	put("s/Z.sln", "");   /* of two solutions the first by name */
	put("x/a/A.cs", "");
	put("c/C.csproj", "<Project></Project>\n");
	put("c/sub/F.cs", "");
	put("n/z.cs", "");
	put("y/Y.sln", ""), put("y/Y.slnx", ""), put("y/q.cs", "");
	put("s/inner/I.sln", ""), put("s/inner/q.cs", "");
	put("c/sub2/S2.csproj", ""), put("c/sub2/k/G.cs", "");
	/* one root with a CMake project and a solution: each its own */
	put("m/CMakeLists.txt", ""), put("m/x.cpp", ""), put("m/P.cs", "");
	put("m/M.sln", "Project(\"{FAE04EC0}\") = \"App\", \"app\\App.csproj\", \"{1}\"\n");
	put("m/app/App.csproj", "<Project><PropertyGroup><OutputType>Exe</OutputType></PropertyGroup></Project>\n");
	/* programs by OutputType in any case, or with none by their SDK */
	put("v/V.slnx", "<Solution><Project Path=\"L.csproj\" /><Project Path=\"Lib.csproj\" /><Project Path=\"Web.csproj\" />"
	    "<Project Path=\"Wk.csproj\" /><Project Path=\"Tst.csproj\" /></Solution>\n");
	put("v/L.csproj", "<Project Sdk=\"Microsoft.NET.Sdk\"><PropertyGroup><OutputType>exe</OutputType></PropertyGroup></Project>\n");
	put("v/Lib.csproj", "<Project Sdk=\"Microsoft.NET.Sdk.Web\"><PropertyGroup><OutputType>Library</OutputType></PropertyGroup></Project>\n");
	put("v/Web.csproj", "<Project Sdk=\"Microsoft.NET.Sdk.Web\"></Project>\n");
	put("v/Wk.csproj", "<Project Sdk=\"Microsoft.NET.Sdk.Worker\"></Project>\n");
	put("v/Tst.csproj", "<Project Sdk=\"Microsoft.NET.Sdk.Web\"><PropertyGroup><IsTestProject>True</IsTestProject></PropertyGroup></Project>\n");
	put("v/a.cs", "");
	/* MSBuild's Directory.Build.props, the nearest, imported before the project: its
	   OutputType and IsTestProject count where the project sets none; an Sdk element */
	put("u/U.slnx", "<Solution><Project Path=\"A.csproj\" /><Project Path=\"B.csproj\" /><Project Path=\"t/T.csproj\" /><Project Path=\"s/C.csproj\" /></Solution>\n");
	put("u/Directory.Build.props", "<Project><PropertyGroup><OutputType>Exe</OutputType></PropertyGroup></Project>\n");
	put("u/A.csproj", "<Project Sdk=\"Microsoft.NET.Sdk\"></Project>\n");
	put("u/B.csproj", "<Project Sdk=\"Microsoft.NET.Sdk\"><PropertyGroup><OutputType>Library</OutputType></PropertyGroup></Project>\n");
	put("u/t/Directory.Build.props", "<Project><PropertyGroup><IsTestProject>true</IsTestProject><OutputType>Exe</OutputType></PropertyGroup></Project>\n");
	put("u/t/T.csproj", "<Project Sdk=\"Microsoft.NET.Sdk\"></Project>\n");
	put("u/s/Directory.Build.props", "<Project></Project>\n");
	put("u/s/C.csproj", "<Project><Sdk Name=\"Microsoft.NET.Sdk.Web\" /></Project>\n");
	put("u/a.cs", "");
	/* pick: a picker opens, showing shows and not hides, and its
	   pick'th is taken; make: a file made first */
	static const struct { const char *file, *keys, *want; int pick; const char *shows, *hides, *make; } cs[] = {
		{ "s/app/Program.cs", " mm", "$T/s|dotnet build $T/s/S.sln -c Debug", 0, NULL, NULL, NULL },
		{ NULL, ":CMake clean\r", "$T/s|dotnet clean $T/s/S.sln -c Debug", 0, NULL, NULL, NULL },
		{ NULL, " mg", "$T/s|dotnet restore $T/s/S.sln", 0, NULL, NULL, NULL },
		{ NULL, " mT", "$T/s|dotnet test $T/s/S.sln -c Debug", 0, NULL, NULL, NULL },
		{ NULL, ":CMake test --filter Name~A\r", "$T/s|dotnet test $T/s/S.sln -c Debug --filter Name~A", 0, NULL, NULL, NULL },
		{ NULL, " mb", "! dotnet: configuration Release", 2, "Configuration", "RelWithDebInfo", NULL },
		{ NULL, " mm", "$T/s|dotnet build $T/s/S.sln -c Release", 0, NULL, NULL, NULL },
		{ NULL, " mt", "! dotnet: startup project App", 0, NULL, NULL, NULL },   /* neither a library nor a test project */
		{ NULL, " mr", "$T/s|dotnet build $T/s/S.sln -c Release", 0, NULL, NULL, NULL },
		{ NULL, "", "$T/s/app|dotnet run --project $T/s/app/App.csproj -c Release --no-build --", 0, NULL, NULL, NULL },
		/* a C++ file looked at while the build runs: its end still runs
		   the C# program (MakeRun.tla) */
		{ NULL, " mr:e p/src/deep/x.cpp\r:CMake info\r", "$T/s|dotnet build $T/s/S.sln -c Release", 0, NULL, NULL, NULL },
		{ "s/app/Program.cs", "", "$T/s/app|dotnet run --project $T/s/app/App.csproj -c Release --no-build --", 0, NULL, NULL, NULL },
		{ NULL, ":CMake run a b\r", "$T/s|dotnet build $T/s/S.sln -c Release", 0, NULL, NULL, NULL },
		{ NULL, "", "$T/s/app|dotnet run --project $T/s/app/App.csproj -c Release --no-build -- a b", 0, NULL, NULL, NULL },
		{ NULL, ":CMake info\r", "! solution: $T/s/S.sln  configuration: Release  startup: App", 0, NULL, NULL, NULL },
		/* F5 (SPC m d is not mapped in a C# buffer): built, its assembly asked of MSBuild, then debugged by homeros-clr */
		{ NULL, ":CMake debug\r", "$T/s|dotnet build $T/s/S.sln -c Release", 0, NULL, NULL, NULL },
		{ NULL, "", "$T/s|dotnet msbuild $T/s/app/App.csproj -getProperty:TargetPath -p:Configuration=Release", 0, NULL, NULL, NULL },
		{ NULL, "", "! debug: the program does not start (Output says why)", 0, NULL, NULL, NULL },
		{ NULL, " mb", "! dotnet: configuration Debug", 1, NULL, NULL, NULL },   /* MSBuild silent: said */
		{ NULL, ":CMake debug\r", "$T/s|dotnet build $T/s/S.sln -c Debug", 0, NULL, NULL, NULL },
		{ NULL, "", "$T/s|dotnet msbuild $T/s/app/App.csproj -getProperty:TargetPath -p:Configuration=Debug", 0, NULL, NULL, NULL },
		{ NULL, "", "! dotnet: no assembly to debug (msbuild -getProperty:TargetPath said nothing)", 0, NULL, NULL, NULL },
		{ NULL, " mb", "! dotnet: configuration Release", 2, NULL, NULL, NULL },
		{ NULL, ":CMake bogus\r", "! dotnet: unknown subcommand 'bogus'", 0, NULL, NULL, NULL },
		{ "x/a/A.cs", " mm", "$T/x|dotnet build $T/x/X.slnx -c Debug", 0, NULL, NULL, NULL },
		{ NULL, " mt", "! dotnet: startup project B", 2, "Startup project", NULL, NULL },   /* by name */
		{ "c/sub/F.cs", " mm", "$T/c|dotnet build $T/c/C.csproj -c Debug", 0, NULL, NULL, NULL },
		{ NULL, " mt", "! dotnet: startup project C", 0, NULL, NULL, NULL },   /* a project alone is its own */
		{ "c/sub2/k/G.cs", " mm", "$T/c/sub2|dotnet build $T/c/sub2/S2.csproj -c Debug", 0, NULL, NULL, NULL },   /* the nearest */
		{ "c/sub/F.cs", " mm", "$T/c|dotnet build $T/c/C.sln -c Debug", 0, NULL, NULL, "c/C.sln" },   /* a solution made since */
		{ "y/q.cs", " mm", "$T/y|dotnet build $T/y/Y.slnx -c Debug", 0, NULL, NULL, NULL },   /* a .slnx before a .sln */
		{ "s/inner/q.cs", " mm", "$T/s/inner|dotnet build $T/s/inner/I.sln -c Debug", 0, NULL, NULL, NULL },   /* the nearest */
		{ "m/P.cs", " mt", "! dotnet: startup project App", 0, NULL, NULL, NULL },
		{ NULL, " mb", "! dotnet: configuration Release", 2, NULL, NULL, NULL },
		{ "m/x.cpp", ":CMake info\r", "! root: $T/m  build: $T/m/build  type: Debug  target: (unset)", 0, NULL, NULL, NULL },
		{ "m/P.cs", ":CMake info\r", "! solution: $T/m/M.sln  configuration: Release  startup: App", 0, NULL, NULL, NULL },
		{ "v/a.cs", " mt", "! dotnet: startup project L", 1, "Startup project", "Lib", NULL },
		{ NULL, ":CMake target\r", "! dotnet: startup project Web", 2, NULL, "Tst", NULL },
		{ NULL, ":CMake target\r", "! dotnet: startup project Wk", 3, NULL, NULL, NULL },
		{ "u/a.cs", " mt", "! dotnet: startup project A", 1, "Startup project", "B", NULL },
		{ NULL, ":CMake target\r", "! dotnet: startup project C", 2, "C", "T", NULL },
		{ "n/z.cs", " mm", "! dotnet: no .sln, .slnx or .csproj above this buffer", 0, NULL, NULL, NULL },
		{ NULL, " mr", "! dotnet: no .sln, .slnx or .csproj above this buffer", 0, NULL, NULL, NULL },
	};
	int j = 0;
	for (size_t i = 0; i < sizeof cs / sizeof *cs; i++) {
		for (int k = 0; k < 500 && tools_term(); k++) loop_once(10);   /* the run before ended: its pane closed */
		e.msg[0] = 0;
		if (cs[i].make) put(cs[i].make, "");
		if (cs[i].file) CHECK(!core_edit_file(&e, cs[i].file, 0));
		feed(cs[i].keys);
		if (cs[i].pick) {
			for (int k = 0; k < 500 && !picking(); k++) loop_once(10);
			CHECK(picking());
			if ((cs[i].shows && !strstr(shown, cs[i].shows)) || (cs[i].hides && strstr(shown, cs[i].hides))) printf("C# %zu: picker\n%s\n", i, shown);
			CHECK(!cs[i].shows || strstr(shown, cs[i].shows));
			CHECK(!cs[i].hides || !strstr(shown, cs[i].hides));
			for (int k = 1; k < cs[i].pick; k++) keys_input(&e, 14, 0);   /* C-n */
			keys_input(&e, '\r', 0);
		}
		char m[600];
		for (int k = 0; k < 500; k++, loop_once(10))
			if (*cs[i].want == '!' ? (norm(m, e.msg), !strcmp(m, cs[i].want + 2)) : logged(got, 64) > j) break;
		if (*cs[i].want == '!') { if (strcmp(m, cs[i].want + 2)) printf("C# %zu: said %s\n", i, m); CHECK(!strcmp(m, cs[i].want + 2)); continue; }
		if (logged(got, 64) <= j) printf("C# %zu: nothing ran; said %s\n", i, e.msg);
		CHECK(logged(got, 64) > j);
		if (strcmp(got[j], cs[i].want)) printf("C# %zu: %s\n   not %s\n", i, got[j], cs[i].want);
		CHECK(!strcmp(got[j++], cs[i].want));
	}
	/* SPC m n, Visual Studio's Run Tests in a test method or class: the
	   one the language server's symbols put the cursor in; through a
	   stand-in server giving csharp-ls's answer for this file
	   (tests/test_tools_cmake_cs.json, recorded with 0.28.0, but Inner's
	   range ends at its line's end, not at the next line's start, as other
	   servers end a range) */
	feed(":e x/a/A.cs\r mn");   /* opened before any server: none */
	for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
	CHECK(!strcmp(e.msg, "dotnet: no language server to find the test at the cursor"));
	snprintf(path, sizeof path, "%s/bin/csharp-ls", T);
	CHECK(!symlink(csls, path));
	put("s/tests/T.cs",
	    "namespace Shop.Tests;\n"
	    "\n"
	    "public class CartTests\n"
	    "{\n"
	    "    [Fact]\n"
	    "    public void Adds()\n"
	    "    {\n"
	    "        string s = \"x\";\n"
	    "        Assert.Equal(1, s.Length);\n"
	    "    }\n"
	    "\n"
	    "    [Theory]\n"
	    "    [InlineData(2)]\n"
	    "    public void Twice(int n)\n"
	    "    {\n"
	    "        Assert.Equal(n, n);\n"
	    "    }\n"
	    "\n"
	    "    public class Nested\n"
	    "    {\n"
	    "        [Fact] public void Inner() { }\n"
	    "    }\n"
	    "}\n"
	    );
	CHECK(!core_edit_file(&e, "s/tests/T.cs", 0) && e.buf->lsp);
	static const struct { size_t line; const char *want; } at[] = {
		{ 7, "FullyQualifiedName=Shop.Tests.CartTests.Adds" },
		{ 4, "FullyQualifiedName=Shop.Tests.CartTests.Adds" },   /* its attribute's line: in its range */
		{ 10, "FullyQualifiedName=Shop.Tests.CartTests.Twice" },   /* Adds's range ends where Twice's begins */
		{ 15, "FullyQualifiedName=Shop.Tests.CartTests.Twice" },
		{ 20, "FullyQualifiedName=Shop.Tests.CartTests+Nested.Inner" },
		{ 3, "FullyQualifiedName~Shop.Tests.CartTests." },   /* the class: its own tests */
		{ 18, "FullyQualifiedName~Shop.Tests.CartTests+Nested." },
		{ 0, NULL },   /* the namespace alone */
	};
	for (size_t i = 0; i < sizeof at / sizeof *at; i++) {
		e.msg[0] = 0;
		core_goto(&e, at[i].line, 0);
		feed(" mn");
		char w[600];
		snprintf(w, sizeof w, "$T/s|dotnet test $T/s/S.sln -c Release --filter %s", at[i].want ? at[i].want : "");
		for (int k = 0; k < 500 && (at[i].want ? logged(got, 64) <= j : !e.msg[0]); k++) loop_once(10);
		if (!at[i].want) { CHECK(!strcmp(e.msg, "dotnet: no test class or method at the cursor")); continue; }
		if (logged(got, 64) <= j) printf("SPC m n at %zu: nothing; said %s (logged %d, j %d)\n", at[i].line, e.msg, logged(got, 64), j);
		CHECK(logged(got, 64) > j);
		if (strcmp(got[j], w)) printf("SPC m n at %zu: %s\n   not %s\n", at[i].line, got[j], w);
		CHECK(!strcmp(got[j++], w));
		for (int k = 0; k < 500 && tools_term(); k++) loop_once(10);
	}
	/* after PR 335's review: a generic class is dotnet's Gen`2, a name outside ASCII is whole, a class in an
	   interface is a level; the line asked about is the one at the key, though the cursor moves before the
	   answer (the stand-in answers U.cs late) */
	put("s/tests/U.cs",
	    "namespace Shop.Tests;\n"
	    "\n"
	    "public class Gen <T, U> : Base<T>, I\n"
	    "{\n"
	    "    [Fact] public void InGeneric() { }\n"
	    "}\n"
	    "public class \303\234berpr\303\274fung\n"
	    "{\n"
	    "    [Fact] public void Pr\303\274ft() { }\n"
	    "}\n"
	    "public interface I\n"
	    "{\n"
	    "    public class Deep\n"
	    "    {\n"
	    "        [Fact] public void T3() { }\n"
	    "    }\n"
	    "}\n");
	CHECK(!core_edit_file(&e, "s/tests/U.cs", 0) && e.buf->lsp);
	static const struct { size_t line; const char *want; } un[] = {
		{ 4, "FullyQualifiedName=Shop.Tests.Gen`2.InGeneric" },
		{ 8, "FullyQualifiedName=Shop.Tests.\303\234berpr\303\274fung.Pr\303\274ft" },
		{ 14, "FullyQualifiedName=Shop.Tests.I+Deep.T3" },
	};
	for (size_t i = 0; i < sizeof un / sizeof *un; i++) {
		core_goto(&e, un[i].line, 0);
		feed(" mn");
		core_goto(&e, 0, 0);   /* before the answer */
		char w[600];
		snprintf(w, sizeof w, "$T/s|dotnet test $T/s/S.sln -c Release --filter %s", un[i].want);
		for (int k = 0; k < 500 && logged(got, 64) <= j; k++) loop_once(10);
		if (logged(got, 64) <= j) printf("SPC m n at U.cs:%zu: nothing, said %s\n", un[i].line, e.msg);
		CHECK(logged(got, 64) > j);
		if (strcmp(got[j], w)) printf("SPC m n at U.cs:%zu: %s\n   not %s\n", un[i].line, got[j], w);
		CHECK(!strcmp(got[j++], w));
		for (int k = 0; k < 500 && tools_term(); k++) loop_once(10);
	}
	/* the server's error is said as it is: a % in it is no format */
	put("s/tests/E.cs", "namespace Shop.Tests;\n");
	CHECK(!core_edit_file(&e, "s/tests/E.cs", 0) && e.buf->lsp);
	e.msg[0] = 0;
	feed(" mn");
	for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
	if (!strstr(e.msg, ": -32603: bad %s%s%s%s%n")) printf("SPC m n, the server's error: said %s\n", e.msg);
	CHECK(strstr(e.msg, ": -32603: bad %s%s%s%s%n"));
	CHECK(!core_edit_file(&e, "s/tests/T.cs", 0));
	e.msg[0] = 0;
	core_goto(&e, 7, 0);
	feed(" mn:e x/a/A.cs\r");   /* the answer comes to another buffer: not its symbols */
	for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
	CHECK(!strcmp(e.msg, "dotnet: no test class or method at the cursor"));
	e.msg[0] = 0;
	/* gd into framework code: the decompiled source csharp/metadata
	   answers, written to the state directory, with no server of its own */
	CHECK(!core_edit_file(&e, "s/tests/T.cs", 0));
	core_goto(&e, 7, 9);
	e.msg[0] = 0;
	feed("gd");
	snprintf(path, sizeof path, "%s/homeros/csharp/System.Runtime/System.String.cs", T);
	for (int k = 0; k < 500 && strcmp(e.buf->full, path); k++) loop_once(10);
	if (strcmp(e.buf->full, path)) printf("gd: in %s, said %s\n", e.buf->full, e.msg);
	CHECK(!strcmp(e.buf->full, path) && e.win->line == 12 && e.win->col == 28 && !e.buf->lsp);
	/* a decompiled file whose names would put it out of the state folder is not written: no place */
	/* (each name alone: the assembly ../../evil, the assembly .., the symbol ../pwned) */
	static const char *const out[] = { "evil/pwned.cs", "homeros/pwned.cs", "homeros/csharp/pwned.cs" };
	for (int i = 0; i < 3; i++) {
		char v[32];
		snprintf(v, sizeof v, "s/tests/V%d.cs", i + 1);
		put(v, "namespace Shop.Tests;\nclass V { string s; }\n");
		CHECK(!core_edit_file(&e, v, 0) && e.buf->lsp);
		core_goto(&e, 1, 10);
		e.msg[0] = 0;
		feed("gd");
		for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
		snprintf(path, sizeof path, "%s/%s", T, out[i]);
		if (!access(path, F_OK) || !strstr(e.buf->full, v + 8)) printf("gd to a name out of the folder (%s): in %s, said %s\n", v, e.buf->full, e.msg);
		CHECK(access(path, F_OK) && strstr(e.buf->full, v + 8));
	}
	/* two places in two framework files: the first's source (by URI, as sorted: Int32's), the other none, so gd goes to the one place */
	put("s/tests/W.cs", "namespace Shop.Tests;\nclass W { string s; }\n");
	CHECK(!core_edit_file(&e, "s/tests/W.cs", 0) && e.buf->lsp);
	core_goto(&e, 1, 10);
	e.msg[0] = 0;
	feed("gd");
	snprintf(path, sizeof path, "%s/homeros/csharp/System.Runtime/System.Int32.cs", T);
	for (int k = 0; k < 500 && strcmp(e.buf->full, path); k++) loop_once(10);
	if (strcmp(e.buf->full, path) || e.win->line != 12 || e.win->col != 28) printf("gd to two framework files: in %s %zu:%zu, said %s\n", e.buf->full, e.win->line, e.win->col, e.msg);
	CHECK(!strcmp(e.buf->full, path) && e.win->line == 12 && e.win->col == 28);
	e.msg[0] = 0;
	feed(":e p/src/deep/x.cpp\r:CMake nearest\r");   /* SPC m n is not mapped in a C++ buffer */
	for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
	CHECK(!strcmp(e.msg, "cmake: test at the cursor is C#'s"));
	CHECK(!core_edit_file(&e, "s/tests/T.cs", 0));
	feed(":CMake info\r");   /* a C# key last, which runs nothing: Zig's keys below must turn dotnet's runs off, dotnet installed or not */
	for (int i = 0; i < 10; i++) loop_once(10);
	CHECK(logged(got, 64) == j);   /* nothing more ran: no file compiled alone */
	for (int i = 0; i < 500 && tools_term(); i++) loop_once(10);

	/* the real dotnet, when it is on $PATH (CI's runner has it): an
	   error in the quickfix list, then the program run after a good build */
	setenv("PATH", path0, 1);
	if (system("dotnet --version >/dev/null 2>&1")) printf("test_tools_cmake: no dotnet on $PATH, the real .NET part not run\n");
	else {
		put("d/D.csproj", "<Project Sdk=\"Microsoft.NET.Sdk\"><PropertyGroup><OutputType>Exe</OutputType><TargetFramework>net8.0</TargetFramework>"
		    "<RollForward>LatestMajor</RollForward><UseAppHost>false</UseAppHost></PropertyGroup></Project>\n");   /* no apphost: nix's dotnet on another distribution cannot load it */
		put("d/Directory.Build.rsp", "-nodeReuse:false -p:UseSharedCompilation=false\n");   /* no build servers left running after the test (measured: without it VBCSCompiler stays) */
		put("d/Program.cs", "int x = \"s\";\n");
		CHECK(!core_edit_file(&e, "d/Program.cs", 0));
		feed(" mm");
		until("Compilation exited abnormally with code 1");
		CHECK(!tools_qf(&e, 1) && strstr(e.buf->full, "/d/Program.cs") && e.win->line == 0 && e.win->col == 8);
		put("d/Program.cs", "System.IO.File.WriteAllText(\"ran\", string.Join(\",\", args));\n");
		feed(":CMake run a b\r");
		until("Compilation finished");
		for (int i = 0; i < 3000 && (stat("d/ran", &st) || st.st_size < 3); i++) loop_once(10);
		FILE *rf = fopen("d/ran", "r");
		char ran[16] = "";
		CHECK(rf && fgets(ran, sizeof ran, rf) && !fclose(rf) && !strcmp(ran, "a,b"));
		/* its pane closes once dotnet run ends: till then the pane's terminal takes every key (term_key), so
		   Zig's keys below would reach the program, not the editor (CI's runner ends it late) */
		for (int i = 0; i < 3000 && tools_term(); i++) loop_once(10);
		CHECK(!tools_term());
	}

	zig_keys();
	lean_keys();
	go_keys();
	free(path0);
	snprintf(path, sizeof path, "rm -rf %s", T);
	CHECK(!system(path));
	core_free(&e);
	printf("test_tools_cmake: ok\n");
	return 0;
}
