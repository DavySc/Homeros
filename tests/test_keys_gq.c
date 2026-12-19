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
   write's message is the one shown, so :Format says why).  Rust goes
   through rustfmt as conform.nvim runs it (--emit=stdout, the crate's
   --edition, in the nearest rustfmt.toml's folder) on every :w, gq and
   :Format, the whole text, through `nix develop ROOT` under a flake.nix. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "sqlfmt.h"

static const char SRC[] = "select a,b from t where x=1\nSELECT  c   from u\nselect d from v\n";
static char dir[] = "/tmp/keys_gqXXXXXX", sub[128], file[160];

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
	CHECK(t && sqlfmt(t, &a, &z, &r, &n) == 0);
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
   writes to stderr, as Verible does with exit 0; fail: exits 1; hang:
   sleeps */
static void fake_as(const char *mode)
{
	FILE *f = fopen(fake, "w");
	CHECK(f && fprintf(f, "#!/bin/sh\necho \"$*\" > %s\ncase %s in fail) exit 1;; hang) exec sleep 10;; esac\n"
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

static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}

/* a fake rustfmt: "fn  " becomes "fn " and it records its arguments and
   the folder it runs in; a fake nix records its own and runs the rest
   (nix develop ROOT --command ...) */
static void rust(void)
{
	static const char R[] = "fn  a() {}\nfn  b() {}\n", F[] = "fn a() {}\nfn b() {}\n";
	char bin[160], ws[160], cr[176], src[200], rf[220], toml[220], top[200], nix[176], cfg[220], path[4096], want[900], cwd[400];
	Editor e;
	CHECK(getcwd(cwd, sizeof cwd));
	snprintf(bin, sizeof bin, "%s/rbin", dir);
	snprintf(fake, sizeof fake, "%s/rustfmt", bin);
	snprintf(nix, sizeof nix, "%s/nix", bin);
	snprintf(ws, sizeof ws, "%s/ws", dir);
	snprintf(cr, sizeof cr, "%s/c", ws);
	snprintf(src, sizeof src, "%s/src", cr);
	snprintf(rf, sizeof rf, "%s/m.rs", src);
	snprintf(toml, sizeof toml, "%s/Cargo.toml", cr);
	snprintf(top, sizeof top, "%s/Cargo.toml", ws);
	snprintf(path, sizeof path, "%s:%s", bin, getenv("PATH"));
	CHECK(!mkdir(bin, 0700) && !mkdir(ws, 0700) && !mkdir(cr, 0700) && !mkdir(src, 0700) && !setenv("PATH", path, 1));
	FILE *f = fopen(fake, "w");
	CHECK(f && fprintf(f, "#!/bin/sh\necho \"$*\" > %s\npwd >> %s\nsed 's/^fn  /fn /'\n", args, args) > 0 && !fclose(f));
	CHECK(!chmod(fake, 0700) && (f = fopen(nix, "w")) && fprintf(f, "#!/bin/sh\n[ \"$4\" = sh ] && echo \"$*\" > %s.nix\nshift 3\nexec \"$@\"\n", args) > 0 && !fclose(f));
	CHECK(!chmod(nix, 0700) && !unsetenv("IN_NIX_SHELL"));
	/* the crate's own edition; no rustfmt.toml: rustfmt runs where the
	   editor does; every :w formats, with no marker file */
	put(toml, "[package]\nname = \"c\"\nedition = \"2024\"\n");
	put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, "ix\033x:w\n");
	CHECK(!strcmp(disk(rf), F));
	snprintf(want, sizeof want, "--emit=stdout --edition=2024\n%s\n", cwd);
	CHECK(!strcmp(disk(args), want));
	core_free(&e);
	/* inherited from the workspace, both spellings; the nearest
	   rustfmt.toml or .rustfmt.toml is where it runs */
	const char *inherit[] = { "[package]\nedition.workspace = true\nedition = \"2015\"\n", "[package]\nedition = { workspace = true }\n" };
	const char *rc[] = { "rustfmt.toml", ".rustfmt.toml" };
	put(top, "[workspace]\nmembers = [\"c\"]\n\n[workspace.package]\nedition = \"2018\"\n");
	for (int i = 0; i < 2; i++) {
		snprintf(cfg, sizeof cfg, "%s/%s", ws, rc[i]);
		put(toml, inherit[i]); put(cfg, ""); put(rf, R);
		CHECK(!core_open(&e, rf));
		keys(&e, ":Format\n");
		CHECK(!strcmp(text(&e), F));
		snprintf(want, sizeof want, "--emit=stdout --edition=2018\n%s\n", ws);
		CHECK(!strcmp(disk(args), want));
		core_free(&e);
		unlink(cfg);
	}
	/* no Cargo.toml says: conform's default 2021; gq is the whole text */
	put(toml, "[package]\nname = \"c\"\n"); put(top, "[workspace]\n"); put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, "gqq");
	CHECK(!strcmp(text(&e), F));
	snprintf(want, sizeof want, "--emit=stdout --edition=2021\n%s\n", cwd);
	CHECK(!strcmp(disk(args), want));
	core_free(&e);
	/* a flake.nix at the workspace root: through nix develop, unless the
	   editor runs inside a Nix shell already (the fake nix logs only
	   rustfmt's runs, not rust-analyzer's) */
	snprintf(cfg, sizeof cfg, "%s/flake.nix", ws);
	put(cfg, "{}\n"); put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), F));
	char log[220];
	snprintf(log, sizeof log, "%s.nix", args);
	snprintf(want, sizeof want, "develop %s --command sh -c command -v rustfmt && exec rustfmt \"$@\" rustfmt --emit=stdout --edition=2021\n", ws);
	CHECK(!strcmp(disk(log), want));
	core_free(&e);
	/* once a session: later runs start the rustfmt nix answered */
	unlink(log); put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), F) && access(log, F_OK));
	core_free(&e);
	/* that rustfmt gone: the run fails, and the next asks nix again */
	char away[200];
	snprintf(away, sizeof away, "%s/away", dir);
	CHECK(!rename(fake, away));
	put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), R) && strstr(e.msg, "Cannot run"));
	CHECK(!rename(away, fake));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), F) && !access(log, F_OK));
	core_free(&e);
	unlink(log);
	CHECK(!setenv("IN_NIX_SHELL", "impure", 1));
	put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), F) && access(log, F_OK));
	core_free(&e);
	CHECK(!unsetenv("IN_NIX_SHELL"));
	unlink(cfg);
	/* a rustfmt that hangs is killed after Davy's 2 s, and the message says so */
	put(fake, "#!/bin/sh\nexec sleep 9\n"); put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), R) && !strcmp(e.msg, "rustfmt: no answer in 2 s"));
	core_free(&e);
	/* a rustfmt that hangs is killed after Davy's 2 s, and the message says so */
	put(fake, "#!/bin/sh\nexec sleep 9\n"); put(rf, R);
	CHECK(!core_open(&e, rf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), R) && !strcmp(e.msg, "rustfmt: no answer in 2 s"));
	core_free(&e);
	/* none on PATH: nothing changes, and the message names it */
	unlink(fake);
	put(rf, R);
	CHECK(!setenv("PATH", bin, 1) && !core_open(&e, rf));
	keys(&e, ":Format\n");
	CHECK(!strcmp(text(&e), R) && strstr(e.msg, "rustfmt"));
	core_free(&e);
	CHECK(!setenv("PATH", strchr(path, ':') + 1, 1));
	unlink(rf); unlink(toml); unlink(top); unlink(nix); unlink(args);
	rmdir(src); rmdir(cr); rmdir(ws); rmdir(bin);
}

int main(void)
{
	CHECK(mkdtemp(dir));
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
	rust();
	unlink(file); unlink(txt); rmdir(sub); rmdir(dir);
	puts("test_keys_gq: ok");
	return 0;
}
