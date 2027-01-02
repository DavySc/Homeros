/* gq.  Its SQL hooks, as Davy's Neovim has them (conform.nvim with
   sqldiff): gq on a .sql buffer formats the operator's lines through
   sqlfmt's range (the whole text formatted, only the changes in those
   lines applied), :Format the whole buffer, and :w, :wq and :x format
   first, every .sql file (Davy, 2026-12-04).
   The expected text is sqlfmt's own edit applied by hand, so this checks
   the wiring; test_sqlfmt checks the formatting against Bombus's command.  gq on
   other buffers is Neovim's, checked by the recorded traces; here only
   that a long paragraph's undo stays linear in its size.  SystemVerilog
   and Verilog go through verible-verilog-format the same way (Davy's
   4-space indent; --lines for gq, the whole text for :Format and :w,
   which formats under a .slang directory); a fake on PATH indents the
   lines it is given and records its arguments.  C and C++ go through
   clang-format so too (--assume-filename, so it finds the .clang-format
   above the file; --lines a:b for gq), and only under a .clang-format:
   elsewhere gq is Neovim's own and :Format and :w leave the text.  C#
   goes through dotnet format, which reads no stdin: a copy beside the
   file, named by its full path, formatted in place and read back, then
   removed; the whole text (gq too, as zig fmt), never on :w.  A formatter
   that fails, hangs or is missing changes nothing.  Zig goes through zig fmt in-process
   (syntax_zig_fmt; test_syntax_zig checks it against zig fmt) on every :w
   and :Format; a file that does not parse is written as it is (the
   write's message is the one shown, so :Format says why). */
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "sqlfmt.h"

static const char SRC[] = "select a,b from t where x=1\nSELECT  c   from u\nselect d from v\n";
static char dir[] = "/tmp/keys_gqXXXXXX", sub[128], file[160];

/* another program's version comes to the path just before our rename */
static const char *race;
int renameat2(int a, const char *p, int b, const char *q, unsigned fl)
{
	if (race && !strcmp(race, q)) {
		FILE *f = fopen("other", "w");
		CHECK(f && fputs("theirs\n", f) >= 0 && !fclose(f) && !rename("other", q));
		race = NULL;
	}
	return (int)syscall(SYS_renameat2, a, p, b, q, fl);
}

/* the next write to a program comes once it no longer reads, as git outside a
   repository on a busy machine (a formatter's own is not next: it would wait) */
static int late;
ssize_t write(int fd, const void *b, size_t n)
{
	struct stat st;
	if (late && !fstat(fd, &st) && S_ISFIFO(st.st_mode)) late = 0, poll(&(struct pollfd){ .fd = fd }, 1, 5000);
	return syscall(SYS_write, fd, b, n);
}

static void keys(Editor *e, const char *s)
{
	for (; *s; s++) keys_feed(e, *s == '\n' ? KEY_ENTER : *s == 27 ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}

static char *text(Editor *e)
{
	static char b[4096];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	return b;
}

/* SRC with sqlfmt's edit for bytes [a, z) of it */
static char *want(size_t a, size_t z)
{
	static char b[4096];
	Text *t = text_new(SRC, sizeof SRC - 1);
	const char *r;
	size_t n;
	CHECK(t && sqlfmt(NULL, t, &a, &z, &r, &n) == 0);
	memcpy(b, SRC, a);
	memcpy(b + a, r, n);
	strcpy(b + a + n, SRC + z);
	text_free(t);
	return b;
}

/* the bytes an undo puts back and takes out */
static size_t undone;
static void count(void *ctx, const Text *t, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	(void)ctx; (void)t; (void)pos; (void)ins;
	undone += ndel + nins;
}

static void load(Editor *e, const char *path)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(SRC, f) >= 0 && !fclose(f));
	CHECK(!core_open(e, path));
}

static char *disk(const char *path)
{
	static char b[4096];
	FILE *f = fopen(path, "r");
	CHECK(f);
	size_t n = fread(b, 1, sizeof b - 1, f);
	b[n] = 0;
	fclose(f);
	return b;
}

static const char SV[] = "module m;\n  wire a;\n  wire b;\nendmodule\n";
static char fake[200], args[200];

/* MODE ok: indents the wires in lines a-b (all without --lines) by 4 and
   writes to stderr, as Verible does with exit 0; fail and hang: the text
   as it is, then exit 1, or sleep */
