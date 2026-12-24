/* reviewer's trials for PR 222 (PR 215's harness with trials added): usage trials trial */
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "text.h"
#include "tools.h"
static Editor e;
static char T[PATH_MAX];
static void put(const char *f, const char *s)
{
	char c[2 * PATH_MAX];
	snprintf(c, sizeof c, "mkdir -p \"$(dirname \"%s\")\"", f);
	CHECK(!system(c));
	FILE *o = fopen(f, "w");
	CHECK(o && fputs(s, o) >= 0 && !fclose(o));
}
static void feed(const char *k) { for (; *k; k++) keys_input(&e, *k, 0); }
static void spin(int n) { for (int i = 0; i < n; i++) loop_once(10); }
static void screen(const char *what)
{
	static Grid g;
	CHECK(!grid_resize(&g, e.rows, e.cols));
	tools_draw(&e, &g);
	printf("--- %s (msg: %s)\n", what, e.msg);
	for (int r = 0; r < e.rows; r++) {
		char l[512]; int k = 0;
		for (int c = 0; c < e.cols; c++) { unsigned ch = (unsigned)g.c[r * e.cols + c].ch[0]; l[k++] = ch >= 32 && ch < 127 ? (char)ch : ch ? '#' : ' '; }
		while (k && l[k - 1] == ' ') k--;
		l[k] = 0;
		if (k) printf("%s\n", l);
	}
}
static void makebuf(const char *what)
{
	for (Win *w = e.wins; w; w = w->next) if (w->buf->nonumber) {
		char t[4096]; size_t n = text_len(w->buf->text); if (n > 4000) n = 4000;
		text_read(w->buf->text, 0, t, n); t[n] = 0;
		printf("--- make buffer, %s:\n%s\n", what, t);
	}
}
static void proj(const char *d, const char *exe, const char *extra, const char *slow)
{
	char f[PATH_MAX], s[1024];
	snprintf(f, sizeof f, "%s/CMakeLists.txt", d);
	snprintf(s, sizeof s, "cmake_minimum_required(VERSION 3.16)\nproject(e CXX)\n%sadd_executable(%s main.cpp)\n", extra, exe);
	put(f, s);
	snprintf(f, sizeof f, "%s/main.cpp", d);
	snprintf(s, sizeof s, "#include <cstdio>\n%s\nint main() { std::puts(\"hello from %s\"); FILE *f = fopen(\"ran-%s\", \"w\"); if (f) fclose(f); }\n", slow, exe, exe);
	put(f, s);
}
int main(int argc, char **argv)
{
	const char *t = argc > 1 ? argv[1] : "";
	char tmp[] = "/tmp/zz215XXXXXX";
	CHECK(mkdtemp(tmp) && realpath(tmp, T) && !chdir(T));
	setenv("SHELL", "/bin/sh", 1);
	setenv("XDG_STATE_HOME", T, 1);
	setenv("PS1", "$ ", 1);
	CHECK(!core_open(&e, NULL));
	e.rows = 24, e.cols = 100;
	struct stat st;
	if (!strcmp(t, "busy")) {
		put("o/ask.cpp", "#include <cstdio>\nint main() { char b[200]; std::puts(\"name?\"); while (std::fgets(b, 200, stdin)) std::printf(\"got %s\", b); }\n");
		CHECK(!core_edit_file(&e, "o/ask.cpp", 0));
		feed(" mr"); spin(400); screen("first SPC m r");
		keys_input(&e, KEY_CTRL_DOT, 0);
		feed(" mr"); spin(400); screen("second SPC m r while the program waits for input");
	} else if (!strcmp(t, "stale")) {
		/* A builds slowly; meanwhile :CMake info in B */
		proj("A", "hiA", "", "#include <regex>\n#include <iostream>\n#include <map>\nstd::regex r(\"a+\");");
		proj("B", "hiB", "", "");
		CHECK(!core_edit_file(&e, "B/main.cpp", 0));
		feed(" mm"); spin(600); makebuf("B built");
		CHECK(!core_edit_file(&e, "A/main.cpp", 0));
		feed(" mr"); spin(20);
		CHECK(!core_edit_file(&e, "B/main.cpp", 0));
		feed(":CMake info\r");
		for (int i = 0; i < 3000 && stat("A/ran-hiA", &st) && stat("B/ran-hiB", &st) && stat("A/ran-hiB", &st); i++) loop_once(10);
		spin(100); screen("after SPC m r in A, then :CMake info in B");
		printf("ran-hiA in A: %d, ran-hiB in B: %d\n", !stat("A/ran-hiA", &st), !stat("B/ran-hiB", &st));
	} else if (!strcmp(t, "fuzz")) {
		proj("A", "hiA", "add_executable(hi2 main.cpp)\nadd_library(l STATIC main.cpp)\n", "");
		CHECK(!core_edit_file(&e, "A/main.cpp", 0));
		feed(" mm"); spin(700);
		CHECK(!stat("A/build/hiA", &st));
		CHECK(!system("cp -r A/build/.cmake/api/v1/reply pristine && ls pristine | head -20"));
		unsigned seed = argc > 2 ? (unsigned)atoi(argv[2]) : 1; int iters = argc > 3 ? atoi(argv[3]) : 1000, pickers = 0, msgs = 0;
		srand(seed);
		char names[64][300]; int nn = 0;
		FILE *l = popen("ls pristine", "r");
		while (nn < 64 && fgets(names[nn], 300, l)) names[nn][strcspn(names[nn], "\n")] = 0, nn++;
		pclose(l);
		for (int it = 0; it < iters; it++) {
			char f[1500], g[700], *b; size_t n; FILE *o;
			int k = rand() % nn;
			snprintf(f, sizeof f, "pristine/%s", names[k]);
			snprintf(g, sizeof g, "A/build/.cmake/api/v1/reply/%s", names[k]);
			o = fopen(f, "rb"); CHECK(o != NULL); b = malloc(1 << 20); n = fread(b, 1, 1 << 19, o); fclose(o);
			int kind = rand() % 6;
			if (kind == 0) n = (size_t)rand() % (n + 1);
			else if (kind == 1) for (int j = rand() % 8 + 1; j--; ) b[(size_t)rand() % n] = (char)rand();
			else if (kind == 2) for (int j = rand() % 8 + 1; j--; ) b[(size_t)rand() % n] = "{}[]\",:\\0 "[rand() % 11];
			else if (kind == 3) { size_t a = (size_t)rand() % n, z = (size_t)rand() % 6000; memmove(b + a + z, b + a, n - a); memset(b + a, "a/\\\"[{"[rand() % 6], z); n += z; }
			else if (kind == 4) { size_t a = (size_t)rand() % n, z = (size_t)rand() % (n - a); memmove(b + a, b + a + z, n - a - z); n -= z; }
			else { size_t a = (size_t)rand() % n, z = (size_t)rand() % (n - a) % 200; memmove(b + a + z, b + a, n - a); n += z; }
			o = fopen(g, "wb"); CHECK(o != NULL); fwrite(b, 1, n, o); fclose(o); free(b);
			e.msg[0] = 0;
			feed(":CMake target\r");
			if (*e.msg) msgs++; else pickers++;
			keys_input(&e, 27, 0);
			if (rand() % 8) { snprintf(f, sizeof f, "cp pristine/%s %s", names[k], g); CHECK(!system(f)); }
		}
		printf("fuzz seed %u: %d iterations, %d ended in a message, %d in a picker\n", seed, iters, msgs, pickers);
	} else if (!strcmp(t, "args2")) {
		/* :CMake run one two, then :CMake info while it builds: are the arguments kept? */
		put("A/CMakeLists.txt", "cmake_minimum_required(VERSION 3.16)\nproject(e CXX)\nadd_executable(hiA main.cpp)\n");
		put("A/main.cpp", "#include <cstdio>\n#include <regex>\n#include <iostream>\nstd::regex r(\"a+\");\nint main(int c, char **v) { FILE *f = fopen(\"ran-args\", \"w\"); for (int i = 1; i < c; i++) fprintf(f, \"[%s]\", v[i]); fclose(f); return 1; }\n");
		CHECK(!core_edit_file(&e, "A/main.cpp", 0));
		feed(":CMake run one two\r"); spin(20);
		if (argc > 2) feed(":CMake info\r");
		for (int i = 0; i < 3000 && stat("A/ran-args", &st); i++) loop_once(10);
		spin(50); CHECK(!system("echo \"args seen: $(cat A/ran-args)\""));
		screen("after the run (exit 1: pane stays)");
	} else if (!strcmp(t, "ccedit")) {
		proj("A", "hiA", "", "");
		put("o/x.txt", "");
		CHECK(!chdir("o") && !core_edit_file(&e, "../A/main.cpp", 0));
		feed(" mm"); spin(600);
		feed(" cc\r"); spin(300); makebuf("SPC c c, Enter");
		feed(" cc --verbose\r"); spin(300); makebuf("SPC c c, ' --verbose' typed after the offered command, Enter");
	} else if (!strcmp(t, "ccmid")) {
		/* the offered command edited in its middle, not at its end */
		proj("A", "hiA", "", "");
		put("o/x.txt", "");
		CHECK(!chdir("o") && !core_edit_file(&e, "../A/main.cpp", 0));
		feed(" mm"); spin(600);
		feed(" cc"); for (int i = 0; i < 5; i++) keys_input(&e, KEY_BS, 0); feed("Release\r"); spin(300); makebuf("SPC c c, Debug retyped as Release, Enter");
	} else if (!strcmp(t, "ctest")) {
		put("A/CMakeLists.txt", "cmake_minimum_required(VERSION 3.16)\nproject(e CXX)\nenable_testing()\nadd_executable(hiA main.cpp)\nadd_test(NAME one COMMAND hiA)\nadd_test(NAME two COMMAND hiA fail)\n");
		put("A/main.cpp", "#include <cstdio>\nint main(int c, char **) { std::puts(c > 1 ? \"bad\" : \"good\"); return c > 1; }\n");
		put("o/x.txt", "");
		CHECK(!chdir("o") && !core_edit_file(&e, "../A/main.cpp", 0));
		feed(":CMake test\r"); spin(900); makebuf(":CMake test");
		feed(":CMake test -R one\r"); spin(500); makebuf(":CMake test -R one");
	} else if (!strcmp(t, "dbg")) {
		/* F5 in a project, then SPC m r: does the run still go to the debugger? */
		proj("A", "hiA", "", "");
		CHECK(!core_edit_file(&e, "A/main.cpp", 0));
		e.msg[0] = 0; keys_input(&e, KEY_F5, 0);
		for (int i = 0; i < 1500 && !*e.msg; i++) loop_once(10);
		printf("F5: msg: %s; ran: %d\n", e.msg, !stat("A/ran-hiA", &st));
		e.msg[0] = 0;
		feed(" mr");
		for (int i = 0; i < 1500 && stat("A/ran-hiA", &st); i++) loop_once(10);
		printf("SPC m r: msg: %s; ran: %d\n", e.msg, !stat("A/ran-hiA", &st));
		e.msg[0] = 0; e.mode = MODE_NORMAL;
		feed(":CMake debug x y\r"); spin(20); feed(":CMake run\r");
		for (int i = 0; i < 1500 && !*e.msg; i++) loop_once(10);
		spin(100); printf(":CMake debug x y then :CMake run during its build: msg: %s\n", e.msg);
	} else if (!strcmp(t, "cycle")) {
		put("o/ask.cpp", "#include <cstdio>\nint main() { char b[200]; std::puts(\"name?\"); while (std::fgets(b, 200, stdin)) std::printf(\"got %s\", b); }\n");
		CHECK(!core_edit_file(&e, "o/ask.cpp", 0));
		feed(" mr"); spin(500); printf("after SPC m r: terminal %d\n", tools_term());
		for (int i = 0; i < 7; i++) { keys_input(&e, KEY_CTRL_DOT, 0); spin(30); char w[40]; snprintf(w, sizeof w, "Ctrl+. %d (terminal %d)", i + 1, tools_term()); screen(w); }
	} else if (!strcmp(t, "hide")) {
		put("o/ask.cpp", "#include <cstdio>\nint main() { char b[200]; std::puts(\"name?\"); while (std::fgets(b, 200, stdin)) std::printf(\"got %s\", b); }\n");
		CHECK(!core_edit_file(&e, "o/ask.cpp", 0));
		feed(" mr"); spin(500); screen("SPC m r, program waits");
		keys_input(&e, KEY_CTRL_DOT, 0); spin(20); screen("Ctrl+.");
		CHECK(!system("echo \"after Ctrl+.: programs running: $(pgrep -c ask-)\""));
		keys_input(&e, KEY_CTRL_DOT, 0); spin(100); screen("Ctrl+. again");
		keys_input(&e, KEY_CTRL_DOT, 0); spin(20);
		feed(" mr"); spin(500); screen("SPC m r again");
		CHECK(!system("echo \"programs running: $(pgrep -c ask-)\""));
	} else if (!strcmp(t, "fast")) {
		proj("A", "hiA", "", "");
		CHECK(!core_edit_file(&e, "A/main.cpp", 0));
		feed(" mr");
		for (int i = 0; i < 3000 && stat("A/ran-hiA", &st); i++) loop_once(10);
		spin(100); screen("SPC m r on a program that prints one line and exits 0");
		printf("terminal shown: %d\n", tools_term());
	} else if (!strcmp(t, "outdir")) {
		proj("O", "hiO", "set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)\n", "");
		CHECK(!core_edit_file(&e, "O/main.cpp", 0));
		feed(" mr"); spin(900); screen("SPC m r, executable outside build/"); makebuf("");
		printf("O/bin/hiO exists: %d\n", !stat("O/bin/hiO", &st));
	} else if (!strcmp(t, "args")) {
		proj("A", "hiA", "", "");
		CHECK(!core_edit_file(&e, "A/main.cpp", 0));
		feed(":CMake run one two\r"); spin(100); printf("msg: %s\n", e.msg);
		put("o/notes.txt", "hello\n");
		CHECK(!core_edit_file(&e, "o/notes.txt", 0));
		feed(":CMake run\r"); spin(300); printf("msg: %s\n", e.msg); makebuf(":CMake run in notes.txt outside a project");
	} else if (!strcmp(t, "write")) {
		proj("A", "hiA", "", "#include <regex>\n#include <iostream>\nstd::regex r(\"a+\");");
		CHECK(!core_edit_file(&e, "A/main.cpp", 0));
		feed(" mr"); spin(30);
		feed("A \033"); CHECK(!core_write(&e, e.buf, 0));
		for (int i = 0; i < 2000 && stat("A/build/hiA", &st); i++) loop_once(10);
		spin(300); printf("built: %d  ran: %d  terminal: %d\n", !stat("A/build/hiA", &st), !stat("A/ran-hiA", &st), tools_term());
	} else if (!strcmp(t, "cc")) {
		proj("A", "hiA", "", "");
		put("o/x.txt", "");
		CHECK(!chdir("o") && !core_edit_file(&e, "../A/main.cpp", 0));
		feed(" mm"); spin(600); makebuf("SPC m m");
		feed(" cc\r"); spin(300); makebuf("SPC c c, Enter");
	}
	return 0;
}
