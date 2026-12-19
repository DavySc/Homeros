/* PR 261's review, second pass (head 02c21fff): the finder after the fixes.
   Harness of test_review261.c.  Run: reviews/pr-261-repro/run.sh b
   First pass's text: what SPC m n and its siblings do on inputs the PR's own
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

	#define ESC "msg:zig: a test name with escapes cannot be filtered"
	puts("--- finding 3's layouts ---");
	at("1 a comment after the {", F, "test \"c\" { // why\n    _ = 1;\n}\n", "2G", W("c"));
	at("2 an empty test, cursor on it", F, "test \"e\" {}\n", "1G", W("e"));
	at("3 the line after an empty test is in no test", F, "test \"e\" {}\nconst z = 1;\n", "2G", NONE);
	at("4 test after an empty test", F, "test \"e\" {}\n\ntest \"f\" {\n    _ = 1;\n}\n", "4G", W("f"));
	at("5 an empty test with a comment after it, cursor on it", F, "test \"n\" {} // why\nconst z = 1;\n", "1G", W("n"));
	at("6 and the line after it", F, "test \"n\" {} // why\nconst z = 1;\n", "2G", NONE);
	at("7 a comment after the { that holds a \" and a }", F, "test \"c\" { // \"q\" }\n    _ = 1;\n}\n", "2G", W("c"));
	at("8 a comment after the { that is only }", F, "test \"c\" { //}\n    _ = 1;\n}\n", "2G", W("c"));
	at("9 a { in the name", F, "test \"a{b\" {\n    _ = 1;\n}\n", "2G", W("a{b"));
	at("10 {} in the name, the cursor in its body", F, "test \"x {}\" {\n    _ = 1;\n}\n", "2G", W("x {}"));
	at("11 a name that ends in \\\\ (one backslash to zig)", F, "test \"a\\\\\" {\n    _ = 1;\n}\n", "2G", W("a\\"));
	at("12 an empty decltest, cursor on it", F, "fn two() void {}\ntest two {}\n", "2G", W("two"));
	at("13 a struct's empty test, then a sibling function", F, "const S = struct {\n    test \"s\" {}\n    fn f() void {\n        _ = 1;\n    }\n};\n", "4G", NONE);
	puts("--- CRLF (the trim loop is gone) ---");
	at("14 CRLF, in the test", F, "test \"r\" {\r\n    _ = 1;\r\n}\r\n\r\nfn f() void {}\r\n", "2G", W("r"));
	at("15 CRLF, on the test's line", F, "test \"r\" {\r\n    _ = 1;\r\n}\r\n\r\nfn f() void {}\r\n", "1G", W("r"));
	at("16 CRLF, after the test", F, "test \"r\" {\r\n    _ = 1;\r\n}\r\n\r\nfn f() void {}\r\n", "5G", NONE);
	at("17 CRLF, an empty test, cursor on it", F, "test \"e\" {}\r\nconst z = 1;\r\n", "1G", W("e"));
	at("18 CRLF, the line after an empty test", F, "test \"e\" {}\r\nconst z = 1;\r\n", "2G", NONE);
	at("19 CRLF, a decltest", F, "fn two() void {}\r\ntest two {\r\n    two();\r\n}\r\n", "3G", W("two"));
	at("20 CRLF, test {", F, "test {\r\n    _ = 1;\r\n}\r\n", "2G", "$T/p|[test][$T/p/a.zig]");
	at("21 blanks after the { (before :w)", F, "test \"b\" {   \n    _ = 1;\n}\n", "2G", W("b"));
	at("22 the last line, no newline at the end", F, "test \"l\" {\n    _ = 1;\n}", "3G", W("l"));
	at("23 the file is one line, no newline", F, "test \"l\" {", "1G", W("l"));
	puts("--- finding 2's escapes ---");
	at("24 \\t", F, "test \"a\\tb\" {\n    _ = 1;\n}\n", "2G", ESC);
	at("25 \\x41", F, "test \"\\x41b\" {\n    _ = 1;\n}\n", "2G", ESC);
	at("26 \\u{e9}", F, "test \"\\u{e9}\" {\n    _ = 1;\n}\n", "2G", ESC);
	at("27 \\n", F, "test \"a\\nb\" {\n    _ = 1;\n}\n", "2G", ESC);
	at("28 \\'", F, "test \"a\\'b\" {\n    _ = 1;\n}\n", "2G", ESC);
	at("29 \\\\t is a backslash and a t, no escape", F, "test \"a\\\\tb\" {\n    _ = 1;\n}\n", "2G", W("a\\tb"));
	at("30 \\\" then \\t", F, "test \"a\\\"\\tb\" {\n    _ = 1;\n}\n", "2G", ESC);
	at("31 an empty test with an escape, cursor on it", F, "test \"a\\tb\" {}\n", "1G", ESC);
	at("32 an empty test with an escape above another test: not refused", F, "test \"a\\tb\" {}\ntest \"f\" {\n    _ = 1;\n}\n", "3G", W("f"));
	at("33 an escape in a test closed above the cursor: in no test", F, "test \"a\\tb\" {\n    _ = 1;\n}\nconst z = 1;\n", "4G", NONE);
	puts("--- before the first :w ---");
	at("34 a body on the test's line, the cursor after it (zig fmt splits it)", F, "test \"o\" { _ = 1; }\nconst z = 1;\n", "2G", NONE);
	at("35 { } with a blank, the line after", F, "test \"e\" { }\nconst z = 1;\n", "2G", NONE);
	at("36 no blank before the {", F, "test \"u\"{\n    _ = 1;\n}\n", "2G", W("u"));
	{
		static char s[2048], w[1024];
		char nm[600];
		memset(nm, 'n', 520), nm[520] = 0;
		snprintf(s, sizeof s, "test \"%s\" {\n    _ = 1;\n}\n", nm);
		at("37 a name of 520 bytes (a line past the 511 read)", F, s, "2G", NONE);
		memset(nm, 'n', 300), nm[300] = 0;
		snprintf(s, sizeof s, "test \"%s\" {\n    _ = 1;\n}\n", nm);
		snprintf(w, sizeof w, W("%s"), nm);
		at("38 a name of 300 bytes (nm is 512 now)", F, s, "2G", w);
	}
	puts("--- scratch() only for a file alone ---");
	snprintf(p, sizeof p, "%s/homeros/zig", T);
	printf("%s 39 in a project %s %s\n", stat(p, &st) ? "same" : "DIFF", p, stat(p, &st) ? "is not made" : "was made");
	diffs += !stat(p, &st);
	printf("test_review261b: %d DIFF\n", diffs);
	return 0;
}
