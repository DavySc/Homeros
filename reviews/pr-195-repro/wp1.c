/* Review probe for PR 195 under Wine: :e and the file manager on C:\ paths. */
#include <windows.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "tools.h"
static Editor e;
static Grid g;
static void put(const char *f, const char *s) { FILE *fp = fopen(f, "wb"); if (fp) { fputs(s, fp); fclose(fp); } }
static const char *slurp(const char *p) { static char b[256]; FILE *f = fopen(p, "rb"); size_t n = f ? fread(b, 1, 255, f) : 0; b[n] = 0; if (f) fclose(f); for (char *c = b; *c; c++) if (*c == '\n' || *c == '\r') *c = '$'; return f ? b : "(absent)"; }
static int ex(const char *p) { return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
static void type(const char *k) { for (; *k; k++) keys_input(&e, (unsigned char)*k, 0), tools_moved(&e); }
static const char *line(size_t l) { static char s[512]; size_t n; const unsigned char *p = core_line(&e, l, &n); snprintf(s, sizeof s, "%.*s", (int)n, (const char *)p); return s; }
static long find(const char *name) { for (size_t l = 0; l < core_lines(&e); l++) { const char *s = line(l), *p = strstr(s, name); if (p && p > s && p[-1] == ' ' && !p[strlen(name)]) return (long)l; } return -1; }
static int at(const char *name) { long l = find(name); if (l < 0) { printf("   (no line %s)\n", name); return 0; } core_goto(&e, (size_t)l, 0); tools_moved(&e); return 1; }
static void P(const char *what) { printf("== %s\n   path=%s line=%u lines=%u mod=%d msg=[%s]\n", what, e.buf->path ? e.buf->path : "(none)", (unsigned)e.win->line, (unsigned)core_lines(&e), core_modified(e.buf), e.msg); }
static void dump(void) { for (size_t l = 0; l < core_lines(&e) && l < 30; l++) printf("   |%s|\n", line(l)); }
static void fl(void)
{
	core_draw(&e, NULL, &g); tools_draw(&e, &g);
	for (int r = 0; r < g.rows; r++) {
		char s[1024]; size_t k = 0;
		for (int c = 0; c < g.cols && k + 8 < sizeof s; c++) { Cell *x = &g.c[r * g.cols + c]; memcpy(s + k, x->ch, x->len); k += x->len; }
		s[k] = 0;
		char *a = strstr(s, "\xe2\x94\x82"), *z = a ? strstr(a + 3, "\xe2\x94\x82") : NULL;
		if (z) { *z = 0; printf("   float: %s\n", a + 3); }
	}
}
static void names(const char *pat) { WIN32_FIND_DATAA f; HANDLE h = FindFirstFileA(pat, &f); printf("   on disk:"); if (h != INVALID_HANDLE_VALUE) { do printf(" %s%s", f.cFileName, f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? "\\" : ""); while (FindNextFileA(h, &f)); FindClose(h); } printf("\n"); }

int main(void)
{
	char d[MAX_PATH], k[3 * MAX_PATH];
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(GetTempPathA(sizeof d, d));
	strcat(d, "homeros-rv195");
	system("rmdir /s /q %TEMP%\\homeros-rv195 >nul 2>&1");
	_mkdir(d);
	CHECK(!_chdir(d) && _getcwd(d, sizeof d));
	_mkdir("sub"); _mkdir("gone"); _mkdir("keepdir"); _mkdir("state");
	put("a.txt", "a\n"); put("b.txt", "bee\n"); put("ro.txt", "readonly\n"); put("sub\\zqc.txt", "c\n"); put("gone\\x.txt", "x\n"); put("gone\\y.txt", "y\n"); put("keepdir\\precious.txt", "precious\n");
	SetFileAttributesA("ro.txt", FILE_ATTRIBUTE_READONLY);
	snprintf(k, sizeof k, "XDG_STATE_HOME=%s\\state", d); _putenv(k);
	snprintf(k, sizeof k, "LOCALAPPDATA=%s\\state", d); _putenv(k);
	CHECK(!grid_resize(&g, 30, 100));
	CHECK(!core_open(&e, "a.txt"));
	printf("cwd %s\n", d);

	/* :e on Windows paths, then :w */
	snprintf(k, sizeof k, ":e %s\\new1.sql\riselect 1\x1b:w\r", d); type(k); P(":e C:\\...\\new1.sql, :w"); printf("   new1.sql: %s  a.txt: %s\n", slurp("new1.sql"), slurp("a.txt"));
	type(":e sub\\new2.sql\riselect 2\x1b:w\r"); P(":e sub\\new2.sql, :w"); printf("   sub\\new2.sql: %s\n", slurp("sub\\new2.sql"));
	type(":e sub/new3.sql\riselect 3\x1b:w\r"); P(":e sub/new3.sql, :w"); printf("   sub\\new3.sql: %s\n", slurp("sub\\new3.sql"));
	type(":e a.txt\rixx\x1b:e b.txt\r"); P(":e b.txt from changed a.txt");
	type(":e a.txt\r"); P("back to a.txt"); printf("   line0=%s\n", line(0));
	type(":e!\r"); P(":e! on changed a.txt"); printf("   line0=%s  disk: %s\n", line(0), slurp("a.txt"));

	/* the file manager */
	type(" e"); P("SPC e"); dump();
	if (at("ro.txt")) { type("dd:w\r"); fl(); type("y"); P("delete a read-only file"); printf("   ro.txt exists %d\n", ex("ro.txt")); if (core_modified(e.buf)) type("u"); }
	type("\x0c"); if (strstr(e.msg, "") && core_modified(e.buf)) type("y");
	if (at("a.txt")) { type("cwA\x1b:w\r"); fl(); type("y"); P("rename a.txt to A.txt (case only)"); names("?.txt"); }
	if (core_modified(e.buf)) { type("\x0cy"); }
	type("Gowhat?.txt\x1bostar*\x1b:w\r"); fl(); type("y"); P("create what?.txt and star*"); names("*"); if (core_modified(e.buf)) type("\x0cy");
	if (at("gone/")) { type("dd:w\r"); fl(); type("y"); P("delete a directory with files"); printf("   gone exists %d\n", ex("gone")); }
	put("late.txt", "late contents\n");
	if (at("b.txt")) { type("cwlate\x1b:w\r"); fl(); type("y"); P("rename b.txt onto late.txt made after the listing"); printf("   late.txt: %s  b.txt: %s\n", slurp("late.txt"), slurp("b.txt")); if (core_modified(e.buf)) type("\x0cy"); }
	/* a link to a directory */
	BOOL ln = CreateSymbolicLinkA("lnk", "keepdir", 1 | 2);
	printf("symlink made: %d (err %lu)\n", ln, ln ? 0 : GetLastError());
	if (!ln) { system("mklink /J lnk keepdir >nul 2>&1"); printf("junction made: %d\n", ex("lnk")); }
	if (ex("lnk")) {
		type("\x0c"); P("listed with lnk"); dump();
		if (at("lnk/") || at("lnk")) { type("dd:w\r"); fl(); type("y"); P("delete the link"); printf("   lnk exists %d  keepdir\\precious.txt: %s\n", ex("lnk"), slurp("keepdir\\precious.txt")); }
		else { for (size_t l = 0; l < core_lines(&e); l++) if (strstr(line(l), " lnk")) { core_goto(&e, l, 0); type("dd:w\r"); fl(); type("y"); P("delete the link (line found by prefix)"); printf("   lnk exists %d  keepdir\\precious.txt: %s\n", ex("lnk"), slurp("keepdir\\precious.txt")); break; } }
		if (core_modified(e.buf)) type("\x0cy");
		/* a directory that holds the link */
		_mkdir("holder"); CreateSymbolicLinkA("holder\\in", "..\\keepdir", 1 | 2); if (!ex("holder\\in")) system("mklink /J holder\\in keepdir >nul 2>&1");
		type("\x0c"); if (at("holder/")) { type("dd:w\r"); fl(); type("y"); P("delete a directory holding a link"); printf("   holder exists %d  keepdir\\precious.txt: %s\n", ex("holder"), slurp("keepdir\\precious.txt")); }
		if (core_modified(e.buf)) type("\x0cy");
	}
	/* up to the drive root and past it */
	for (int i = 0; i < 12; i++) { type("-"); printf("   - : %s lines=%u msg=[%s]\n", e.buf->path, (unsigned)core_lines(&e), e.msg); if (strlen(e.buf->path) <= 10) { if (i > 20) break; i += 8; } }
	dump();
	type("\r"); P("Enter on line 0 at the top");
	printf("wp1: done\n");
	return 0;
}
