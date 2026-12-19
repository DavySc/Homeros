/* PR 261's review: what SPC m n and its siblings do on inputs the PR's own
   test (tests/test_tools_zig.c) does not try.  Same harness, a stand-in zig
   that logs its directory and each argument in [ ].  Prints a table; a
   line starting "DIFF" is a finding of reviews/pr-261.md.
   Run: reviews/pr-261-repro/run.sh */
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
static int diffs;

static void put(const char *f, const char *s)
{
	char c[2 * PATH_MAX];
	snprintf(c, sizeof c, "/bin/mkdir -p \"$(/usr/bin/dirname \"%s\")\"", f);
	CHECK(!system(c));
	FILE *o = fopen(f, "w");
	CHECK(o && fputs(s, o) >= 0 && !fclose(o));
}

static void feed(const char *k) { for (; *k; k++) keys_input(&e, *k, 0); }

/* the log's lines joined by " / ", T as $T, after n lines or 3 s */
static const char *logged(int n)
{
	static char out[8192];
	char l[4096], p[PATH_MAX + 8];
	snprintf(p, sizeof p, "%s/log", T);
	for (int i = 0, k = 0; i < (n ? 300 : 30); i++, loop_once(10)) {
		FILE *f = fopen(p, "r");
		for (k = 0; f && fgets(l, sizeof l, f); k++) {}
		if (f) fclose(f);
		if (n && k >= n) break;
	}
	for (int i = 0; i < 20; i++) loop_once(10);
	FILE *f = fopen(p, "r");
	*out = 0;
	while (f && fgets(l, sizeof l, f)) {
		l[strcspn(l, "\n")] = 0;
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

/* file f holding s, the cursor put by keys k, then SPC m n: the log or the
   message, against want */
static void at(const char *what, const char *f, const char *s, const char *k, const char *want)
{
	char got[8192];
	put(f, s);
	e.msg[0] = 0;
	CHECK(!core_edit_file(&e, f, 0));
	feed(k);
	feed(" mn");
	const char *l = logged(strncmp(want, "msg:", 4) ? 1 : 0);
	snprintf(got, sizeof got, "%s%.8000s", *l ? "" : "msg:", *l ? l : e.msg);
	int same = !strcmp(got, want);
	diffs += !same;
	printf("%s %s\n     got  %s\n     want %s\n", same ? "same" : "DIFF", what, got, want);
}

int main(void)
{
	char tmp[] = "/tmp/review261XXXXXX", p[PATH_MAX + 32];
	struct stat st;
	CHECK(mkdtemp(tmp) && realpath(tmp, T) && !chdir(T));
	setenv("SHELL", "/bin/sh", 1);
	setenv("T", T, 1);
	setenv("XDG_STATE_HOME", T, 1);
	put("bin/zig", "#!/bin/sh\n[ \"$1\" = version ] && echo 0.17.1 && exit\n{ printf '%s|' \"$PWD\"; for a; do printf '[%s]' \"$a\"; done; echo; } >> \"$T/log\"\n");
	CHECK(!chmod("bin/zig", 0755));
	snprintf(p, sizeof p, "%s/bin:/bin:/usr/bin", T);
	setenv("PATH", p, 1);
	e.rows = 24, e.cols = 80;
	CHECK(!core_open(&e, NULL));
	put("p/build.zig", "");
#define NONE "msg:zig: the cursor is in no test"
#define F "p/a.zig"
#define W(name) "$T/p|[test][$T/p/a.zig][--test-filter][" name "]"

	puts("--- layouts zig fmt keeps (zig fmt 0.17.1 leaves each as it is: zigfmt.sh) ---");
	at("1 a comment after the {", F, "test \"c\" { // why\n    _ = 1;\n}\n", "2G", W("c"));
	at("2 an empty test, cursor on it", F, "test \"e\" {}\n", "1G", W("e"));
	at("3 test after an empty test: the empty one is not taken", F, "test \"e\" {}\n\ntest \"f\" {\n    _ = 1;\n}\n", "4G", W("f"));
	at("4 \\t in a name is a tab to zig", F, "test \"a\\tb\" {\n    _ = 1;\n}\n", "2G", W("a\tb"));
	at("5 \\x41 in a name is A to zig", F, "test \"\\x41b\" {\n    _ = 1;\n}\n", "2G", W("Ab"));
	at("6 a name with ' $ ` space and UTF-8 reaches zig whole", F, "test \"it's $HOME `id` \xc3\xa9 \xe6\x97\xa5\" {\n    _ = 1;\n}\n", "2G", W("it's $HOME `id` \xc3\xa9 \xe6\x97\xa5"));
	at("7 a line of a multiline string that reads as a }", F, "test \"m\" {\n    const s =\n        \\\\}\n        \\\\test \"no\" {\n    ;\n    _ = s;\n}\n", "6G", W("m"));
	at("8 a comment that reads as a test", F, "test \"m\" {\n    // test \"no\" {\n    _ = 1;\n}\n", "3G", W("m"));
	at("9 a test in a struct in a struct, after a closed sibling", F,
	   "const A = struct {\n    const B = struct {\n        test \"x\" {\n            _ = 1;\n        }\n        test \"y\" {\n            _ = 2;\n        }\n    };\n    fn f() void {}\n};\n", "7G", W("y"));
	at("10 a function after it in B is in no test", F,
	   "const A = struct {\n    const B = struct {\n        test \"x\" {\n            _ = 1;\n        }\n    };\n    fn f() void {\n        _ = 1;\n    }\n};\n", "8G", NONE);
	at("11 a struct declared in a test, the cursor after it", F, "test \"o\" {\n    const S = struct {\n        fn f() void {}\n    };\n    _ = S;\n}\n", "5G", W("o"));
	at("12 the last line, no newline at the end", F, "test \"l\" {\n    _ = 1;\n}", "3G", W("l"));
	at("13 an empty file", F, "", "", NONE);
	at("14 CRLF line ends", F, "test \"r\" {\r\n    _ = 1;\r\n}\r\n\r\nfn f() void {}\r\n", "2G", W("r"));
	at("15 CRLF, after the test", F, "test \"r\" {\r\n    _ = 1;\r\n}\r\n\r\nfn f() void {}\r\n", "5G", NONE);
	{
		static char s[2048], w[1024];
		char nm[600];
		memset(nm, 'n', 520), nm[520] = 0;
		snprintf(s, sizeof s, "test \"%s\" {\n    _ = 1;\n}\n", nm);
		snprintf(w, sizeof w, W("%s"), nm);
		at("16 a name of 520 bytes (a line past the 511 read)", F, s, "2G", w);
		memset(nm, 'n', 300), nm[300] = 0;
		snprintf(s, sizeof s, "test \"%s\" {\n    _ = 1;\n}\n", nm);
		snprintf(w, sizeof w, W("%s"), nm);
		at("17 a name of 300 bytes (past nm's 255)", F, s, "2G", w);
	}
	puts("--- before the first :w (zig fmt has not run yet) ---");
	at("18 no blank before the {", F, "test \"u\"{\n    _ = 1;\n}\n", "2G", W("u"));
	at("19 tabs for the indent, a test in a struct", F, "const S = struct {\n\ttest \"t\" {\n\t\t_ = 1;\n\t}\n};\n", "3G", W("t"));

	puts("--- a path with a blank, a quote and a $ ---");
	at("20 the file's path quoted for the shell", "p/it's x/a $b.zig", "test \"q\" {\n    _ = 1;\n}\n", "2G", "$T/p|[test][$T/p/it's x/a $b.zig][--test-filter][q]");

	puts("--- work done for nothing ---");
	snprintf(p, sizeof p, "%s/homeros/zig", T);
	printf("%s 21 in a project (no file-alone binary is ever made) %s %s\n", stat(p, &st) ? "same" : "DIFF", p, stat(p, &st) ? "is not made" : "was made");
	diffs += !stat(p, &st);
	printf("test_review261: %d DIFF\n", diffs);
	return 0;
}
