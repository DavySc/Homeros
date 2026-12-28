/* SPC m m, m g, m b and :CMake (tools.h): Davy's my-nvim, its
   lua/config/cmake.lua (the project's configure, build and clean, with its
   build type) and ftplugin/cpp.lua (SPC m m on a file outside a project
   compiles it alone).  Commands run in :make's buffer (make.c), the
   project's in its root, so SPC c C runs one again and the errors are the
   quickfix list; my-nvim reads the output once the job ends.  In a C#
   buffer the same keys drive the dotnet CLI on Visual Studio's solution
   (Davy, 2026-12-12: "visual studio is again the benchmark"); in a Zig
   buffer SPC m m, r, t and n drive zig (zig(), F5.8), in an Odin one SPC
   m m, r and t odin (odin(), F5.10), in a Go one SPC m m, r, t, T, n and
   a go (go(), F5.12); in a functional test of ClickHouse SPC m n and a
   run and accept it (clickhouse(), F5.14). */
#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tools.h"
#include "core.h"
#include "debug.h"
#include "file.h"
#include "json.h"
#include "loop.h"
#include "lsp.h"
#include "make.h"
#include "str.h"
#include "syntax.h"
#include "term.h"
#include "text.h"

#ifdef _WIN32
#define EXE ".exe"
#define PATHSEP ";"
#define NUL "NUL"
#else
#define EXE ""
#define PATHSEP ":"
#define NUL "/dev/null"
#endif

static const char *const types[] = { "Debug", "RelWithDebInfo", "Release", "MinSizeRel" };
static const char *const configs[] = { "Debug", "Release" };   /* Visual Studio's for a new .NET project */
static int net;              /* the buffer is C#: its project is .NET's */

/* The projects seen, each with its build type and the target to run, its
   name and executable ("" none yet; my-nvim's projects, keyed by root,
   and by kind: one root may hold a CMake project and a solution, each with
   its own); P[cur] is the one the pickers and a build's end are for */
static struct Proj { char root[PATH_MAX], target[256], exe[PATH_MAX], sln[PATH_MAX], dir[64]; int type, cs; } *P;
static size_t np, cur;
/* the executables of the last configure (M.targets), sorted by name */
static struct Exe { char name[256], path[PATH_MAX]; } *X;
static const char **XN;      /* their names, for the picker */
static size_t nx;
static int running;          /* the target picker runs its choice (M.run), not only keeps it */
static int debugs;           /* that run is under the debugger (M.debug) */
static size_t runp;          /* the project SPC m r builds: its build's end runs its target */
static char single[PATH_MAX], singledir[PATH_MAX];   /* the file alone's binary and directory (cpp_run) */
static char args[1024];      /* :CMake run's words after "run", the program's arguments */

/* vim.fn.executable(name): a file of that name in a directory of $PATH */
static int on_path(const char *name)
{
	char f[PATH_MAX];
	struct stat st;
	for (const char *p = getenv("PATH"); p && *p; p += *p != 0) {
		size_t n = strcspn(p, PATHSEP);
		if (n && snprintf(f, sizeof f, "%.*s/%s" EXE, (int)n, p, name) < (int)sizeof f && !stat(f, &st) && S_ISREG(st.st_mode)) return 1;
		p += n;
	}
	return 0;
}

/* s quoted for the shell proc_shell runs (fnameescape's job in my-nvim's
   makeprg): '...' for sh, "..." for cmd.exe, whose paths hold no '"' */
static void quote(Str *c, const char *s)
{
#ifdef _WIN32
	str_addf(c, " \"%s\"", s);
#else
	str_addz(c, " '");
	for (; *s; s++) *s == '\'' ? str_addz(c, "'\\''") : str_add(c, s, 1);
	str_addz(c, "'");
#endif
}

/* The first name (by name) in directory d ending in x and not only x,
   as d/name into out: 0, or -1 if none */
static int named(const char *d, const char *x, char *out)
{
	char best[256] = "";
	size_t k = strlen(x);
	DIR *dd = opendir(d);
	for (struct dirent *de; dd && (de = readdir(dd)); ) {
		size_t m = strlen(de->d_name);
		if (m > k && m < sizeof best && !strcmp(de->d_name + m - k, x) && (!*best || strcmp(de->d_name, best) < 0)) strcpy(best, de->d_name);
	}
	if (dd) closedir(dd);
	return *best && snprintf(out, PATH_MAX, "%s/%s", d, best) < PATH_MAX ? 0 : -1;
}

/* Visual Studio's solution for file f: the nearest directory above it
   with a .slnx or .sln, else the nearest with a .csproj (a project opened
   alone), into root, and that file into sln */
static int solution(const char *f, char *root, char *sln)
{
	char d[PATH_MAX + 2], s[PATH_MAX];
	snprintf(d, sizeof d, "%s", f);
	*sln = 0;
	for (size_t n = strlen(d); n; ) {
		while (n && d[n - 1] != '/' && d[n - 1] != '\\') n--;
		if (n < 2) break;   /* the file system's root is no project's */
		d[--n] = 0;
		if (!named(d, ".slnx", s) || !named(d, ".sln", s)) { strcpy(root, d); strcpy(sln, s); return 0; }
		if (!*sln && !named(d, ".csproj", s)) strcpy(root, d), strcpy(sln, s);
	}
	return *sln ? 0 : -1;
}

static char *text_of(const char *f);
/* P[cur]'s build directory, in its root: where its .clangd points clangd
   (CompilationDatabase, read as YAML: quoted or not, blanks and a comment
   after it), so both use one; else build, where clangd looks by itself.
   A plain relative path only, as it goes into shell commands, and not
   spelled ".", which would build among the sources.  Another one than
   before has its own executables: the target kept is asked again */
