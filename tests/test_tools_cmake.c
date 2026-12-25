/* requirements (design/FEATURES.md): F5.2 F5.8 F5.12 */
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

/* the picker is open: it draws over the windows */
static int picking(void)
{
	static Grid g;
	Cell blank;
	CHECK(!grid_resize(&g, e.rows, e.cols));
	blank = g.c[0];
	tools_draw(&e, &g);
	for (int i = 0; i < e.rows * e.cols; i++) if (!grid_cell_eq(&g.c[i], &blank)) return 1;
	return 0;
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
	if (strcmp(got, want)) printf("%s %s: %s\n   not %s (%s)\n", f, key, got, want, e.msg);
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

	/* a project: its root, the nearest build.zig; SPC m r runs zig build run on its terminal */
	put("zp/build.zig", "");
	put("zp/src/a.zig", ztests);
	zkey("zp/src/a.zig", " mm", 1, "$T/zp|build");
	zkey("zp/src/a.zig", " mt", 1, "$T/zp|build test");
	zkey("zp/src/a.zig", " mr", 2, "$T/zp|build / $T/zp|build run");
	/* a file alone, after a run with arguments and F5's debugging (above): built into its
	   scratch binary, then run alone, in its directory, its path quoted */
	put("it's/b.zig", "pub fn main() void {}\n");
	zkey("it's/b.zig", " mm", 1, "$T/it's|build-exe $T/it's/b.zig -femit-bin=OUT");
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

/* Go's SPC m m, r, t, T, n and a, through a stand-in go that logs its
   directory and arguments; real go runs in tests/flow_go.txt.  gotests: a
   file of tests as gofmt lays them out, each line with the test SPC m n
   runs from it (B before it: a benchmark), NULL none. */
static const struct { const char *line, *want; } gotests[] = {
	{ "package a", NULL },
	{ "", NULL },
	{ "// TestDoc says", NULL },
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
	{ "\t\t{\"first\", nil},", "^TestTable$/^first$" },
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
	char tmp[] = "/tmp/tools_cmakeXXXXXX";
	CHECK(mkdtemp(tmp) && realpath(tmp, T) && !chdir(T));
	setenv("SHELL", "/bin/sh", 1);
	setenv("T", T, 1);
	setenv("XDG_STATE_HOME", T, 1);
	char *path0 = strdup(getenv("PATH"));
	setenv("PATH", "/nonexistent", 1);

	/* the recording: a step's lines follow it, in the order they happen */
	char want[24][512], got[24][512], s[512];
	int nw = 0, pick = 0, steps = 0;
	e.rows = 24, e.cols = 80;   /* the terminal's float */
	CHECK(!core_open(&e, NULL));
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
				if (*want[i] != '!' && logged(got, 24) > j) break;
				if (*want[i] == '!' && (norm(m, e.msg), !strcmp(m, want[i] + 2))) break;
			}
			if (*want[i] == '!') { if (strcmp(m, want[i] + 2)) printf("step %d: said %s\n", steps, m); CHECK(!strcmp(m, want[i] + 2)); continue; }
			if (logged(got, 24) <= j) printf("step %d: nothing for %s; msg %s\n", steps, want[i], e.msg);
			CHECK(logged(got, 24) > j);
			if (strcmp(got[j], want[i])) printf("step %d: %s\n   not %s\n", steps, got[j], want[i]);
			CHECK(!strcmp(got[j++], want[i]));
		}
		for (int i = 0; i < 10; i++) loop_once(10);
		CHECK(logged(got, 24) == j);   /* nothing more ran */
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
	for (int i = 0; i < 500 && logged(got, 24) < 2; i++) loop_once(10);
	CHECK(logged(got, 24) == 2 && !strcmp(got[1], path));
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
	struct stat st;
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
	for (const char *const *f = (const char *const[]){ "e/notes.txt", "e/q.sql", NULL }; *f; f++) {
		CHECK(!core_edit_file(&e, *f, 0));
		keys_input(&e, KEY_F5, 0);   /* not in other files; in a .sql one it is SQL's */
		for (int i = 0; i < 20; i++) loop_once(10);
		if (!strncmp(e.msg, "debug: ", 7) || (f[1] ? 0 : !strstr(e.msg, "onnect"))) { fprintf(stderr, "F5 in %s: %s\n", *f, e.msg); CHECK(0); }
	}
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

	zig_keys();
	go_keys();
	free(path0);
	snprintf(path, sizeof path, "rm -rf %s", T);
	CHECK(!system(path));
	core_free(&e);
	printf("test_tools_cmake: ok\n");
	return 0;
}