static void fake_as(const char *mode)
{
	FILE *f = fopen(fake, "w");
	CHECK(f && fprintf(f, "#!/bin/sh\necho \"$*\" > %s\ncase %s in fail) cat; exit 1;; hang) cat; exec sleep 10;; esac\n"
	                     "echo \"verible's notes\" >&2\nr=${2#--lines=}; [ \"$r\" = - ] && r=1-999999\n"
	                     "awk -v a=${r%%-*} -v b=${r#*-} 'NR>=a&&NR<=b{sub(/^  wire/,\"    wire\")}1'\n", args, mode) > 0 && !fclose(f));
	CHECK(!chmod(fake, 0700));
}

static void verilog(void)
{
	char bin[160], sv[176], slang[160], path[4096];
	Editor e;
	snprintf(bin, sizeof bin, "%s/bin", dir);
	snprintf(fake, sizeof fake, "%s/verible-verilog-format", bin);
	snprintf(args, sizeof args, "%s/args", dir);
	snprintf(sv, sizeof sv, "%s/m.sv", sub);
	snprintf(slang, sizeof slang, "%s/.slang", dir);
	snprintf(path, sizeof path, "%s:%s", bin, getenv("PATH"));
	CHECK(!mkdir(bin, 0700) && !setenv("PATH", path, 1));
	fake_as("ok");
	FILE *f = fopen(sv, "w");
	CHECK(f && fputs(SV, f) >= 0 && !fclose(f));
	/* gq on line 3: only it, --lines=3-3; u gives the text back */
	CHECK(!core_open(&e, sv));
	keys(&e, "jjgqq");
	CHECK(!strcmp(text(&e), "module m;\n  wire a;\n    wire b;\nendmodule\n"));
	CHECK(!strcmp(disk(args), "--indentation_spaces=4 --lines=3-3 -\n"));
	keys(&e, "u");
	CHECK(!strcmp(text(&e), SV));
	/* :Format: the whole text, no --lines; the cursor below the edit stays
	   on its character */
	keys(&e, "G$:Format\n");
	CHECK(!strcmp(text(&e), "module m;\n    wire a;\n    wire b;\nendmodule\n"));
	CHECK(e.win->line == 3 && e.win->col == 8);
	CHECK(!strcmp(disk(args), "--indentation_spaces=4 -\n"));
	core_free(&e);
	/* :w formats only under a .slang directory */
	CHECK(!core_open(&e, sv));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(sv), SV));
	CHECK(!mkdir(slang, 0700));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(sv), "module m;\n    wire a;\n    wire b;\nendmodule\n"));
	core_free(&e);
	/* a relative path finds the .slang above the working directory */
	CHECK((f = fopen(sv, "w")) && fputs(SV, f) >= 0 && !fclose(f) && !chdir(sub) && !core_open(&e, "m.sv"));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(sv), "module m;\n    wire a;\n    wire b;\nendmodule\n"));
	core_free(&e);
	/* every Verilog name goes to verible, as Davy's conform.nvim's
	   systemverilog and verilog */
	const char *ext[] = { "svh", "v", "vh" };
	for (int i = 0; i < 3; i++) {
		snprintf(path, sizeof path, "%s/m.%s", sub, ext[i]);
		CHECK((f = fopen(path, "w")) && fputs(SV, f) >= 0 && !fclose(f) && !core_open(&e, path));
		keys(&e, ":Format\n");
		CHECK(!strcmp(text(&e), "module m;\n    wire a;\n    wire b;\nendmodule\n"));
		core_free(&e);
		unlink(path);
	}
	/* failing, hanging (killed after 1 s) and missing: nothing changes */
	f = fopen(sv, "w");
	CHECK(f && fputs(SV, f) >= 0 && !fclose(f));
	const char *bad[] = { "fail", "hang" };
	for (int i = 0; i < 3; i++) {
		if (i < 2) fake_as(bad[i]); else unlink(fake);
		CHECK(!core_open(&e, sv));
		keys(&e, ":Format\n");
		CHECK(!strcmp(text(&e), SV) && strstr(e.msg, "verible-verilog-format"));
		core_free(&e);
	}
	unlink(sv); unlink(args); rmdir(slang); rmdir(bin);
}