static void builddir(void)
{
	char f[PATH_MAX + 16], d[sizeof P->dir] = "";
	snprintf(f, sizeof f, "%s/.clangd", P[cur].root);
	char *s = text_of(f), *v = s;
	int n = 0;
	while (v && (sscanf(v, " CompilationDatabase: %n", &n), !n)) v = (v = strchr(v, '\n')) ? v + 1 : NULL;
	if (v) {
		char q = v[n] == '"' || v[n] == '\'' ? v[n] : 0;
		v += n + (q != 0);
		size_t k = strspn(v, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._/-");
		const char *z = v + k;
		if (q) z = *z == q ? z + 1 : "?";   /* not closed: refused */
		size_t b = strspn(z, " \t\r");
		if (k < sizeof d && (!z[b] || z[b] == '\n' || (b && z[b] == '#'))) memcpy(d, v, k);
	}
	free(s);
	if (!d[strspn(d, "./")] || strchr("-/", *d) || !strcmp(d, "Ancestors") || !strcmp(d, "None")) strcpy(d, "build");
	if (strcmp(P[cur].dir, d)) strcpy(P[cur].dir, d), P[cur].target[0] = 0;
}

/* The project of the current buffer (its directory; the current one for a
   buffer without a name): the topmost directory of the unbroken chain of
   CMakeLists.txt above it (find_root), into P[cur], made on first use */
static int project(Editor *e)
{
	static const char *const marks[] = { "CMakeLists.txt", NULL }, *const none[] = { NULL };
	char f[PATH_MAX + 2], r[PATH_MAX], up[PATH_MAX], dir[PATH_MAX], sln[PATH_MAX] = "";
	if (!getcwd(f, PATH_MAX)) strcpy(f, "/");
	strcat(f, "/.");   /* a name in the current directory (tools_pick's) */
	if (net ? solution(e->buf->path ? e->buf->full : f, r, sln) : file_root(e->buf->path ? e->buf->full : f, marks, r)) return -1;
	while (!net && !file_root(r, marks, up) && (file_root(r, none, dir), !strcmp(up, dir))) strcpy(r, up);
	for (cur = 0; cur < np && (strcmp(P[cur].root, r) || P[cur].cs != net); cur++) {}
	if (cur == np) {
		struct Proj *q = realloc(P, (np + 1) * sizeof *P);
		if (!q) return -1;
		P = q;
		memset(&P[np], 0, sizeof *P);
		P[np].cs = net;
		strcpy(P[np++].root, r);
	}
	strcpy(P[cur].sln, sln);   /* another may have been made since */
	builddir();
	return 0;
}

/* No build directory yet: no CMakeCache.txt in it */
static int fresh(void)
{
	char f[PATH_MAX + 96];
	struct stat st;
	snprintf(f, sizeof f, "%s/%s/CMakeCache.txt", P[cur].root, P[cur].dir);
	return stat(f, &st) != 0;
}

/* M.configure: the build directory's compile_commands.json is the one
   clangd finds (builddir()), so it is not linked
   to the root; a generator only for a new build directory (no cache), as
   re-giving one is an error */
static void configure(Editor *e, Str *c)
{
	/* the codemodel reply asked for, which the configure writes */
	char q[PATH_MAX + 128];
	snprintf(q, sizeof q, "%s/%s/.cmake/api/v1/query/codemodel-v2", P[cur].root, P[cur].dir);
	file_mkdirs(q);
	FILE *f = fopen(q, "w");
	if (f) fclose(f);
	P[cur].target[0] = 0;   /* the target list may have changed */
	int n = fresh();
	str_addf(c, "cmake -S . -B %s -DCMAKE_BUILD_TYPE=%s -DCMAKE_EXPORT_COMPILE_COMMANDS=ON", P[cur].dir, types[P[cur].type]);
	if (n && on_path("ninja")) str_addz(c, " -G Ninja");
#ifdef _WIN32
	/* Visual Studio's generators write no compile_commands.json */
	else if (n) core_msg(e, "cmake: ninja not found; clangd needs it for compile_commands.json (winget install Ninja-build.Ninja)");
#endif
	(void)e;
}

/* c run in the project's root, or the file's command (root NULL) where
   the editor is; done once it succeeds */
static int run(Editor *e, Str *c, const char *root, void (*done)(Editor *e))
{
	int r = c->s ? make_run(e, c->s, root, done) : -1;
	str_free(c);
	return r;
}

/* The picker's choice (M.select_build_type): configure again with it */
static void typed(Editor *e, int i)
{
	Str c = { 0 };
	P[cur].type = i;
	if (net) { core_msg(e, "dotnet: configuration %s", configs[i]); return; }   /* the next build's -c */
	configure(e, &c);
	run(e, &c, P[cur].root, NULL);
}

/* file f alone's binary out of the tree, in stdpath("state")/lang/,
   named as ftplugin/cpp.lua's scratch_binary() names it: f's name and 8
   hex digits of a hash of its whole path (FNV-1a here, SHA-256's first 8
   there): no path separator, % or length limit to meet; into single, and
   f's directory into singledir */
static const char *scratch(const char *f, const char *lang)
{
	size_t n = strlen(f), dn = n, x = n;
	while (dn > 1 && f[dn - 1] != '/' && f[dn - 1] != '\\') dn--;
	while (x > dn && f[x - 1] != '.') x--;   /* fnamemodify(":t:r") */
	unsigned h = str_hash(STR_HASH0, f, n);
	char name[300];
	int k = (int)(x > dn ? x - 1 - dn : n - dn);
	snprintf(name, sizeof name, "/%s/%.*s-%08x" EXE, lang, k < 200 ? k : 200, f + dn, h);
	file_stdpath(single, sizeof single, 1, name);
	file_mkdirs(single);
	snprintf(singledir, sizeof singledir, "%.*s", (int)(dn > 1 ? dn - 1 : dn), f);
	return single;
}

/* ftplugin/cpp.lua's makeprg: file f alone, by the first compiler on
   $PATH, into its scratch() binary */
static int alone(Editor *e, const char *f, void (*done)(Editor *e))
{
	size_t n = strlen(f);
	int c = n > 2 && !strcmp(f + n - 2, ".c"), i = 0;
	const char *const *k = c ? (const char *const[]){ "gcc", "clang", "cl" } : (const char *const[]){ "g++", "clang++", "cl" };
	while (i < 3 && !on_path(k[i])) i++;
	const char *out = scratch(f, "cpp");
	Str s = { 0 };
	str_addz(&s, k[i % 3]);
	if (i == 2) {
		str_addz(&s, c ? " /nologo /std:clatest /W4 /Zi /EHsc" : " /nologo /std:c++latest /W4 /Zi /EHsc");
		quote(&s, f);
		str_addf(&s, " \"/Fe:%s\" \"/Fo:%s.obj\" \"/Fd:%s.pdb\"", out, out, out);
	} else {
		str_addz(&s, c ? " -std=c23 -Wall -Wextra -g" : " -std=c++23 -Wall -Wextra -g");
		quote(&s, f);
		str_addz(&s, " -o");
		quote(&s, out);
	}
	return run(e, &s, NULL, done);
}

/* program exe started in dir on a pseudo-terminal of its own (snacks'
   terminal.open), args its arguments, split at blanks as :CMake's fargs */
/* A program and the run's arguments for debug_start: the program in double quotes, \" a quote, as the debugger splits a command
   line on every system; 0, or -1 when out of memory */
static int debugged(Str *c, const char *exe)
{
	if (str_addz(c, " \"")) return -1;
	for (const char *p = exe; *p; p++) *p == '"' ? str_addz(c, "\\\"") : str_add(c, p, 1);
	return str_addf(c, "\" %s", args);
}

/* F5 on a C# project, built: its assembly, as MSBuild names it (TargetPath), under the debugger (debug.c starts homeros-clr for
   it); asked of dotnet msbuild once the build is in, as Visual Studio's launch takes it from the project */
static Str path_of;
static Editor *path_ed;
static void targeted(void *ctx, int stream, const char *b, size_t n)
{
	(void)ctx;
	if (stream == 1 && b) str_add(&path_of, b, n);
	if (stream) return;
	if (path_of.s) path_of.n = strcspn(path_of.s, "\r\n"), path_of.s[path_of.n] = 0;
	Str c = { 0 };
	if (!n && path_of.n && !str_addz(&c, "dotnet") && !debugged(&c, path_of.s)) debug_start(path_ed, c.s);
	else core_msg(path_ed, "dotnet: no assembly to debug (msbuild -getProperty:TargetPath said %s)", n ? "it failed" : "nothing"), core_changed = 1;   /* drawn now, not at the next key */
	str_free(&c), str_free(&path_of);
}

static void exec(Editor *e, const char *dir, const char *exe)
{
	if (debugs && net) {
		char *argv[] = { "dotnet", "msbuild", (char *)exe, "-getProperty:TargetPath", "-p:Configuration=", NULL }, cfg[32];
		snprintf(cfg, sizeof cfg, "-p:Configuration=%s", configs[P[cur].type & 1]), argv[4] = cfg;
		path_ed = e, path_of.n = 0;
		if (proc_spawn(argv, dir, targeted, NULL) < 0) core_msg(e, "dotnet: cannot start dotnet msbuild");
		return;
	}
	if (debugs) {   /* dap.run's program and args; the editor's directory, not dir: debug_start takes none */
		Str c = { 0 };
		debugged(&c, exe);
		if (c.s) debug_start(e, c.s + 1);
		str_free(&c);
		return;
	}
	/* dotnet run of the startup project, built already, as Visual Studio's
	   Ctrl+F5: with its launchSettings.json's profile */
	char a[sizeof args], *argv[64] = { "dotnet", "run", "--project", (char *)exe, "-c", net ? (char *)configs[P[cur].type & 1] : NULL, "--no-build", "--" };
	int n = net ? 8 : 1;
	char pd[PATH_MAX];
	if (!net) argv[0] = (char *)exe;
	else {   /* in the project's directory (hypothesis: Visual Studio's own, for a console program, is its output's) */
		size_t k = strlen(exe);
		while (k && exe[k - 1] != '/') k--;
		snprintf(pd, sizeof pd, "%.*s", (int)(k ? k - 1 : 0), exe);
		dir = pd;
	}
	strcpy(a, args);
	for (char *t = strtok(a, " \t"); t && n < 63; t = strtok(NULL, " \t")) argv[n++] = t;
	argv[n] = NULL;
	if (term_run(e, argv, dir)) core_msg(e, "%s: cannot start %s", net ? "dotnet" : "cmake", exe);
}

/* the file alone's build ended with 0: its binary, whatever buffer was
   looked at since (MakeRun.tla) */
static void ran(Editor *e) { net = 0; exec(e, singledir, single); }

/* A file of the File API reply in dir, parsed: 0, or -1 */
typedef struct { char *s; Jtok *t; int cap; } Js;
static int load(Js *j, const char *dir, const char *name)
{
	char f[2 * PATH_MAX];
	size_t n;
	FileId id;
	free(j->s);
	j->s = NULL;
	snprintf(f, sizeof f, "%s/%s", dir, name);
	return file_load(f, &j->s, &n, &id) || json_parse(j->s, n, &j->t, &j->cap) < 1 ? -1 : 0;
}

/* member key of object o of j, a string, into v (n bytes); "" if it is not one */
static const char *get(const Js *j, int o, const char *key, char *v, size_t n)
{
	int i = json_get(j->s, j->t, o, key);
	*v = 0;
	if (i >= 0 && j->t[i].type == 's' && j->t[i].z - j->t[i].a < n) json_str(j->s, j->t, i, v);
	return v;
}

static int byname(const void *a, const void *b) { return strcmp(((const struct Exe *)a)->name, ((const struct Exe *)b)->name); }

/* M.targets: the executables CMake's File API reply names, from its newest
   index-*.json through the codemodel to each target; with a multi-config
   generator only the build type's configuration */
static void targets(void)
{
	static Js a, b, c;
	char reply[PATH_MAX + 128], idx[256] = "", v[PATH_MAX];
	snprintf(reply, sizeof reply, "%s/%s/.cmake/api/v1/reply", P[cur].root, P[cur].dir);
	nx = 0;
	DIR *d = opendir(reply);
	for (struct dirent *de; d && (de = readdir(d)); )
		if (!strncmp(de->d_name, "index-", 6) && strlen(de->d_name) < sizeof idx && strcmp(de->d_name, idx) > 0) strcpy(idx, de->d_name);
	if (d) closedir(d);
	if (!*idx || load(&a, reply, idx)) return;
	int o = json_get(a.s, a.t, 0, "objects"), i = -1, cs;
	for (int k = 0; (i = json_at(a.t, o, k)) >= 0 && strcmp(get(&a, i, "kind", v, sizeof v), "codemodel"); k++) {}
	if (i < 0 || load(&b, reply, get(&a, i, "jsonFile", v, sizeof v)) || (cs = json_get(b.s, b.t, 0, "configurations")) < 0) return;
	for (int k = 0, cfg; (cfg = json_at(b.t, cs, k)) >= 0; k++) {
		if (b.t[cs].n > 1 && strcmp(get(&b, cfg, "name", v, sizeof v), types[P[cur].type])) continue;
		int ts = json_get(b.s, b.t, cfg, "targets");
		for (int m = 0, r; (r = json_at(b.t, ts, m)) >= 0; m++) {
			if (load(&c, reply, get(&b, r, "jsonFile", v, sizeof v)) || strcmp(get(&c, 0, "type", v, sizeof v), "EXECUTABLE")) continue;
			int art = json_at(c.t, json_get(c.s, c.t, 0, "artifacts"), 0);
			char name[256];
			if (!*get(&c, 0, "name", name, sizeof name) || !*get(&c, art, "path", v, sizeof v)) continue;
			size_t x = 0;
			while (x < nx && strcmp(X[x].name, name)) x++;
			if (x < nx) continue;
			struct Exe *q = realloc(X, (nx + 1) * sizeof *X);
			const char **qn = realloc(XN, (nx + 1) * sizeof *XN);
			if (q) X = q;
			if (qn) XN = qn;
			if (!q || !qn) return;
			strcpy(X[nx].name, name);
			if (path_abs(v)) snprintf(X[nx++].path, sizeof X->path, "%s", v);   /* outside the build directory, e.g. CMAKE_RUNTIME_OUTPUT_DIRECTORY */
			else snprintf(X[nx++].path, sizeof X->path, "%.2000s/%s/%.2000s", P[cur].root, P[cur].dir, v);
		}
	}
}

/* file f's text, ended by a 0 (NULL if none; free it) */
static char *text_of(const char *f)
{
	char *s = NULL, *t;
	size_t n;
	FileId id;
	if (file_load(f, &s, &n, &id) || !(t = realloc(s, n + 1))) { free(s); return NULL; }
	t[n] = 0;
	return t;
}

/* project f, a startup project: X[nx++], named by its file */
static void startup(const char *f)
{
	struct Exe *e = realloc(X, (nx + 1) * sizeof *X);
	const char **en = realloc(XN, (nx + 1) * sizeof *XN);
	if (e) X = e;
	if (en) XN = en;
	if (!e || !en) return;
	size_t z = strlen(f) - 7, b = z;   /* without ".csproj" */
	while (b && f[b - 1] != '/' && f[b - 1] != '\\') b--;
	snprintf(X[nx].name, sizeof X->name, "%.*s", (int)(z - b < 255 ? z - b : 255), f + b);
	snprintf(X[nx++].path, sizeof X->path, "%.4000s", f);
}

/* project text p builds a program and is not a test project, b the
   text of the nearest Directory.Build.props (NULL if none), which MSBuild
   imports before the project's own: its OutputType, else the props', else
   its SDK's, as Project Sdk= or an Sdk element (Web and Worker set Exe;
   measured with dotnet 10's templates, which write none), compared without
   case as MSBuild does (p and b are lowered) */
static int program(char *p, char *b)
{
	for (char *c = p; *c; c++) *c = (char)tolower((unsigned char)*c);
	for (char *c = b; c && *c; c++) *c = (char)tolower((unsigned char)*c);
	if (strstr(p, "<istestproject>true<") || (b && strstr(b, "<istestproject>true<"))) return 0;
	char *o = strstr(p, "<outputtype>") ? p : b && strstr(b, "<outputtype>") ? b : NULL;
	if (o) return strstr(o, "<outputtype>exe<") || strstr(o, "<outputtype>winexe<");
	return strstr(p, "microsoft.net.sdk.web\"") || strstr(p, "microsoft.net.sdk.worker\"");
}

/* The startup projects Visual Studio offers: the solution's .csproj
   files (quoted in a .sln, a Path attribute in a .slnx) that build a
   program; a project opened alone is its own */
static void startups(void)
{
	size_t k = strlen(P[cur].root), x = strlen(P[cur].sln);
	char *s = NULL, f[2 * PATH_MAX];
	nx = 0;
	if (x > 7 && !strcmp(P[cur].sln + x - 7, ".csproj")) startup(P[cur].sln);
	else s = text_of(P[cur].sln);
	for (char *q = s, *z; s && (z = strstr(q, ".csproj\"")); q = z + 8) {
		char *a = z, *p;
		while (a > s && a[-1] != '"') a--;
		snprintf(f, sizeof f, "%s/%.*s.csproj", P[cur].root, (int)(z - a < 2000 ? z - a : 2000), a);
		for (char *c = f + k; *c; c++) if (*c == '\\') *c = '/';   /* a .sln's separators are Windows' */
		static const char *const props[] = { "Directory.Build.props", NULL };
		char d[PATH_MAX + 32], *b = NULL;
		if (!file_root(f, props, d)) b = text_of(strcat(d, "/Directory.Build.props"));
		if ((p = text_of(f)) && program(p, b)) startup(f);
		free(p), free(b);
	}
	free(s);
}

/* The target kept (M.with_target): run (running) or only said */
static void use(Editor *e)
{
	struct stat st;
	const char *w = net ? "dotnet" : "cmake";
	if (!running) core_msg(e, "%s: %s %s", w, net ? "startup project" : "target", P[cur].target);
	else if (stat(P[cur].exe, &st)) core_msg(e, "%s: %s does not exist", w, P[cur].exe);
	else exec(e, P[cur].root, P[cur].exe);
}

static void picked(Editor *e, int i)
{
	snprintf(P[cur].target, sizeof P->target, "%s", X[i].name);
	snprintf(P[cur].exe, sizeof P->exe, "%s", X[i].path);
	use(e);
}

/* M.with_target: the target kept, the only one, or the one picked */
static void with_target(Editor *e)
{
	if (*P[cur].target) { use(e); return; }
	net ? startups() : targets();
	if (nx) qsort(X, nx, sizeof *X, byname);   /* X is NULL until a first is listed */
	for (size_t i = 0; i < nx; i++) XN[i] = X[i].name;
	if (!nx) core_msg(e, net ? "dotnet: no project here builds a program" : "cmake: no executable targets (run :CMake configure)");
	else if (nx == 1) picked(e, 0);
	else tools_select(e, net ? "Startup project" : "CMake target", XN, (int)nx, picked);
}

/* SPC m r's build ended with 0: its own project's target, whatever
   project was looked up since (MakeRun.tla) */
static void built(Editor *e) { cur = runp; net = P[cur].cs; running = 1; with_target(e); }

/* Line i of t, its first 511 bytes, into l[512]; its indent */
static size_t line_at(const Text *t, size_t i, char *l)
{
	size_t a = text_line_start(t, i), n = text_line_start(t, i + 1) - a;
	n = text_read(t, a, l, n < 511 ? n : 511);
	l[n] = 0;
	return strspn(l, " \t");
}

/* The test the cursor is in, as zig fmt lays tests out: the nearest line
   at or above the cursor's that opens one (`test "name" {`, `test name {`
   or `test {`) whose block no line starting with `}` at its indent or less
   has closed before the cursor's line; its name into nm ("" for `test {`).
   0, -1 when the cursor is in none, -2 when its name holds an escape
   zig would read as another byte (\t, \x41, \u{..}). */
static int test_at(const Text *t, size_t cur, char *nm, size_t cap)
{
	char l[512];
	size_t closed = SIZE_MAX;   /* the least indent of a } line between */
	for (size_t i = cur + 1; i-- > 0; ) {
		size_t in = line_at(t, i, l);
		if (l[in] == '}' && i < cur && in < closed) closed = in;
		if (strncmp(l + in, "test ", 5) || in >= closed) continue;
		/* the name zig test matches: a string's \" and \\ as Zig reads them; any other escape is not passed on */
		const char *b = l + in + 5;
		size_t k = 0, esc = 0;
		if (*b == '"') for (b++; *b && *b != '"' && k + 1 < cap; b++) {
			esc |= *b == '\\' && b[1] != '"' && b[1] != '\\';
			nm[k++] = *b == '\\' && b[1] ? *++b : *b;
		} else while (*b && *b != ' ' && *b != '{' && k + 1 < cap) nm[k++] = *b++;
		nm[k] = 0;
		b += *b == '"';
		b += strspn(b, " ");
		/* its { after the name (vscode-zig's pattern); a test of one line, {}, holds that line alone */
		if (*b != '{' || (b[1 + strspn(b + 1, " ")] == '}' && i < cur)) continue;
		return esc ? -2 : 0;
	}
	return -1;
}

static char zroot[PATH_MAX];   /* the project SPC m r built, where zig build run runs */

static void zrun(Editor *e) { net = 0; exec(e, zroot, "zig"); }

/* Zig's SPC m m, r, t and n (FEATURES.md F5.8), the file written first
   as zig compiles it from disk: in the project of the nearest build.zig
   (ZLS's root) zig build, zig build then zig build run on a terminal of
   its own (a build's errors to the quickfix list first, as SPC m r for
   CMake), zig build test, as Neovim's compiler/zig_build.vim and
   zig_test.vim; a file outside one alone, as Doom's zig-mode
   (zig-compile, zig-run, zig-test-buffer): zig build-exe into its
   scratch() binary, then run, zig test, in its directory.  n: the test under
   the cursor alone, zig test FILE --test-filter NAME (vscode-zig's test
   provider; zig's filter is a substring, so tests whose names hold NAME
   run too), in the project's root: a file that imports the project's
   modules, or a file above its own folder, cannot be tested so (zig
   build test has no filter) */
static int zig(Editor *e, int key)
{
	static const char *const marks[] = { "build.zig", NULL };
	char nm[512] = "";
	int at = key == 'n' ? test_at(e->buf->text, e->win->line, nm, sizeof nm) : 0;
	if (at) { core_msg(e, at == -1 ? "zig: the cursor is in no test" : "zig: a test name with escapes cannot be filtered"); return -1; }
	if (core_modified(e->buf) && core_write(e, e->buf, 0)) return -1;
	const char *f = e->buf->full;
	int pr = !file_root(f, marks, zroot);
	const char *out = pr ? NULL : scratch(f, "zig");   /* and singledir, where a file alone builds and runs */
	debugs = 0, strcpy(args, pr ? "build run" : "");   /* exec()'s arguments: zrun's, none for ran()'s program */
	Str c = { 0 };
	if (key == 'n' || (key == 't' && !pr)) {
		str_addz(&c, "zig test");
		quote(&c, f);
		if (*nm) str_addz(&c, " --test-filter"), quote(&c, nm);
	} else if (pr) str_addz(&c, key == 't' ? "zig build test" : "zig build");
	else {
		char o[PATH_MAX + 16];
		snprintf(o, sizeof o, "-femit-bin=%s", out);
		str_addz(&c, "zig build-exe");
		quote(&c, f);
		quote(&c, o);
	}
	return run(e, &c, pr ? zroot : singledir, key != 'r' ? NULL : pr ? zrun : ran);
}

/* Visual Studio's Run Tests with the cursor in a test (Ctrl+R, T): the
   innermost method, else class, whose range the server's symbols say
   holds the cursor's line, named as dotnet test names it (namespace.Class,
   a nested class after '+', then .Method; measured with xunit), each name
   the buffer's text where the symbol's name starts; a class's tests
   without those of the classes in it */
static size_t nline;         /* the line SPC m n asked about */
static void nearest(void *ctx, const LspLoc *v, int n)
{
	Editor *e = ctx;
	Str f = { 0 };
	int k = 0, meth = 0;   /* k: classes so far */
	for (int i = 0; i < n && !meth; i++) {
		const char *t = v[i].text;
		if (!t) continue;
		int ns = !strncmp(t, "[Namespace] ", 12), cl = !strncmp(t, "[Class] ", 8) || !strncmp(t, "[Interface] ", 12);
		meth = !strncmp(t, "[Method] ", 9);
		if (!(ns || cl || meth) || nline < v[i].a || nline >= v[i].z || strcmp(v[i].path, e->buf->full)) { meth = 0; continue; }
		char w[256];
		size_t m = text_read(e->buf->text, text_line_start(e->buf->text, v[i].line) + v[i].col, w, sizeof w - 1), j = 0, g = 0;
		while (j < m && (w[j] == '_' || w[j] == '.' || isalnum((unsigned char)w[j]) || (unsigned char)w[j] >= 0x80)) j++;   /* a letter outside ASCII is UTF-8's bytes from 0x80 */
		size_t q = j;
		while (q < m && w[q] == ' ') q++;   /* Gen <T> too */
		for (int in = cl && q < m && w[q] == '<'; in && q < m && w[q] != '>'; q++) g += w[q] == '<' || w[q] == ',';   /* a generic class's name is dotnet's Gen`1; a generic method's is its name alone (hypothesis) */
		str_addf(&f, "%s%.*s", !f.n ? "" : cl && k ? "+" : ".", (int)j, w), k += cl;
		if (g) str_addf(&f, "`%zu", g);
	}
	if (k) {
		Str c = { 0 }, q = { 0 };
		str_addf(&q, "FullyQualifiedName%s%s%s", meth ? "=" : "~", f.s, meth ? "" : ".");
		str_addz(&c, "test --filter"), quote(&c, q.s);   /* a generic class's ` is the shell's */
		tools_cmake(e, 0, c.s);
		str_free(&c), str_free(&q);
	} else core_msg(e, "%s", n < 0 && v ? v->text : "dotnet: no test class or method at the cursor");   /* the server's text is no format */
	str_free(&f);
}

/* Odin's SPC m m, r and t (F5.10): a package is its folder, so odin
   build, odin build then the program on a terminal of its own, and odin
   test, of the buffer's folder (odin's own "odin run ." and ols's
   "odin build ."), its binary out of the tree as a file alone's (odin
   would leave it in the folder, named after it) */
static int odin(Editor *e, int key)
{
	if (core_modified(e->buf) && core_write(e, e->buf, 0)) return -1;
	char o[PATH_MAX + 8];
	snprintf(o, sizeof o, "-out:%s", scratch(e->buf->full, "odin"));
	debugs = 0, *args = 0;
	Str c = { 0 };
	str_addz(&c, key == 't' ? "odin test ." : "odin build .");
	quote(&c, o);
	return run(e, &c, singledir, key == 'r' ? ran : NULL);
}

/* Davy's SPC m c, m m and m r in a Lean file (his my-nvim keymaps,
   FEATURES.md F5.1), in the project of the nearest lakefile: lake exe
   cache get (Mathlib's prebuilt files) and lake build (the file written
   first, as lake reads it from disk) into the build buffer and the
   quickfix list; the file's main on a terminal of its own, lake env lean
   --run so the project's modules import (outside a project lean --run, in
   its folder) */
static int lean(Editor *e, int key)
{
	static const char *const marks[] = { "lakefile.lean", "lakefile.toml", NULL };
	char root[PATH_MAX];
	const char *f = e->buf->full;
	int pr = !file_root(f, marks, root);
	if (key != 'c' && core_modified(e->buf) && core_write(e, e->buf, 0)) return -1;
	if (key == 'r') {
		char *argv[] = { "lake", "env", "lean", "--run", (char *)f, NULL };
		/* hypothesis: what Davy's Neovim SPC m r runs (his keymap names
		   only "run this file's main"); lean --run is how Lean runs one */
		if (!term_run(e, argv + 2 * !pr, root)) return 0;   /* no lakefile: root is the file's folder */
		core_msg(e, "lean: cannot start %s", argv[2 * !pr]);
		return -1;
	}
	if (!pr) { core_msg(e, "lake: no lakefile above this buffer"); return -1; }
	Str c = { 0 };
	str_addz(&c, key == 'c' ? "lake exe cache get" : "lake build");
	return run(e, &c, root, NULL);
}

/* Go's SPC m m, r, t, T, n and a (FEATURES.md F5.12), the file written
   first as go reads it from disk.  m: go build of every package of the
   module (the nearest go.mod above), so what a change breaks elsewhere
   is in the quickfix list too; r: the buffer's package built, then its
   program on a terminal of its own; in a file of another package, or a
   test, the program run last, as GoLand keeps its run configuration; t:
   the package's tests, T: the module's (failures by full path, as they
   come from many folders), n: the test the cursor is in; a: foo.go and
   its foo_test.go, as VS Code's Go: Toggle Test File.  A file outside a
   module alone: go build FILE, go test FILE and its pair (a's). */
static int go(Editor *e, int key)
{
	static const char *const marks[] = { "go.mod", NULL };
	static char last[PATH_MAX];   /* the file SPC m r last built */
	const char *f = e->buf->full;
	size_t n = strlen(f);
	int test = n > 8 && !strcmp(f + n - 8, "_test.go");
	char o[PATH_MAX + 8], pair[PATH_MAX + 8], root[PATH_MAX];
	struct stat st;
	snprintf(pair, sizeof pair, "%.*s%s", (int)(n - (test ? 8 : 3)), f, test ? ".go" : "_test.go");
	if (key == 'a') return core_edit_file(e, pair, 0);
	Str c = { 0 };
	if (key == 'n') {
		char re[1024];
		size_t at = text_line_start(e->buf->text, e->win->line), in = line_at(e->buf->text, e->win->line, o);
		/* the parse a frame would wait for, finished now (main.c) */
		core_parse(e, e->buf, NULL);
		if (syntax_go_test(e->buf->syn, e->buf->text, at + (in > e->win->col ? in : e->win->col), re, sizeof re)) { core_msg(e, "go: the cursor is in no test"); return -1; }
		str_addz(&c, strncmp(re, "^Benchmark", 10) ? "go test -v -run" : "go test -run '^$' -benchmem -bench");
		quote(&c, re);
	}
	if (core_modified(e->buf) && core_write(e, e->buf, 0)) { str_free(&c); return -1; }
	if (key == 'r') {
		int in_main = 0;
		for (size_t i = 0; !test && !in_main && i < text_lines(e->buf->text); i++)
			in_main = !line_at(e->buf->text, i, o) && !strncmp(o, "package main", 12) && strchr(" \t\r\n/", o[12]);
		if (in_main) snprintf(last, sizeof last, "%s", f);
		else if (!*last) { core_msg(e, "go: not package main: SPC m r in the program's file first"); return -1; }
		f = last;
	}
	int mod = !file_root(f, marks, root);
	const char *out = scratch(f, "go");
	debugs = 0, *args = 0;
	if (key == 'm') str_addz(&c, "go build -o " NUL);
	else if (key == 'r') str_addz(&c, "go build -o"), quote(&c, out);
	else if (key != 'n') str_addz(&c, "go test -fullpath");
	if (mod) str_addz(&c, key == 'm' || key == 'T' ? " ./..." : " .");
	else {
		quote(&c, f);
		if (key != 'm' && key != 'r' && !stat(pair, &st)) quote(&c, pair);   /* a test needs what it tests */
	}
	return run(e, &c, mod && (key == 'm' || key == 'T') ? root : singledir, key == 'r' ? ran : NULL);
}

/* ClickHouse's own functional tests (FEATURES.md F5.14): SPC m n in one
   under tests/queries/ (its .sql, .sh, .py or .expect, a .j2 of these, or
   its .reference) runs it with the repository's tests/clickhouse-test
   against the server that is up, so what differs is in the build buffer as
   the runner's diff, expected (-) against actual (+), and a write runs it
   again (make.c); SPC m a makes what it last gave the .reference.  Without
   the runner's random settings, so two runs differ only by what changed;
   build/programs/clickhouse when it is built, else $PATH's.  What it gave
   is kept out of the tree, the runner's own way to leave it, one
   directory a test, emptied before each run. */
static int clickhouse(Editor *e, int key, const char *root)
{
	const char *f = e->buf->full, *b = strrchr(f, '/') + 1, *sub = strstr(f, "/tests/queries/") + 15;
	const char *x = strstr(b, ".reference");
	size_t n = x ? (size_t)(x - b) : (size_t)(strrchr(b, '.') ? strrchr(b, '.') - b : 0);
	if (!x && n > 4 && !strcmp(b + n, ".j2")) while (n && b[n - 1] != '.') n--;
	n -= n && b[n - 1] == '.';
	if (!n || b < sub + 2) { core_msg(e, "clickhouse: this file is no test"); return -1; }
	char nm[256], dir[PATH_MAX], q[PATH_MAX + 512], out[PATH_MAX], o[300];
	snprintf(nm, sizeof nm, "%.*s", (int)n, b);
	snprintf(o, sizeof o, "/clickhouse/%s", nm);
	file_stdpath(dir, sizeof dir, 1, o);
	if (key == 'a') {
		snprintf(q, sizeof q, "%s/%.*s", dir, (int)(b - 1 - sub), sub);
		char *t = NULL;
		size_t tn = 0;
		FileId id;
		if (named(q, ".stdout", out) || file_load(out, &t, &tn, &id)) t = NULL;
		snprintf(q, sizeof q, "%.*s%s.reference", (int)(b - f), f, nm);
		FILE *g = t ? fopen(q, "wb") : NULL;
		int bad = !g || fwrite(t, 1, tn, g) < tn;
		if (g && fclose(g)) bad = 1;
		free(t);
		core_msg(e, !t ? "clickhouse: %s gave nothing its .reference lacks (SPC m n runs it)" : bad ? "clickhouse: cannot write %s.reference" : "clickhouse: %s.reference is now what the test gave", nm);
		return -bad;
	}
	if (core_modified(e->buf) && core_write(e, e->buf, 0)) return -1;
	Str c = { 0 };
	struct stat st;
	str_addz(&c, "rm -rf"), quote(&c, dir);
	str_addz(&c, "; tests/clickhouse-test --no-random-settings --no-random-merge-tree-settings -r 1 --tmp"), quote(&c, dir);
	snprintf(q, sizeof q, "%s/build/programs/clickhouse", root);
	if (!stat(q, &st)) str_addz(&c, " -b build/programs/clickhouse");
	snprintf(q, sizeof q, "^%s\\.", nm), quote(&c, q);
	return run(e, &c, root, NULL);
}

/* SPC m n in a C++ file: the GoogleTest the cursor is in, the nearest
   TEST(suite, name), TEST_F, TEST_P or TYPED_TEST at or above its line (a
   parametrized or typed one with all its instances): the target SPC m t
   chose built alone, then run with it as the filter in the project's root */
static int gtest(Editor *e)
{
	char l[1600], w[3][256] = { "" };
	size_t i = e->win->line + 1;
	while (i-- > 0) {
		size_t in = line_at(e->buf->text, i, l);
		if (sscanf(l + in, "%15[TYPEDS_F](%255[A-Za-z0-9_] , %255[A-Za-z0-9_] )", w[0], w[1], w[2]) == 3 && strstr(w[0], "TEST")) break;
	}
	if (i == (size_t)-1) { core_msg(e, "cmake: the cursor is in no TEST"); return -1; }
	if (!*P[cur].target) { core_msg(e, "cmake: SPC m t first picks the test program"); return -1; }
	if (core_modified(e->buf) && core_write(e, e->buf, 0)) return -1;
	Str c = { 0 };
	str_addf(&c, "cmake --build build --config %s --target %s &&", types[P[cur].type], P[cur].target);
	quote(&c, P[cur].exe);
	snprintf(l, sizeof l, "--gtest_filter=%s.%s:*/%s.%s/*:%s/*.%s", w[1], w[2], w[1], w[2], w[1], w[2]);
	quote(&c, l);
	return run(e, &c, P[cur].root, NULL);
}

int tools_cmake(Editor *e, int key, const char *cmd)
{
	char sub[16] = "";
	const char *rest = "";
	if (!key) {   /* :CMake's first word; the rest the program's arguments */
		cmd += strspn(cmd, " \t");
		size_t n = strcspn(cmd, " \t");
		snprintf(sub, sizeof sub, "%.*s", n < sizeof sub ? (int)n : (int)sizeof sub - 1, cmd);
		rest = cmd + n + strspn(cmd + n, " \t");
		if (n >= sizeof sub) sub[0] = '?';   /* no subcommand is that long */
	} else strcpy(sub, key == 'm' ? "build" : key == 'g' ? "configure" : key == 'r' ? "run" : key == 'd' ? "debug" : key == 't' ? "target" : key == 'T' ? "test" : key == 'n' ? "nearest" : "type");
	const char *ft = syntax_filetype(e->buf->path, NULL);
	static const char *const runner[] = { "tests/clickhouse-test", NULL };
	char root[PATH_MAX];
	if ((key == 'n' || key == 'a') && e->buf->path && strstr(e->buf->full, "/tests/queries/") && !file_root(e->buf->full, runner, root)) return clickhouse(e, key, root);
	if (key && ft && !strcmp(ft, "zig")) return zig(e, key);
	if (key && ft && !strcmp(ft, "odin")) return odin(e, key);
	if (key && ft && !strcmp(ft, "lean")) return lean(e, key);
	if (key && ft && !strcmp(ft, "go")) return go(e, key);
	net = ft && !strcmp(ft, "cs");
	int d = !strcmp(sub, "debug"), r = d || !strcmp(sub, "run");
	if (r) snprintf(args, sizeof args, "%s", rest), debugs = d;   /* only a run's: another :CMake during its build leaves them */
	if (project(e)) {
		/* the keys only, in a C or C++ buffer: the file alone; cpp_run
		   writes it first, then compiles it, then runs it where it is (or
		   debugs it: my-nvim's debug takes the binary :make built) */
		if (!net && key && (key == 'm' || r) && e->buf->path) {
			if (r && core_modified(e->buf) && core_write(e, e->buf, 0)) return -1;
			return alone(e, e->buf->full, r ? ran : NULL);
		}
		core_msg(e, net ? "dotnet: no .sln, .slnx or .csproj above this buffer" : "cmake: no CMakeLists.txt above this buffer");
		return -1;
	}
	if (!*sub) strcpy(sub, "build");
	const char *t = net ? configs[P[cur].type & 1] : types[P[cur].type];
	Str c = { 0 };
	if (!strcmp(sub, "type")) return net ? tools_select(e, "Configuration", configs, 2, typed) : tools_select(e, "CMake build type", types, 4, typed);
	if (!strcmp(sub, "info")) {
		if (net) core_msg(e, "solution: %s  configuration: %s  startup: %s", P[cur].sln, t, *P[cur].target ? P[cur].target : "(unset)");
		else core_msg(e, "root: %s  build: %s/%s  type: %s  target: %s", P[cur].root, P[cur].root, P[cur].dir, t, *P[cur].target ? P[cur].target : "(unset)");
		return 0;
	}
	if (!strcmp(sub, "nearest")) {
		nline = e->win->line;
		if (!net) return gtest(e);
		if (!lsp_locs(e->buf->lsp, "textDocument/documentSymbol", 0, 0, nearest, e)) return 0;
		core_msg(e, "dotnet: no language server to find the test at the cursor");
		return -1;
	}
	if (!strcmp(sub, "target")) { P[cur].target[0] = 0; running = 0; with_target(e); return 0; }
	if (!net && !strcmp(sub, "configure")) { typed(e, P[cur].type); return 0; }
	int ts = !strcmp(sub, "test");
	if (strcmp(sub, "build") && strcmp(sub, "clean") && strcmp(sub, net ? "configure" : "build") && !r && !ts) { core_msg(e, "%s: unknown subcommand '%s'", net ? "dotnet" : "cmake", sub); return -1; }
	if (net) {
		/* Ctrl+Shift+B, Run All Tests, Restore, Clean: the dotnet CLI on the
		   solution; test and run build first, as Visual Studio does */
#ifdef _WIN32
		if (d) { core_msg(e, "dotnet: no C# debugger on Windows yet"); return -1; }   /* homeros-clr is Linux's alone */
#endif
		str_addf(&c, "dotnet %s", r ? "build" : !strcmp(sub, "configure") ? "restore" : sub);
		quote(&c, P[cur].sln);
		if (strcmp(sub, "configure")) str_addf(&c, " -c %s%s%s", t, ts ? " " : "", ts ? rest : "");
		runp = cur;
		return run(e, &c, P[cur].root, r ? built : NULL);
	}
	/* M.build: configure first without a cache */
	if (*sub != 'c' && fresh()) configure(e, &c), str_addz(&c, " && ");
	str_addf(&c, "cmake --build %s --config %s%s", P[cur].dir, t, *sub == 'c' ? " --target clean" : "");
	/* test: then CTest, the rest of cmd its arguments (Visual Studio's Run All Tests) */
	if (ts) str_addf(&c, " && ctest --test-dir %s -C %s --output-on-failure %s", P[cur].dir, t, rest);
	runp = cur;
	return run(e, &c, P[cur].root, r ? built : NULL);
}
