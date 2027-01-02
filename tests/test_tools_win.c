/* The recent picker on Windows (src/tools/check.sh runs it under Wine):
   paths with drive letters and '\', as file_full and GetCurrentDirectory give
   them, are shown relative to the cwd, a file open both as a buffer and in
   v:oldfiles is listed once, the current buffer and homeros' own files are
   left out, and the frecency file is written and read back (the smart
   picker ranks a visited file first), the files picker never runs
   find.exe but walks the folder itself, a git project's files come from git alone, in '\' spelling,
   :make's errors name C:\ paths, SPC m g and SPC m m quote for cmd.exe,
   what a crash left unsaved is back in its file's window,
   and the terminal (Ctrl+.) runs cmd.exe on a pseudo-console. */
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "session.h"
#include "shada.h"
#include "tools.h"
static Editor e;
static Grid g;

static void put(const char *f, const char *s)
{
	FILE *fp = fopen(f, "wb");
	CHECK(fp && fputs(s, fp) >= 0 && !fclose(fp));
}

/* the line of the current buffer that ends in t, else -1 */
static long ends(const char *t)
{
	size_t n, k = strlen(t);
	for (size_t i = 0; i < core_lines(&e); i++) {
		const char *l = (const char *)core_line(&e, i, &n);
		if (n >= k && !memcmp(l + n - k, t, k)) return (long)i;
	}
	return -1;
}

/* the list as drawn, rows joined by '|' (as tests/test_tools_pick.c reads it) */
static void rows(char *out, size_t cap)
{
	size_t n = 0;
	out[0] = 0;
	core_draw(&e, NULL, &g);
	tools_draw(&e, &g);
	for (int r = 0; r < g.rows; r++) {
		char line[1024];
		size_t k = 0;
		for (int c = 0; c < g.cols && k + 4 < sizeof line; c++) {
			Cell *x = &g.c[r * g.cols + c];
			memcpy(line + k, x->ch, x->len); k += x->len;
		}
		line[k] = 0;
		char *s = strstr(line, "\xe2\x94\x82"), *z;
		if (strstr(line, "\xe2\x94\x9c") || !s || !(z = strstr(s + 3, "\xe2\x94\x82"))) continue;
		s += 3; *z = 0;
		while (*s == ' ') s++;
		while (z > s && z[-1] == ' ') *--z = 0;
		if (!*s || strstr(s, "> ") == s) continue;
		/* past the file icon and its space */
		char *sp = strchr(s, ' ');
		if (sp) s = sp + 1;
		n += (size_t)snprintf(out + n, cap - n, "%s|", s);
	}
}

/* an editor of its own that dies with unsaved text in Left.txt, and the next,
   which has it in that file's window: its journal's name is in lower case */
static int crash(const char *step)
{
	int dies = !strcmp(step, "dies");
	CHECK(!core_open(&e, NULL) && !grid_resize(&g, 40, 140));
	core_session_start(&e, 1);
	if (dies) { CHECK(!core_edit_file(&e, "Left.txt", 0)); keys_input(&e, 'x', 0); }
	const Buf *b = core_buf_path(&e, "Left.txt");
	CHECK(b == e.buf && core_modified(b) && text_len(b->text) == 4 && !core_buf_find(&e, b->nr + 1));
	core_session_end(&e, !dies);
	if (!dies) core_free(&e);
	fflush(stdout);
	_exit(0);
}