/* a fake clang-format: "int  " becomes "int " in lines a:b (all without
   --lines); records its arguments */
static void clang(void)
{
	static const char C[] = "int  a;\nint  b;\nint  c;\n", F[] = "int a;\nint b;\nint c;\n";
	char bin[160], cf[176], mark[160], path[4096], want[600];
	Editor e;
	snprintf(bin, sizeof bin, "%s/cbin", dir);
	snprintf(fake, sizeof fake, "%s/clang-format", bin);
	snprintf(cf, sizeof cf, "%s/m.c", sub);
	snprintf(mark, sizeof mark, "%s/.clang-format", dir);
	snprintf(path, sizeof path, "%s:%s", bin, getenv("PATH"));
	CHECK(!mkdir(bin, 0700) && !setenv("PATH", path, 1));
	FILE *f = fopen(fake, "w");
	CHECK(f && fprintf(f, "#!/bin/sh\necho \"$*\" > %s\nr=${2#--lines=}; [ \"$r\" = \"$2\" ] && r=1:999999\n"
	                     "awk -v a=${r%%%%:*} -v b=${r#*:} 'NR>=a&&NR<=b{sub(/^int  /,\"int \")}1'\n", args) > 0 && !fclose(f));
	CHECK(!chmod(fake, 0700) && (f = fopen(cf, "w")) && fputs(C, f) >= 0 && !fclose(f));
	/* no .clang-format above: gq is Neovim's own (format_lines, which
	   joins), :Format and :w do nothing, and clang-format never runs */
	CHECK(!core_open(&e, cf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), C));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(cf), C));
	keys(&e, "gqj");
	CHECK(!strcmp(text(&e), "int  a; int  b;\nint  c;\n") && access(args, F_OK));
	core_free(&e);
	CHECK((f = fopen(cf, "w")) && fputs(C, f) >= 0 && !fclose(f) && (f = fopen(mark, "w")) && !fclose(f));
	/* under one: gq on line 2 is only it, --lines=2:2 */
	CHECK(!core_open(&e, cf));
	keys(&e, "jgqq");
	CHECK(!strcmp(text(&e), "int  a;\nint b;\nint  c;\n"));
	snprintf(want, sizeof want, "--assume-filename=%s --lines=2:2\n", cf);
	CHECK(!strcmp(disk(args), want));
	/* gq over lines 2 and 3: --lines=2:3 */
	keys(&e, "ugg0jgqj");
	CHECK(!strcmp(text(&e), "int  a;\nint b;\nint c;\n"));
	snprintf(want, sizeof want, "--assume-filename=%s --lines=2:3\n", cf);
	CHECK(!strcmp(disk(args), want));
	/* :Format: the whole text */
	keys(&e, "u:Format\n");
	CHECK(!strcmp(text(&e), F));
	snprintf(want, sizeof want, "--assume-filename=%s\n", cf);
	CHECK(!strcmp(disk(args), want));
	core_free(&e);
	/* :w */
	CHECK((f = fopen(cf, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, cf));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(cf), F));
	core_free(&e);
	/* in a repository :w formats what HEAD does not have: a line changed,
	   one added, none for one deleted; all of a file HEAD lacks; and CR LF
	   lines are the same lines.  gq and :Format as before */
	char cmd[700], ln[176];
	snprintf(cmd, sizeof cmd, "cd %s && git init -q && git config blame.ignoreRevsFile none && git add m.c && git -c user.name=t -c user.email=t@e commit -qm c", sub);
	for (int dos = 0; dos < 2; dos++) {
		CHECK((f = fopen(cf, "w")) && fputs(dos ? "int  a;\r\nint  b;\r\nint  c;\r\n" : C, f) >= 0 && !fclose(f) && !system(cmd));
		unlink(args);
		CHECK(!core_open(&e, cf));
		keys(&e, "ddu:w\n");
		CHECK(!strcmp(text(&e), C) && access(args, F_OK));   /* nothing to format: not run */
		keys(&e, "ggdd:w\n");
		CHECK(!strcmp(text(&e), "int  b;\nint  c;\n") && access(args, F_OK));
		keys(&e, "uGoint  d;\033:w\n");
		CHECK(!strcmp(text(&e), "int  a;\nint  b;\nint  c;\nint d;\n"));
		snprintf(want, sizeof want, "--assume-filename=%s --lines=4:4\n", cf);
		CHECK(!strcmp(disk(args), want));
		/* two places: an argument each */
		keys(&e, "ggA \033:w\n");
		snprintf(want, sizeof want, "--assume-filename=%s --lines=1:1 --lines=4:4\n", cf);
		CHECK(!strcmp(disk(args), want));
		CHECK(!strncmp(text(&e), "int a; \nint  b;\n", 16));
		keys(&e, ":Format\n");
		CHECK(!strcmp(text(&e), "int a; \nint b;\nint c;\nint d;\n"));
		core_free(&e);
		/* a last line without its newline is no change; a symlink's
		   file is compared, not the link */
		CHECK((f = fopen(cf, "w")) && fputs(dos ? "int  a;\r\nint  b;" : "int  a;\nint  b;", f) >= 0 && !fclose(f));
		snprintf(want, sizeof want, "cd %s && git -c user.name=t -c user.email=t@e commit -qam n && ln -s %s/m.c %s/l.c", sub, sub, dir);
		snprintf(ln, sizeof ln, "%s/l.c", dir);
		CHECK(!system(want) && !core_open(&e, ln));
		unlink(args);
		keys(&e, "ddu:w\n");
		CHECK(!strcmp(text(&e), "int  a;\nint  b;\n") && access(args, F_OK));
		keys(&e, "ggA \033:w\n");
		CHECK(!strcmp(text(&e), "int a; \nint  b;\n"));
		core_free(&e);
		unlink(ln);
		snprintf(want, sizeof want, "rm -rf %s/.git", sub);
		if (!dos) CHECK(!system(want));
	}
	char un[200];
	snprintf(un, sizeof un, "%s/new.c", sub);
	CHECK((f = fopen(un, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, un));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(un), F));
	/* a git that does not take the text has compared nothing: all of it is
	   formatted; one that hangs (killed after 5 s) leaves it as it is */
	char git[180];
	snprintf(git, sizeof git, "%s/git", bin);
	for (int hang = 0; hang < 2; hang++) {
		CHECK((f = fopen(git, "w")) && fprintf(f, "#!/bin/sh\n%s\n", hang ? "exec sleep 10" : "exit 0") > 0 && !fclose(f) && !chmod(git, 0700));
		CHECK((f = fopen(un, "w")) && fputs(C, f) >= 0 && !fclose(f));
		late = !hang;
		keys(&e, ":e!\nix\033x:w\n");
		CHECK(!late && !strcmp(disk(un), hang ? C : F));
	}
	unlink(git);
	core_free(&e);
	unlink(un);
	CHECK(!system(want));
	/* C++'s names, a sample of the 21 (test_syntax holds them all) */
	const char *ext[] = { "h", "cpp", "hpp", "cc" };
	char name[200];
	for (int i = 0; i < 4; i++) {
		snprintf(name, sizeof name, "%s/m.%s", sub, ext[i]);
		CHECK((f = fopen(name, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, name));
		keys(&e, ":Format\n");
		CHECK(!strcmp(text(&e), F));
		core_free(&e);
		unlink(name);
	}
	/* one that prints nothing, only a line end, or stops in a line, and says all went well:
	   :w keeps the text, and the message names it */
	const char *broken[] = { "cat >/dev/null", "cat >/dev/null; echo", "head -c 12" };
	for (int i = 0; i < 3; i++) {
		CHECK((f = fopen(fake, "w")) && fprintf(f, "#!/bin/sh\n%s\n", broken[i]) > 0 && !fclose(f));
		CHECK((f = fopen(cf, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, cf));
		keys(&e, ":Format\n");
		CHECK(strstr(e.msg, "clang-format failed"));
		keys(&e, "ix\033x:w\n");
		CHECK(!strcmp(disk(cf), C) && strstr(e.msg, "clang-format failed; ") && strstr(e.msg, " written"));
		core_free(&e);
	}
	/* a file of blanks may come out empty */
	CHECK((f = fopen(fake, "w")) && fputs("#!/bin/sh\ncat >/dev/null\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen(cf, "w")) && fputs(" \n\n", f) >= 0 && !fclose(f) && !core_open(&e, cf));
	keys(&e, ":Format\n");
	CHECK(!strstr(e.msg, "failed") && !*text(&e));
	core_free(&e);
	/* none on PATH: nothing changes, and the message names it */
	unlink(fake);
	CHECK(!setenv("PATH", bin, 1) && (f = fopen(cf, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, cf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), C) && strstr(e.msg, "clang-format"));
	core_free(&e);
	CHECK(!setenv("PATH", strchr(path, ':') + 1, 1));
	unlink(cf); unlink(args); unlink(mark); rmdir(bin);
}

/* a fake dotnet: "  " at a line's start becomes a tab and the line ends
   CR LF (mixed ends, as dotnet format answers) in the file it is given,
   after 1.5 s (a real run takes about 2: past the others' 1 s wait);
   records its arguments and a CR it was given, and talks on stdout */
static void csharp(void)
{
	static const char C[] = "class A\n{\n  int a;\n}\n", F[] = "class A\n{\n\tint a;\n}\n";
	char bin[160], cs[176], tmp[200], path[4096], want[1200];
	Editor e;
	snprintf(bin, sizeof bin, "%s/dbin", dir);
	snprintf(fake, sizeof fake, "%s/dotnet", bin);
	snprintf(cs, sizeof cs, "%s/a.cs", sub);
	snprintf(tmp, sizeof tmp, "%s/.homeros.a.cs", sub);
	snprintf(path, sizeof path, "%s:%s", bin, getenv("PATH"));
	CHECK(!mkdir(bin, 0700) && !setenv("PATH", path, 1));
	FILE *f = fopen(fake, "w");
	CHECK(f && fprintf(f, "#!/bin/sh\necho \"$*\" > %s\ngrep -q \"$(printf '\\r')\" \"$6\" && echo CR >> %s\n"
	                     "echo Formatted\nsleep 1.5\nsed -i 's/^  \\(.*\\)$/\t\\1\\r/' \"$6\"\n", args, args) > 0 && !fclose(f));
	CHECK(!chmod(fake, 0700) && (f = fopen(cs, "w")) && fputs(C, f) >= 0 && !fclose(f));
	/* :Format: the copy's directory and full name; the copy is gone after */
	CHECK(!core_open(&e, cs));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), F));
	snprintf(want, sizeof want, "format whitespace %s/ --folder --include %s\n", sub, tmp);
	CHECK(!strcmp(disk(args), want));
	CHECK(access(tmp, F_OK));
	/* gq on one line: the whole text; u gives it back */
	keys(&e, "ugqq");
	CHECK(!strcmp(text(&e), F));
	keys(&e, "u");
	CHECK(!strcmp(text(&e), C));
	/* :w does not format (Davy: on a key), not even under the marks of
	   others */
	char slang[160];
	snprintf(slang, sizeof slang, "%s/.slang", dir);
	CHECK(!mkdir(slang, 0700));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(cs), C));
	rmdir(slang);
	core_free(&e);
	/* a CR LF file: the copy has LF ends, no CR of the answer reaches the
	   buffer, and :w writes CR LF once */
	static const char CD[] = "class A\r\n{\r\n  int a;\r\n}\r\n", FD[] = "class A\r\n{\r\n\tint a;\r\n}\r\n";
	CHECK((f = fopen(cs, "w")) && fputs(CD, f) >= 0 && !fclose(f) && !core_open(&e, cs));
	keys(&e, ":Format\n:w\n");
	CHECK(!strcmp(text(&e), F) && !strcmp(disk(args), want) && !strcmp(disk(cs), FD));
	core_free(&e);
	/* a relative name: the copy still goes by its full one */
	char cwd[4096];
	CHECK(getcwd(cwd, sizeof cwd) && !chdir(sub) && (f = fopen(cs, "w")) && fputs(C, f) >= 0 && !fclose(f) && !core_open(&e, "a.cs"));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), F) && !strcmp(disk(args), want) && !chdir(cwd));
	core_free(&e);
	/* the copy cannot be written: nothing runs, the message says so */
	unlink(args);
	CHECK(!mkdir(tmp, 0700) && !core_open(&e, cs));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), C) && strstr(e.msg, "Cannot write") && access(args, F_OK) && !rmdir(tmp));
	core_free(&e);
	/* failing and missing: nothing changes, the copy is gone */
	CHECK((f = fopen(fake, "w")) && fputs("#!/bin/sh\nexit 1\n", f) >= 0 && !fclose(f));
	for (int i = 0; i < 2; i++) {
		if (i) unlink(fake), setenv("PATH", bin, 1);
		CHECK(!core_open(&e, cs));
		keys(&e, ":Format\n");
		CHECK(!strcmp(text(&e), C) && strstr(e.msg, "dotnet") && access(tmp, F_OK));
		core_free(&e);
	}
	CHECK(!setenv("PATH", strchr(path, ':') + 1, 1));
	unlink(cs); unlink(args); rmdir(bin);
}

