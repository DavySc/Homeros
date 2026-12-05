/* requirements (design/FEATURES.md): F5.2 */
/* SPC m m, m g, m b and :CMake (tools.h): each step of
   tests/test_tools_cmake.txt runs what Davy's my-nvim runs there (recorded
   by tests/test_tools_cmake.lua), in the same directory, through stand-ins
   for cmake and the compilers that log how they were called; then real
   cmake, ninja and g++ build a project and a file, their errors (a CMake
   one relative to the project) the quickfix list. */
#include <limits.h>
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
	FILE *f = fopen("log", "r");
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
	CHECK(!"the make buffer never ended in the line expected");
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
		if (tools_term()) keys_input(&e, KEY_CTRL_DOT, 0);   /* hidden, the shell kept */
		nw = 0;
		remove("log");
		if (!more) break;
		steps++;
		char *a = s + 2, *w = strchr(a, ' ');
		if (w) *w++ = 0;
		e.msg[0] = 0;
		if (!strcmp(a, "files")) for (char *t = strtok(w, " "); t; t = strtok(NULL, " ")) put(t, "");
		else if (!strcmp(a, "write")) { char *c = strchr(w, ' '); *c++ = 0; put(w, c); }
		else if (!strcmp(a, "exe")) {
			put(w, "#!/bin/sh\necho \"$PWD|$0\" >> \"$T/log\"\n");
			CHECK(!chmod(w, 0755));
		} else if (!strcmp(a, "tools")) {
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
	CHECK(steps > 30);
	/* each project keeps its build type (Release, picked above) */
	CHECK(!core_edit_file(&e, "p/src/deep/x.cpp", 0));
	feed(":CMake info\r");
	snprintf(path, sizeof path, "root: %s/p  build: %s/p/build  type: Release  target: zeta", T, T);
	CHECK(!strcmp(e.msg, path));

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
	put("e/src/main.cpp", "int main() { return 0; }\n");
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
	put("e/src/main.cpp", "#include <stdio.h>\nint main(void) { FILE *f = fopen(\"ran\", \"a\"); return !f || fputs(\"x\\n\", f) < 0 || fclose(f); }\n");
	feed(" mr");
	until("Compilation finished");
	for (int i = 0; i < 500 && stat("e/ran", &st); i++) loop_once(10);
	CHECK(tools_term() && !stat("e/ran", &st) && st.st_size == 2);
	keys_input(&e, KEY_CTRL_DOT, 0);
	CHECK(!core_write(&e, e.buf, 0));   /* a write runs the build again, not the program */
	until("Compilation finished");
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(!tools_term() && !stat("e/ran", &st) && st.st_size == 2);
	feed(" cC");
	until("Compilation finished");
	for (int i = 0; i < 50; i++) loop_once(10);
	CHECK(!tools_term() && !stat("e/ran", &st) && st.st_size == 2);

	/* a file outside a project, its name quoted for the shell, into
	   stdpath("state")/cpp under its whole path */
	put("r/it's a.cpp", "int main() { return 3; }\n");
	CHECK(!core_edit_file(&e, "r/it's a.cpp", 0));
	feed(" mm");
	until("Compilation finished");
	char out[4 * PATH_MAX];
	snprintf(path, sizeof path, "%s/r/it's a.cpp", T);
	for (char *c = path; *c; c++) if (*c == '/') *c = '%';
	snprintf(out, sizeof out, "%s/homeros/cpp/%.4000s", T, path);
	CHECK(!stat(out, &st) && (st.st_mode & S_IXUSR));

	free(path0);
	snprintf(path, sizeof path, "rm -rf %s", T);
	CHECK(!system(path));
	core_free(&e);
	printf("test_tools_cmake: ok\n");
	return 0;
}
