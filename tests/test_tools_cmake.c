/* requirements (design/FEATURES.md): F5.2 F5.7 */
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

int main(void)
{
	FILE *f = fopen("tests/test_tools_cmake.txt", "r");
	CHECK(f != NULL);
	/* csharp-ls's documentSymbol answer for s/tests/T.cs below (recorded,
	   0.28.0), but Inner's range ends at its line's end, not at the next
	   line's start, as other servers end a range */
	char syms[PATH_MAX];
	CHECK(realpath("tests/test_tools_cmake_cs.json", syms));
	setenv("SYMS", syms, 1);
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
	   debugger (here the engine says it is Windows only) */
	put("e/notes.txt", "");
	put("e/q.sql", "SELECT 1\n");
	for (const char *const *f = (const char *const[]){ "e/notes.txt", "e/q.sql", NULL }; *f; f++) {
		CHECK(!core_edit_file(&e, *f, 0));
		keys_input(&e, KEY_F5, 0);   /* not in other files; in a .sql one it is SQL's */
		for (int i = 0; i < 20; i++) loop_once(10);
		if (!strncmp(e.msg, "debug: ", 7) || (f[1] ? 0 : !strstr(e.msg, "onnect"))) { fprintf(stderr, "F5 in %s: %s\n", *f, e.msg); CHECK(0); }
	}
	CHECK(!core_edit_file(&e, "e/src/main.cpp", 0));
	for (int k = 0; k < 2; k++) {
		k ? feed(":CMake debug a  b\r") : keys_input(&e, KEY_F5, 0);
		for (int i = 0; i < 6000 && strncmp(e.msg, "debug: ", 7); i++) loop_once(10);
		snprintf(path, sizeof path, "debug: starting '%s/e/build/src/hi'%s", T, k ? " a  b" : " ");
		if (strcmp(e.msg, path)) { fprintf(stderr, "F5: %s\n", e.msg); CHECK(0); }
		for (int i = 0; i < 500 && !strstr(e.msg, "Windows only"); i++) loop_once(10);
		CHECK(!strcmp(e.msg, "debug: debugging is Windows only for now"));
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
	snprintf(path, sizeof path, "debug: starting '%s/homeros/cpp/a%%b-", T);
	if (strncmp(e.msg, path, strlen(path)) || strlen(e.msg) != strlen(path) + 10) { fprintf(stderr, "F5 alone: %s\n", e.msg); CHECK(0); }
	for (int i = 0; i < 500 && !strstr(e.msg, "Windows only"); i++) loop_once(10);
	CHECK(!core_modified(e.buf));
	for (int i = 0; i < 500 && tools_term(); i++) loop_once(10);

	/* C#: the same keys drive the dotnet CLI on Visual Studio's solution,
	   the nearest .slnx or .sln above the file, else the nearest .csproj;
	   first through a stand-in that logs how it was called */
	snprintf(path, sizeof path, "%s/log", T);
	remove(path);
	put("bin/dotnet", "#!/bin/sh\necho \"$PWD|${0##*/} $*\" >> \"$T/log\"\n");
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
	static const struct { const char *file, *keys, *want; } cs[] = {
		{ "s/app/Program.cs", " mm", "$T/s|dotnet build $T/s/S.sln -c Debug" },
		{ NULL, ":CMake clean\r", "$T/s|dotnet clean $T/s/S.sln -c Debug" },
		{ NULL, " mg", "$T/s|dotnet restore $T/s/S.sln" },
		{ NULL, " mT", "$T/s|dotnet test $T/s/S.sln -c Debug" },
		{ NULL, ":CMake test --filter Name~A\r", "$T/s|dotnet test $T/s/S.sln -c Debug --filter Name~A" },
		{ NULL, " mb", "! dotnet: configuration Release" },   /* the picker's second */
		{ NULL, " mm", "$T/s|dotnet build $T/s/S.sln -c Release" },
		{ NULL, " mt", "! dotnet: startup project App" },   /* neither a library nor a test project */
		{ NULL, " mr", "$T/s|dotnet build $T/s/S.sln -c Release" },
		{ NULL, "", "$T/s/app|dotnet run --project $T/s/app/App.csproj -c Release --no-build --" },
		/* a C++ file looked at while the build runs: its end still runs
		   the C# program (MakeRun.tla) */
		{ NULL, " mr:e p/src/deep/x.cpp\r:CMake info\r", "$T/s|dotnet build $T/s/S.sln -c Release" },
		{ "s/app/Program.cs", "", "$T/s/app|dotnet run --project $T/s/app/App.csproj -c Release --no-build --" },
		{ NULL, ":CMake run a b\r", "$T/s|dotnet build $T/s/S.sln -c Release" },
		{ NULL, "", "$T/s/app|dotnet run --project $T/s/app/App.csproj -c Release --no-build -- a b" },
		{ NULL, ":CMake info\r", "! solution: $T/s/S.sln  configuration: Release  startup: App" },
		{ NULL, " md", "! dotnet: no C# debugger yet" },
		{ NULL, ":CMake bogus\r", "! dotnet: unknown subcommand 'bogus'" },
		{ "x/a/A.cs", " mm", "$T/x|dotnet build $T/x/X.slnx -c Debug" },
		{ NULL, " mt", "! dotnet: startup project B" },   /* the picker's second, by name */
		{ "c/sub/F.cs", " mm", "$T/c|dotnet build $T/c/C.csproj -c Debug" },
		{ NULL, " mt", "! dotnet: startup project C" },   /* a project alone is its own */
		{ "n/z.cs", " mm", "! dotnet: no .sln, .slnx or .csproj above this buffer" },
		{ NULL, " mr", "! dotnet: no .sln, .slnx or .csproj above this buffer" },
	};
	int j = 0;
	for (size_t i = 0; i < sizeof cs / sizeof *cs; i++) {
		for (int k = 0; k < 500 && tools_term(); k++) loop_once(10);   /* the run before ended: its pane closed */
		e.msg[0] = 0;
		if (cs[i].file) CHECK(!core_edit_file(&e, cs[i].file, 0));
		feed(cs[i].keys);
		if (strstr(cs[i].want, "configuration Release") || strstr(cs[i].want, "project B")) {
			for (int k = 0; k < 500 && !picking(); k++) loop_once(10);
			CHECK(picking());
			keys_input(&e, 14, 0), keys_input(&e, '\r', 0);   /* C-n: the second */
		}
		char m[600];
		for (int k = 0; k < 500; k++, loop_once(10))
			if (*cs[i].want == '!' ? (norm(m, e.msg), !strcmp(m, cs[i].want + 2)) : logged(got, 24) > j) break;
		if (*cs[i].want == '!') { if (strcmp(m, cs[i].want + 2)) printf("C# %zu: said %s\n", i, m); CHECK(!strcmp(m, cs[i].want + 2)); continue; }
		if (logged(got, 24) <= j) printf("C# %zu: nothing ran; said %s\n", i, e.msg);
		CHECK(logged(got, 24) > j);
		if (strcmp(got[j], cs[i].want)) printf("C# %zu: %s\n   not %s\n", i, got[j], cs[i].want);
		CHECK(!strcmp(got[j++], cs[i].want));
	}
	/* SPC m n, Visual Studio's Run Tests in a test method or class: the
	   one the language server's symbols put the cursor in; through a
	   stand-in server giving csharp-ls's answer for this file */
	feed(":e x/a/A.cs\r mn");   /* opened before any server: none */
	for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
	CHECK(!strcmp(e.msg, "dotnet: no language server to find the test at the cursor"));
	put("bin/csharp-ls", "#!/usr/bin/python3\nimport json, os, sys\ni, o = sys.stdin.buffer, sys.stdout.buffer\n"
	    "while True:\n    n = 0\n    while (l := i.readline().strip()):\n        n = int(l.split(b':')[1]) if l.lower().startswith(b'content-length') else n\n"
	    "    if not n: break\n    m = json.loads(i.read(n))\n    if 'id' not in m or 'method' not in m: continue\n"
	    "    r = {'capabilities': {'documentSymbolProvider': True, 'textDocumentSync': 2}} if m['method'] == 'initialize' else "
	    "json.load(open(os.environ['SYMS'])) if m['method'] == 'textDocument/documentSymbol' else None\n"
	    "    b = json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': r}).encode()\n    o.write(b'Content-Length: %d\\r\\n\\r\\n' % len(b) + b); o.flush()\n");
	CHECK(!chmod("bin/csharp-ls", 0755));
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
		for (int k = 0; k < 500 && (at[i].want ? logged(got, 24) <= j : !e.msg[0]); k++) loop_once(10);
		if (!at[i].want) { CHECK(!strcmp(e.msg, "dotnet: no test class or method at the cursor")); continue; }
		CHECK(logged(got, 24) > j);
		if (strcmp(got[j], w)) printf("SPC m n at %zu: %s\n   not %s\n", at[i].line, got[j], w);
		CHECK(!strcmp(got[j++], w));
		for (int k = 0; k < 500 && tools_term(); k++) loop_once(10);
	}
	e.msg[0] = 0;
	core_goto(&e, 7, 0);
	feed(" mn:e x/a/A.cs\r");   /* the answer comes to another buffer: not its symbols */
	for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
	CHECK(!strcmp(e.msg, "dotnet: no test class or method at the cursor"));
	e.msg[0] = 0;
	feed(":e p/src/deep/x.cpp\r mn");
	for (int k = 0; k < 500 && !e.msg[0]; k++) loop_once(10);
	CHECK(!strcmp(e.msg, "cmake: test at the cursor is C#'s"));
	for (int i = 0; i < 10; i++) loop_once(10);
	CHECK(logged(got, 24) == j);   /* nothing more ran: no file compiled alone */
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
	}

	free(path0);
	snprintf(path, sizeof path, "rm -rf %s", T);
	CHECK(!system(path));
	core_free(&e);
	printf("test_tools_cmake: ok\n");
	return 0;
}