static void zig(void)
{
	static const char Z[] = "const a=1;\nfn f() void {\nreturn;\n}\n", F[] = "const a = 1;\nfn f() void {\n    return;\n}\n";
	char zf[160];
	snprintf(zf, sizeof zf, "%s/a.zig", sub);
	FILE *f = fopen(zf, "w");
	CHECK(f && fputs(Z, f) >= 0 && !fclose(f));
	Editor e;
	/* no zig on PATH: no formatter of its release, :Format says so (a fresh
	   process: the release is read once per run) */
	pid_t pid = fork();
	CHECK(pid >= 0);
	if (!pid) {
		setenv("PATH", sub, 1);
		_exit(core_open(&e, zf) || (keys(&e, ":Format\n"), strcmp(text(&e), Z) || !strstr(e.msg, "only 0.15")));
	}
	int st;
	CHECK(waitpid(pid, &st, 0) == pid && WIFEXITED(st) && !WEXITSTATUS(st));
	/* :w formats, with no marker file; the cursor stays on its character;
	   u gives the text back; a mark on a line the format leaves stays (the
	   edit is only the bytes that differ) */
	CHECK(!core_open(&e, zf));
	keys(&e, "Gkix\033x:w\n");
	CHECK(!strcmp(disk(zf), F) && !strcmp(text(&e), F));
	CHECK(e.win->line == 2 && e.win->col == 4);
	keys(&e, "u");
	CHECK(!strcmp(text(&e), Z));
	keys(&e, ":Format\njjI  \033");
	e.buf->mark[0] = (Mark){ 1, 0, 1 };
	keys(&e, ":w\n");
	CHECK(!strcmp(text(&e), F) && e.buf->mark[0].set && e.buf->mark[0].line == 1);
	core_free(&e);
	/* a text that does not parse is written as it is; :Format says why */
	f = fopen(zf, "w");
	CHECK(f && fputs("fn f( {\n", f) >= 0 && !fclose(f));
	CHECK(!core_open(&e, zf));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(zf), "fn f( {\n"));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), "fn f( {\n") && strstr(e.msg, "zig fmt"));
	core_free(&e);
	unlink(zf);
}

