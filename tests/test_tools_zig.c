/* requirements (design/FEATURES.md): F5.8 */
/* Zig's SPC m m, r, t and n (tools.h): each key runs, in the directory it
   should, what Neovim's compiler/zig_build.vim and zig_test.vim (a
   project) or Doom's zig-mode (a file alone) run, through a stand-in zig
   that logs its arguments and directory; SPC m n the test the cursor is
   in, from each line of a file of tests as zig fmt lays them out.  Real
   zig runs in tests/flow_zig.txt. */
#include <limits.h>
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
static char T[PATH_MAX];

static void put(const char *f, const char *s)
{
	char c[2 * PATH_MAX];
	snprintf(c, sizeof c, "/bin/mkdir -p \"$(/usr/bin/dirname \"%s\")\"", f);
	CHECK(!system(c));
	FILE *o = fopen(f, "w");
	CHECK(o && fputs(s, o) >= 0 && !fclose(o));
}

static void feed(const char *k) { for (; *k; k++) keys_input(&e, *k, 0); }

/* the log, T as $T and the scratch binary as OUT, its lines joined by
   " / ", once n lines are there (or 5 s passed) and the editor is idle */
static const char *logged(int n)
{
	static char out[2048];
	char l[1024], p[PATH_MAX + 8];
	snprintf(p, sizeof p, "%s/log", T);
	for (int i = 0, k = 0; i < 500; i++, loop_once(10)) {
		FILE *f = fopen(p, "r");
		for (k = 0; f && fgets(l, sizeof l, f); k++) {}
		if (f) fclose(f);
		if (k >= n) break;
	}
	for (int i = 0; i < 20; i++) loop_once(10);
	FILE *f = fopen(p, "r");
	*out = 0;
	while (f && fgets(l, sizeof l, f)) {
		l[strcspn(l, "\n")] = 0;
		char *o = strstr(l, "/homeros/zig/");
		if (o) strcpy(o - strlen(T), "OUT");   /* the scratch binary ends the line */
		if (*out) strcat(out, " / ");
		for (char *s = l, *t; ; s = t + strlen(T)) {
			if (!(t = strstr(s, T))) { strncat(out, s, sizeof out - strlen(out) - 1); break; }
			strncat(out, s, (size_t)(t - s)), strcat(out, "$T");
		}
	}
	if (f) fclose(f);
	remove(p);
	return out;
}

/* key in file f gives log want (n lines) */
static void run(const char *f, const char *key, int n, const char *want)
{
	CHECK(!core_edit_file(&e, f, 0));
	feed(key);
	const char *got = logged(n);
	if (strcmp(got, want)) printf("%s %s: %s\n   not %s (%s)\n", f, key, got, want, e.msg);
	CHECK(!strcmp(got, want));
}

static const char tests[] =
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
	"}\n";

int main(void)
{
	char tmp[] = "/tmp/tools_zigXXXXXX", p[PATH_MAX + 32];
	CHECK(mkdtemp(tmp) && realpath(tmp, T) && !chdir(T));
	setenv("SHELL", "/bin/sh", 1);
	setenv("T", T, 1);
	setenv("XDG_STATE_HOME", T, 1);
	put("bin/zig", "#!/bin/sh\n[ \"$1\" = version ] && echo 0.17.1 && exit\necho \"$PWD|$*\" >> \"$T/log\"\n"
	               "for a; do case \"$a\" in -femit-bin=*) printf '#!/bin/sh\\necho \"$PWD|ran\" >> \"$T/log\"\\n' > \"${a#-femit-bin=}\"; chmod +x \"${a#-femit-bin=}\";; esac; done\n");
	CHECK(!chmod("bin/zig", 0755));
	snprintf(p, sizeof p, "%s/bin:/bin:/usr/bin", T);
	setenv("PATH", p, 1);
	e.rows = 24, e.cols = 80;
	CHECK(!core_open(&e, NULL));

	/* a project: its root, the nearest build.zig */
	put("p/build.zig", "");
	put("p/src/a.zig", tests);
	run("p/src/a.zig", " mm", 1, "$T/p|build");
	run("p/src/a.zig", " mt", 1, "$T/p|build test");
	run("p/src/a.zig", " mr", 2, "$T/p|build / $T/p|build run");
	/* a file alone: built into its scratch binary, run in its directory */
	put("q/b.zig", "pub fn main() void {}\n");
	run("q/b.zig", " mm", 1, "$T/q|build-exe $T/q/b.zig -femit-bin=OUT");
	run("q/b.zig", " mr", 2, "$T/q|build-exe $T/q/b.zig -femit-bin=OUT / $T/q|ran");
	run("q/b.zig", " mt", 1, "$T/q|test $T/q/b.zig");
	/* the file is written first, as zig reads it from disk */
	CHECK(!core_edit_file(&e, "q/b.zig", 0));
	feed("Oconst x = 1;\033");
	feed(" mm");
	logged(1);
	FILE *f = fopen("q/b.zig", "r");
	char l[64];
	CHECK(f && fgets(l, sizeof l, f) && !strcmp(l, "const x = 1;\n") && !fclose(f));

	/* SPC m n from every line: the test the cursor is in */
	static const char *const want[] = {
		NULL, NULL, "one", "one", "one", "one", "one", NULL, NULL, NULL,
		"two", "two", "two", NULL, NULL, "inner \"q\"", "inner \"q\"", "inner \"q\"", NULL, NULL,
		NULL, "", "", "",
	};
	for (int i = 0; i < (int)(sizeof want / sizeof *want); i++) {
		char k[32], w[256];
		snprintf(k, sizeof k, "%dG mn", i + 1);
		if (!want[i]) {
			CHECK(!core_edit_file(&e, "p/src/a.zig", 0));
			feed(k);
			if (strcmp(e.msg, "zig: the cursor is in no test")) printf("line %d: %s\n", i + 1, e.msg);
			CHECK(!strcmp(e.msg, "zig: the cursor is in no test") && !*logged(0));
			continue;
		}
		snprintf(w, sizeof w, "$T/p|test $T/p/src/a.zig%s%s", *want[i] ? " --test-filter " : "", want[i]);
		run("p/src/a.zig", k, 1, w);
	}
	/* C++'s keys are not Zig's */
	CHECK(!core_edit_file(&e, "p/src/a.zig", 0));
	feed(" mg");
	CHECK(!*logged(0));
	printf("test_tools_zig: SPC m m, r, t in a project and alone, SPC m n from %d lines\n", (int)(sizeof want / sizeof *want));
	return 0;
}