int main(int argc, char **argv)
{
	if (argc > 1) return crash(argv[1]);
	char d[MAX_PATH], f[3 * MAX_PATH], st[3 * MAX_PATH], got[4096];
	CHECK(GetTempPathA(sizeof d, d));
	strcat(d, "homeros-pick");
	_mkdir(d);
	CHECK(!_chdir(d));
	CHECK(_getcwd(d, sizeof d));
	_mkdir("sub");
	_mkdir("state");
	put("a.txt", "a\n"); put("b.txt", "b\n"); put("sub\\zqc.txt", "c\n"); put("sub\\zqd.txt", "d\n");
	snprintf(st, sizeof st, "XDG_STATE_HOME=%s\\state", d);
	CHECK(!_putenv(st));
	CHECK(!_putenv("XDG_DATA_HOME="));   /* the frecency into %LOCALAPPDATA%: set it here */
	snprintf(st, sizeof st, "LOCALAPPDATA=%s\\state", d);
	CHECK(!_putenv(st));
	put("Left.txt", "left\n");
	for (int i = 0; i < 2; i++) {
		snprintf(st, sizeof st, "\"%s\" %s", argv[0], i ? "back" : "dies");
		CHECK(!system(st));
	}
	remove("Left.txt");
	/* v:oldfiles: b (also a buffer below, typed with '/'), sub\zqc and zqd, a file of
	   homeros' own, and a (the current buffer) */
	snprintf(f, sizeof f, "9 %s\\b.txt\n8 %s\\sub\\zqc.txt\n7 %s\\sub\\zqd.txt\n6 %s\\state\\homeros-data\\x\n5 %s\\a.txt\n", d, d, d, d, d);
	snprintf(st, sizeof st, "%s\\state\\homeros-data\\oldfiles", d);
	_mkdir("state\\homeros-data");
	put(st, f);
	/* sub\zqd visited often: its frecency deadline far ahead */
	snprintf(f, sizeof f, "1e12 %s\\sub\\zqd.txt\n", d);
	snprintf(st, sizeof st, "%s\\state\\homeros-data\\picker-frecency", d);
	put(st, f);
	CHECK(!shada_read());
	snprintf(f, sizeof f, "%c:/%s/b.txt", d[0], d + 3);
	CHECK(!core_open(&e, f));
	CHECK(!core_edit_file(&e, "a.txt", 0));
	CHECK(!grid_resize(&g, 40, 140));
	CHECK(!tools_pick(&e, PICK_RECENT));
	rows(got, sizeof got);
	if (strcmp(got, "b.txt|sub\\zqc.txt|sub\\zqd.txt|")) { fprintf(stderr, "recent: %s\n", got); CHECK(0); }
	tools_key(&e, KEY_ESC);
	/* smart, "zq" (in no temp directory's name): the same match, so the
	   frecency decides; the walk's other files after them */
	CHECK(!tools_pick(&e, PICK_SMART));
	for (const char *k = "zq"; *k; k++) CHECK(tools_key(&e, *k));
	rows(got, sizeof got);
	if (strncmp(got, "sub\\zqd.txt|sub\\zqc.txt|", 24) || strstr(got + 24, "sub\\zqd.txt|") || strstr(got + 24, "|sub\\zqc.txt|")) { fprintf(stderr, "smart: %s\n", got); CHECK(0); }
	tools_key(&e, KEY_ESC);
	tools_key(&e, KEY_ESC);
	/* the picker's first open visits the open buffers: the frecency file */
	snprintf(st, sizeof st, "%s\\state\\homeros-data\\picker-frecency", d);
	FILE *fp = fopen(st, "rb");
	CHECK(fp);
	size_t n = fread(got, 1, sizeof got - 1, fp);
	got[n] = 0;
	fclose(fp);
	CHECK(strstr(got, "\\a.txt\n") && strstr(got, "\\b.txt\n") && strstr(got, "\\sub\\zqd.txt\n"));
	/* files with neither fd nor rg on PATH: our own walk (Wine's find.exe,
	   like Windows', searches text, so it is never run), not a hidden
	   file; one made after a look shows in the next (Davy, 2026-12-02) */
	CHECK(!_putenv("PATH=C:\\windows\\system32"));
	DeleteFileA("sub\\zqn.txt");
	put("zqh.txt", "h\n");
	CHECK(SetFileAttributesA("zqh.txt", FILE_ATTRIBUTE_HIDDEN));
	for (int k = 0; k < 2; k++) {
		tools_pick(&e, PICK_FILES);
		for (int i = 0; i < 10; i++) loop_once(50);
		rows(got, sizeof got);
		if (!strstr(got, "sub\\zqc.txt|") || !strstr(got, "sub\\zqn.txt|") != !k || strstr(got, "zqh")) { fprintf(stderr, "files %d: %s\n", k, got); CHECK(0); }
		tools_key(&e, KEY_ESC);
		put("sub\\zqn.txt", "n\n");
	}
	/* a git project with only git on PATH, as the Windows zip (git_win.c
	   stands in for it): its names, printed with '/', spelled as the
	   buffers' '\', so a file both open and listed shows once */
	_mkdir("proj"); _mkdir("proj\\.git"); _mkdir("proj\\sub");
	put("proj\\a.txt", "a\n"); put("proj\\sub\\zqc.txt", "c\n"); put("proj\\sub\\onlygit.txt", "g\n");
	CHECK(getenv("GITBIN"));
	snprintf(st, sizeof st, "PATH=%s;C:\\windows\\system32", getenv("GITBIN"));
	CHECK(!_putenv(st));
	CHECK(!core_edit_file(&e, "proj\\sub\\zqc.txt", 0) && !core_edit_file(&e, "proj\\a.txt", 0));
	for (const char *const *p = (const char *const[]){ "onlygit", "zqc", NULL }; *p; p++) {
		CHECK(!tools_pick(&e, PICK_SMART));
		for (const char *k = *p; *k; k++) CHECK(tools_key(&e, *k));
		for (int i = 0; i < 30; i++) loop_once(100);
		got[0] = '|';   /* rows from got + 1: each row between two bars */
		rows(got + 1, sizeof got - 1);
		const char *z = strstr(got, "|sub\\zqc.txt|");
		if (**p == 'o' ? strcmp(got, "|sub\\onlygit.txt|") : !z || strstr(z + 1, "|sub\\zqc.txt|") || strstr(got, "sub/zqc.txt")) { fprintf(stderr, "git: %s: %s\n", *p, got); CHECK(0); }
		tools_key(&e, KEY_ESC); tools_key(&e, KEY_ESC);
	}
	/* a git file opened is visited as GetFullPathNameW spells it, '\' only,
	   as the buffers' visits are: one frecency entry per file */
	CHECK(!tools_pick(&e, PICK_SMART));
	for (const char *k = "onlygit"; *k; k++) CHECK(tools_key(&e, *k));
	for (int i = 0; i < 30; i++) loop_once(100);
	CHECK(tools_key(&e, KEY_ENTER) && strstr(e.buf->path, "onlygit"));
	snprintf(st, sizeof st, "%s\\state\\homeros-data\\picker-frecency", d);
	fp = fopen(st, "rb");
	CHECK(fp);
	n = fread(got, 1, sizeof got - 1, fp);
	got[n] = 0;
	fclose(fp);
	if (!strstr(got, "\\proj\\sub\\onlygit.txt\n")) { fprintf(stderr, "git visit: %s\n", got); CHECK(0); }
	CHECK(!_putenv("PATH=C:\\windows\\system32"));
	/* :make through cmd.exe: dotnet's C:\...\file(line,col), its drive
	   letter's colon part of the path */
	snprintf(f, sizeof f, "echo %s\\sub\\zqc.txt(1,1): error CS1002: ; expected", d);
	CHECK(!tools_make(&e, f));
	for (int i = 0; i < 500 && tools_qf(&e, 1); i++) loop_once(10);
	if (!strstr(e.buf->path, "zqc.txt") || e.win->line || e.win->col || !strstr(e.msg, "(1 of 1): error CS1002")) { fprintf(stderr, "make: %s / %s\n", e.buf->path, e.msg); CHECK(0); }
	/* a quoted path reaches cmd.exe as typed (not the CRT's \"), and the
	   CR of each CR LF is not the message's */
	put("sp ace.txt", "sub\\zqd.txt(1,1): error CS3: quoted\r\n");
	CHECK(!tools_make(&e, "type \"sp ace.txt\""));
	for (int i = 0; i < 500 && tools_qf(&e, 1); i++) loop_once(10);
	if (!strstr(e.buf->path, "zqd.txt") || strcmp(strstr(e.msg, "(1 of 1)"), "(1 of 1): error CS3: quoted")) { fprintf(stderr, "make quoted: %s / %s\n", e.buf->path, e.msg); CHECK(0); }
	/* SPC m g with no ninja on PATH: a warning and CMake's own generator;
	   SPC m m on a file alone: g++.exe (gxx_win.c) found on PATH, the file
	   quoted for cmd.exe, the binary named .exe; SPC m r runs it where the
	   file is, on a pseudo-console, and its pane closes when it ends with 0 */
	_mkdir("cm");
	put("cm\\CMakeLists.txt", "project(x)\n");
	put("cm\\a.cpp", "");
	CHECK(!core_edit_file(&e, "cm\\a.cpp", 0) && !tools_cmake(&e, 'g', NULL));
	if (strcmp(tools_make_last(), "cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON") || !strstr(e.msg, "ninja not found")
	    || GetFileAttributesA("cm\\build\\.cmake\\api\\v1\\query\\codemodel-v2") == INVALID_FILE_ATTRIBUTES) { fprintf(stderr, "cmake configure: %s / %s\n", tools_make_last(), e.msg); CHECK(0); }
	for (int i = 0; i < 500 && !strstr(e.msg, "Compilation"); i++) loop_once(10);
	snprintf(st, sizeof st, "PATH=%s;C:\\windows\\system32", getenv("GITBIN"));
	CHECK(!_putenv(st));
	put("sp ace.cpp", "");
	CHECK(!core_edit_file(&e, "sp ace.cpp", 0) && !tools_cmake(&e, 'm', NULL));
	snprintf(f, sizeof f, "g++ -std=c++23 -Wall -Wextra -g \"%s\\sp ace.cpp\" -o \"%s\\state\\homeros-data/cpp/sp ace-", d, d);
	const char *mk = tools_make_last();
	if (strncmp(mk, f, strlen(f)) || strlen(mk) != strlen(f) + 13 || strcmp(mk + strlen(f) + 8, ".exe\"")) { fprintf(stderr, "cmake alone: %s\n", mk); CHECK(0); }
	for (int i = 0; i < 500 && !strstr(e.msg, "Compilation"); i++) loop_once(10);
	DeleteFileA("sub\\ran");
	put("sub\\r.cpp", "");
	CHECK(!core_edit_file(&e, "sub\\r.cpp", 0) && !tools_cmake(&e, 'r', NULL));
	for (int i = 0; i < 500 && (GetFileAttributesA("sub\\ran") == INVALID_FILE_ATTRIBUTES || tools_term()); i++) loop_once(10);
	fp = fopen("sub\\ran", "rb");
	n = fp ? fread(got, 1, sizeof got - 1, fp) : 0;
	got[n] = 0;
	if (fp) fclose(fp);
	if (strcmp(got, "1") || tools_term()) { fprintf(stderr, "cmake run: %s / %s\n", got, e.msg); CHECK(0); }
	/* SPC m d (F5) on "sp ace.cpp": built again, then its binary, quoted
	   for CreateProcess, run under the debugger to its end */
	CHECK(!core_edit_file(&e, "sp ace.cpp", 0) && !tools_cmake(&e, 'd', NULL));
	for (int i = 0; i < 3000 && !strstr(e.msg, "ended"); i++) loop_once(10);
	if (strcmp(e.msg, "debug: the program ended with code 0")) { fprintf(stderr, "cmake debug: %s\n", e.msg); CHECK(0); }
	CHECK(!_putenv("PATH=C:\\windows\\system32"));
	/* the terminal: cmd.exe (COMSPEC) answers what it is typed, and exit
	   closes it */
	CHECK(tools_key(&e, KEY_CTRL_DOT));
	for (const char *k = "echo zq%OS%\n"; *k; k++) CHECK(tools_key(&e, *k == '\n' ? KEY_ENTER : (unsigned char)*k));
	for (int i = 0; i < 100 && (rows(got, sizeof got), !strstr(got, "zqWindows_NT|")); i++) loop_once(100);
	if (!strstr(got, "zqWindows_NT|")) { fprintf(stderr, "terminal: %s\n", got); CHECK(0); }
	for (const char *k = "exit\n"; *k; k++) tools_key(&e, *k == '\n' ? KEY_ENTER : (unsigned char)*k);
	for (int i = 0; i < 100 && (rows(got, sizeof got), strstr(got, "zqWindows_NT|")); i++) loop_once(100);
	CHECK(!strstr(got, "zqWindows_NT|"));   /* its exit closed the float */
	/* the file manager: oil's "/C/..." paths, the file system's C:\...;
	   a rename, a new directory and file, a delete; Enter on a directory
	   and a file, - back with the cursor on it.  What a run before left
	   goes first */
	DeleteFileA("z.txt"); DeleteFileA("q.txt"); DeleteFileA("new.txt"); RemoveDirectoryA("nd"); RemoveDirectoryA("lnk");
	DeleteFileA("tgt\\keep"); RemoveDirectoryA("tgt"); DeleteFileA("sub\\zqw.txt"); RemoveDirectoryA("sub\\zqd");
	CHECK(!core_edit_file(&e, "a.txt", 0) && !tools_oil(&e, NULL));
	char url[3 * MAX_PATH], *s;
	snprintf(url, sizeof url, "oil:///%c%s\\", d[0], d + 2);
	for (s = url; *s; s++) if (*s == '\\') *s = '/';
	if (strcmp(e.buf->path, url)) { fprintf(stderr, "oil: %s, not %s\n", e.buf->path, url); CHECK(0); }
	const char *l = (const char *)core_line(&e, e.win->line, &n);
	CHECK(n > 5 && !memcmp(l + n - 6, " a.txt", 6));
	size_t at = core_line_start(&e, e.win->line) + n - 5;
	CHECK(!core_edit(&e, at, 1, "z", 1));                            /* a.txt -> z.txt */
	CHECK(!core_edit(&e, core_line_start(&e, 1), 0, "nd/\nnew.txt\n", 12));
	long i = ends(" b.txt");                                          /* b.txt deleted */
	CHECK(i >= 0 && !core_delete_lines(&e, (size_t)i, (size_t)i + 1));
	CHECK(!core_write(&e, e.buf, 0));
	rows(got, sizeof got);
	/* (rows() drops each row's first word: CREATE, MOVE, DELETE) */
	if (strcmp(got, "nd\\|new.txt|a.txt -> z.txt|b.txt|   [N]o|")) { fprintf(stderr, "oil float: %s\n", got); CHECK(0); }
	CHECK(tools_key(&e, 'y'));
	DWORD da = GetFileAttributesA("z.txt"), dn = GetFileAttributesA("nd"), dw = GetFileAttributesA("new.txt");
	CHECK(da != INVALID_FILE_ATTRIBUTES && GetFileAttributesA("a.txt") == INVALID_FILE_ATTRIBUTES && GetFileAttributesA("b.txt") == INVALID_FILE_ATTRIBUTES);
	CHECK(dn != INVALID_FILE_ATTRIBUTES && (dn & FILE_ATTRIBUTE_DIRECTORY) && dw != INVALID_FILE_ATTRIBUTES && !core_modified(e.buf));
	/* a rename onto a file made after the listing: both stay */
	put("q.txt", "q\n");
	CHECK((i = ends(" z.txt")) >= 0 && core_line(&e, (size_t)i, &n) && !core_edit(&e, core_line_start(&e, (size_t)i) + n - 5, 1, "q", 1));
	CHECK(!core_write(&e, e.buf, 0) && tools_key(&e, 'y'));
	CHECK(GetFileAttributesA("z.txt") != INVALID_FILE_ATTRIBUTES && (fp = fopen("q.txt", "rb")) && fgetc(fp) == 'q' && !fclose(fp) && DeleteFileA("q.txt"));
	CHECK((i = ends(" sub/")) >= 0);
	core_goto(&e, (size_t)i, 0);
	CHECK(tools_key(&e, KEY_ENTER) && strstr(e.buf->path, "/sub/"));
	CHECK((i = ends(" zqc.txt")) >= 0);
	core_goto(&e, (size_t)i, 0);
	CHECK(tools_key(&e, KEY_ENTER));
	snprintf(f, sizeof f, "%s\\sub\\zqc.txt", d);
	if (_stricmp(e.buf->full, f)) { fprintf(stderr, "oil open: %s, not %s\n", e.buf->full, f); CHECK(0); }
	CHECK(!tools_oil(&e, NULL) && strstr(e.buf->path, "/sub/"));
	l = (const char *)core_line(&e, e.win->line, &n);
	CHECK(n > 7 && !memcmp(l + n - 8, " zqc.txt", 8));
	/* a directory, then a file, made outside show when the loop reads
	   the watch (watch_for_changes): a directory's name is a change of
	   its own to FindFirstChangeNotificationW */
	CHECK(!_mkdir("sub\\zqd"));
	for (int k = 0; k < 50 && ends(" zqd/") < 0; k++) loop_once(100);
	CHECK(ends(" zqd/") >= 0);
	put("sub\\zqw.txt", "w\n");
	for (int k = 0; k < 50 && ends(" zqw.txt") < 0; k++) loop_once(100);
	CHECK(ends(" zqw.txt") >= 0);
	/* deletes as libuv's: a link to a directory goes, not what is in it;
	   a read-only file goes too */
	_mkdir("tgt");
	put("tgt\\keep", "k\n");
	put("ro.txt", "r\n");
	CHECK(SetFileAttributesA("ro.txt", FILE_ATTRIBUTE_READONLY) && CreateSymbolicLinkA("lnk", "tgt", SYMBOLIC_LINK_FLAG_DIRECTORY | 2));
	CHECK(!tools_oil(&e, d) && !strcmp(e.buf->path, url));
	CHECK((i = ends(" ro.txt")) >= 0 && !core_delete_lines(&e, (size_t)i, (size_t)i + 1));
	for (i = 0; i < (long)core_lines(&e) && !strstr((const char *)core_line(&e, (size_t)i, &n), " lnk/ -> "); i++) {}
	CHECK(i < (long)core_lines(&e) && !core_delete_lines(&e, (size_t)i, (size_t)i + 1) && !core_write(&e, e.buf, 0) && tools_key(&e, 'y'));
	if (GetFileAttributesA("lnk") != INVALID_FILE_ATTRIBUTES || GetFileAttributesA("ro.txt") != INVALID_FILE_ATTRIBUTES || GetFileAttributesA("tgt\\keep") == INVALID_FILE_ATTRIBUTES) {
		fprintf(stderr, "oil delete: %s\n", e.msg);
		CHECK(0);
	}
	/* a running program cannot go (its image is mapped): Windows'
	   access denied, named as libuv names it */
	char x[MAX_PATH], *b;
	CHECK(GetModuleFileNameA(NULL, x, sizeof x) && (b = strrchr(x, '\\')));
	*b = 0;
	CHECK(!tools_oil(&e, x) && (i = ends(b + 1)) >= 0);
	CHECK(!core_delete_lines(&e, (size_t)i, (size_t)i + 1) && !core_write(&e, e.buf, 0) && tools_key(&e, 'y'));
	if (strncmp(e.msg, "EPERM", 5)) { fprintf(stderr, "oil delete of a running program: %s\n", e.msg); CHECK(0); }
	/* a drive's root: /C/ is C:\ */
	CHECK(!tools_oil(&e, "C:\\") && !strcmp(e.buf->path, "oil:///C/") && ends("indows/") >= 0);
	grid_free(&g);
	core_free(&e);
	printf("test_tools_win: recent files relative to C:\\..., listed once, frecency written and read; no find.exe, our walk; a git project's names in \\ once; :make's C:\\ errors, quoted paths; SPC m g, m, r, d for cmd.exe; the terminal runs cmd.exe; the file manager on C:\\ paths, following outside changes\n");
	return 0;
}
#else
#include <stdio.h>
int main(void) { puts("test_tools_win: Windows only (src/tools/check.sh runs it under Wine)"); return 0; }
#endif