int main(void)
{
	CHECK(mkdtemp(dir) && !setenv("XDG_STATE_HOME", dir, 1));
	snprintf(sub, sizeof sub, "%s/sub", dir);
	CHECK(!mkdir(sub, 0700));
	snprintf(file, sizeof file, "%s/a.sql", sub);
	size_t l1 = strchr(SRC, '\n') - SRC + 1, l2 = strchr(SRC + l1, '\n') - SRC + 1;
	Editor e;

	/* gq over lines: gqq, j gqq, gqj, V j gq, v $ gq (the line break the
	   selection takes adds no line: op_on_lines()), gqG; u gives the text back */
	struct { const char *k; size_t a, z; } c[] = {
		{ "gqq", 0, l1 }, { "jgqq", l1, l2 }, { "gqj", 0, l2 }, { "Vjgq", 0, l2 }, { "v$gq", 0, l1 }, { "jgqG", l1, sizeof SRC - 1 },
	};
	for (size_t i = 0; i < sizeof c / sizeof *c; i++) {
		load(&e, file);
		keys(&e, c[i].k);
		CHECK(!strcmp(text(&e), want(c[i].a, c[i].z)));
		CHECK(strcmp(text(&e), SRC));
		keys(&e, "u");
		CHECK(!strcmp(text(&e), SRC));
		core_free(&e);
	}

	/* :Format, the whole buffer */
	load(&e, file);
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), want(0, sizeof SRC - 1)));
	core_free(&e);

	/* not a .sql buffer: gq does not use sqlfmt, :Format does nothing */
	char txt[176];
	snprintf(txt, sizeof txt, "%s/a.txt", sub);
	load(&e, txt);
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), SRC));
	core_free(&e);

	/* :w, :wq and :x format first */
	const char *w[] = { ":w\n", ":wq\n", ":x\n" };
	for (int i = 0; i < 3; i++) {
		load(&e, file);
		keys(&e, "ix\033x");     /* modified, so :x writes */
		keys(&e, w[i]);
		CHECK(!strcmp(disk(file), want(0, sizeof SRC - 1)));
		core_free(&e);
	}
	/* :x on an unmodified buffer writes nothing, so it formats nothing */
	load(&e, file);
	keys(&e, ":x\n");
	CHECK(!strcmp(disk(file), SRC));
	core_free(&e);
	/* a .txt next to it is never formatted */
	load(&e, txt);
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(txt), SRC));
	core_free(&e);

	/* :wa: every changed buffer, a hidden .sql one formatted too; one that
	   changed on disk is left, says so last, and stops no other */
	char old[176];
	snprintf(old, sizeof old, "%s/0.txt", sub);
	FILE *h = fopen(old, "w");
	CHECK(h && fputs("old\n", h) >= 0 && !fclose(h));
	load(&e, file);
	CHECK(!core_edit_file(&e, old, 0));
	keys(&e, "ix\033");
	CHECK((h = fopen(old, "w")) && fputs("other\n", h) >= 0 && !fclose(h) && !core_edit_file(&e, txt, 1));
	keys(&e, "ggdG");
	CHECK(!core_edit_file(&e, file, 1));
	keys(&e, "ix\033x");
	CHECK(!core_edit_file(&e, txt, 1));
	Buf *cur = e.buf;
	keys(&e, ":wa\n");
	CHECK(e.buf == cur && e.win->buf == cur && !core_modified(cur) && !strcmp(disk(txt), ""));
	CHECK(!strcmp(disk(file), want(0, sizeof SRC - 1)));
	CHECK(!strcmp(disk(old), "other\n") && strstr(e.msg, "E13") && strstr(e.msg, "0.txt"));
	CHECK(!e.pop);
	/* two that fail: both named, in a float */
	CHECK(!core_edit_file(&e, "", 1));
	keys(&e, "ix\033:wa\n");
	char told[600];
	CHECK(e.pop && (told[text_read(e.pop->buf->text, 0, told, sizeof told - 1)] = 0, 1) && strstr(told, "E13: ") && strstr(told, "0.txt\" changed") && strstr(told, "\nE141: No file name for buffer "));
	keys(&e, "u");
	CHECK(!core_edit_file(&e, txt, 1));
	keys(&e, ":wa!\n");
	CHECK(!strcmp(disk(old), "xold\n"));
	/* each file's message its own, not the one before's in front */
	keys(&e, "ix\033");
	CHECK(!core_edit_file(&e, old, 1));
	keys(&e, "ix\033:wa\n");
	CHECK(strstr(e.msg, "written") && !strstr(e.msg, "; "));
	/* another program's version is kept and told of, an unlisted buffer
	   (:bd, then :b) saved too */
	Buf *un = e.buf;
	CHECK(!core_edit_file(&e, txt, 1) && !core_buf_delete(&e, un->nr, 0) && !core_buf_enter(&e, un));
	keys(&e, "iy\033");
	CHECK(!core_edit_file(&e, txt, 1) && core_modified(un));
	keys(&e, "iz\033");
	race = txt;
	keys(&e, ":wa\n");
	CHECK(!race && !core_modified(un) && !strcmp(disk(old), "yxxold\n") && strstr(e.msg, "another program replaced the file first"));
	core_free(&e);
	/* its undo is kept too (F1.6) */
	CHECK(!core_open(&e, txt) && core_undo(&e, 0) >= 0);
	core_free(&e);
	/* with no place for the undo, what the formatter said still comes first */
	CHECK((h = fopen(file, "w")) && fputs("select (\n", h) >= 0 && !fclose(h));
	CHECK(!setenv("XDG_STATE_HOME", "/dev/null", 1) && !core_open(&e, file));
	keys(&e, "ix\033x:w\n");
	CHECK(strstr(e.msg, "1 statement kept as written; ") == e.msg && strstr(e.msg, " written"));
	core_free(&e);
	CHECK(!setenv("XDG_STATE_HOME", dir, 1));

	/* a .sql file formatted by :wa: as by its own :w, where a window shows
	   it the cursor stays on its text; hidden, u puts the cursor in it */
	for (int i = 0; i < 2; i++) {
		size_t at[2];
		for (int all = 0; all < 2; all++) {
			FILE *g = fopen(file, "w");
			CHECK(g && fputs("select 1\n\n\n\n\n\n\n\nSELECT   2,   3 FROM t\n", g) >= 0 && !fclose(g));
			CHECK(!core_open(&e, file));
			Buf *q = e.buf;
			keys(&e, "ix\033u\022");
			if (!i) keys(&e, "G$");
			if (!i && all) CHECK(!core_split(&e, 0, 0));
			if (all) { CHECK(!core_edit_file(&e, txt, 1)); keys(&e, "ggdG9oxxxxxxxxxx\0339G$"); }
			keys(&e, all ? ":wa\n" : ":w\n");
			if (all) CHECK(!core_modified(q));
			if (!i && all) keys(&e, "\027\027");
			else if (all) CHECK(!core_buf_enter(&e, q));
			if (i) keys(&e, "u");
			CHECK(e.buf == q && e.win->line < core_lines(&e));
			at[all] = e.win->line * 1000 + e.win->col;
			core_free(&e);
		}
		CHECK(at[0] == at[1]);
	}

	/* the cursor after sqlfmt's edit stays inside the buffer and on its
	   text: below the edit it moves with it, inside it keeps its offset
	   (reviews/pr-67.md finding A: G :Format left it past the last line,
	   and x then deleted a huge byte count) */
	static const char *gap = "select 1\n\n\n\n\n\n\n\nSELECT   2,   3 FROM t\n";
	const char *after[] = { "G:Format\nx", "G:Format\nD", "G:Format\nvd", "7GgqGx", "8GgqjD", "G:w\nx" };
	for (int i = 0; i < 6; i++) {
		FILE *g = fopen(file, "w");
		CHECK(g && fputs(gap, g) >= 0 && !fclose(g));
		CHECK(!core_open(&e, file));
		keys(&e, after[i]);
		CHECK(e.win->line < core_lines(&e) && e.win->col <= core_line_len(&e, e.win->line));
		core_free(&e);
	}
	/* lines formatted above the cursor: it stays on "select d" */
	load(&e, file);
	keys(&e, "2j:Format\n");
	size_t ln;
	const unsigned char *cl = core_line(&e, e.win->line, &ln);
	CHECK(e.win->col == 0 && ln >= 8 && !memcmp(cl, "select d", 8));
	core_free(&e);
	/* below the edit: the same character of the line under it */
	FILE *f2 = fopen(file, "w");
	CHECK(f2 && fputs("SELECT  c   from u\n-- end\n", f2) >= 0 && !fclose(f2));
	CHECK(!core_open(&e, file));
	keys(&e, "j$:Format\n");
	cl = core_line(&e, e.win->line, &ln);
	CHECK(ln == 6 && !memcmp(cl, "-- end", 6) && e.win->col == 5);
	core_free(&e);

	/* gqG on a paragraph of 3,000 lines: format_lines() breaks a joined
	   line once it passes three times textwidth, so each join copies a few
	   lines at most (the undo moves 7.2 times the text with the lines gq saves
	   first, measured once;
	   joining the whole paragraph first would move about 1,500 times) */
	FILE *p = fopen(txt, "w");
	CHECK(p);
	for (int i = 0; i < 3000; i++) fputs("lorem ipsum dolor sit amet consectetur adipiscing elit sed do eiusmod\n", p);
	CHECK(!fclose(p));
	CHECK(!core_open(&e, txt));
	size_t size = text_len(e.buf->text);
	keys(&e, "gqG");
	undo_hook(e.buf->undo, count, NULL);
	keys(&e, "u");
	CHECK(text_len(e.buf->text) == size && undone < 10 * size);
	core_free(&e);

	verilog();
	clang();
	csharp();
	zig();
	char rm[sizeof dir + 8];
	snprintf(rm, sizeof rm, "rm -r %s", dir);
	CHECK(!system(rm));
	puts("test_keys_gq: ok");
	return 0;
}
