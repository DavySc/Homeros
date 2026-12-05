/* SPC m m, m g, m b and :CMake (tools.h): Davy's my-nvim, its
   lua/config/cmake.lua (the project's configure, build and clean, with its
   build type) and ftplugin/cpp.lua (SPC m m on a file outside a project
   compiles it alone).  Commands run in :make's buffer (make.c), the
   project's in its root, so SPC c C runs one again and the errors are the
   quickfix list; my-nvim reads the output once the job ends. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tools.h"
#include "core.h"
#include "file.h"
#include "make.h"
#include "str.h"

#ifdef _WIN32
#define EXE ".exe"
#define PATHSEP ";"
#else
#define EXE ""
#define PATHSEP ":"
#endif

static const char *const types[] = { "Debug", "RelWithDebInfo", "Release", "MinSizeRel" };

/* The projects seen, each with its build type (my-nvim's projects, keyed
   by root); P[cur] is the one the picker of build types is for */
static struct Proj { char root[PATH_MAX]; int type; } *P;
static size_t np, cur;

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

/* The project of the current buffer (its directory; the current one for a
   buffer without a name): the topmost directory of the unbroken chain of
   CMakeLists.txt above it (find_root), into P[cur], made on first use */
static int project(Editor *e)
{
	static const char *const marks[] = { "CMakeLists.txt", NULL }, *const none[] = { NULL };
	char f[PATH_MAX + 2], r[PATH_MAX], up[PATH_MAX], dir[PATH_MAX];
	if (!getcwd(f, PATH_MAX)) strcpy(f, "/");
	strcat(f, "/.");   /* a name in the current directory (tools_pick's) */
	if (file_root(e->buf->path ? e->buf->full : f, marks, r)) return -1;
	while (!file_root(r, marks, up) && (file_root(r, none, dir), !strcmp(up, dir))) strcpy(r, up);
	for (cur = 0; cur < np && strcmp(P[cur].root, r); cur++) {}
	if (cur == np) {
		struct Proj *q = realloc(P, (np + 1) * sizeof *P);
		if (!q) return -1;
		P = q;
		strcpy(P[np].root, r);
		P[np++].type = 0;
	}
	return 0;
}

/* No build directory yet: no CMakeCache.txt in it */
static int fresh(void)
{
	char f[PATH_MAX + 32];
	struct stat st;
	snprintf(f, sizeof f, "%s/build/CMakeCache.txt", P[cur].root);
	return stat(f, &st) != 0;
}

/* M.configure: the build directory's compile_commands.json is the one
   clangd finds (it looks in build/ above each file), so it is not linked
   to the root; a generator only for a new build directory (no cache), as
   re-giving one is an error */
static void configure(Editor *e, Str *c)
{
	int n = fresh();
	str_addf(c, "cmake -S . -B build -DCMAKE_BUILD_TYPE=%s -DCMAKE_EXPORT_COMPILE_COMMANDS=ON", types[P[cur].type]);
	if (n && on_path("ninja")) str_addz(c, " -G Ninja");
#ifdef _WIN32
	/* Visual Studio's generators write no compile_commands.json */
	else if (n) core_msg(e, "cmake: ninja not found; clangd needs it for compile_commands.json (winget install Ninja-build.Ninja)");
#endif
	(void)e;
}

/* c run in the project's root, or the file's command (root NULL) where
   the editor is */
static int run(Editor *e, Str *c, const char *root)
{
	int r = c->s ? make_run(e, c->s, root) : -1;
	str_free(c);
	return r;
}

/* The picker's choice (M.select_build_type): configure again with it */
static void typed(Editor *e, int i)
{
	Str c = { 0 };
	P[cur].type = i;
	configure(e, &c);
	run(e, &c, P[cur].root);
}

/* ftplugin/cpp.lua's makeprg: file f alone, by the first compiler on
   $PATH, into a binary out of the tree named after f's whole path (as
   Vim's 'undodir' names files; my-nvim adds a hash of it instead) */
static int alone(Editor *e, const char *f)
{
	size_t n = strlen(f);
	int c = n > 2 && !strcmp(f + n - 2, ".c"), i = 0;
	const char *const *k = c ? (const char *const[]){ "gcc", "clang", "cl" } : (const char *const[]){ "g++", "clang++", "cl" };
	while (i < 3 && !on_path(k[i])) i++;
	char out[PATH_MAX], name[PATH_MAX + 8] = "/cpp/";
	size_t j = 5;
	for (const char *p = f; *p && j < PATH_MAX; p++) name[j++] = *p == '/' || *p == '\\' || *p == ':' ? '%' : *p;
	strcpy(name + j, EXE);
	file_stdpath(out, sizeof out, 1, name);
	file_mkdirs(out);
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
	return run(e, &s, NULL);
}

int tools_cmake(Editor *e, const char *sub)
{
	if (project(e)) {
		if (!sub && e->buf->path) return alone(e, e->buf->full);
		core_msg(e, "cmake: no CMakeLists.txt above this buffer");
		return -1;
	}
	if (!sub || !*sub) sub = "build";
	const char *t = types[P[cur].type];
	Str c = { 0 };
	if (!strcmp(sub, "type")) return tools_select(e, "CMake build type", types, 4, typed);
	if (!strcmp(sub, "info")) { core_msg(e, "root: %s  build: %s/build  type: %s", P[cur].root, P[cur].root, t); return 0; }
	if (!strcmp(sub, "configure")) { typed(e, P[cur].type); return 0; }
	if (strcmp(sub, "build") && strcmp(sub, "clean")) { core_msg(e, "cmake: unknown subcommand '%s'", sub); return -1; }
	/* M.build: configure first without a cache */
	if (*sub == 'b' && fresh()) configure(e, &c), str_addz(&c, " && ");
	str_addf(&c, "cmake --build build --config %s%s", t, *sub == 'c' ? " --target clean" : "");
	return run(e, &c, P[cur].root);
}
