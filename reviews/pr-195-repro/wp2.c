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
	snprintf(d + strlen(d), 40, "homeros-rv195-%lu", GetTickCount());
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


	snprintf(k, sizeof k, ":e %s\\new1.sql\riselect 1\x1b:w\r", d); type(k); P(":e C:\\...\\new1.sql, :w"); printf("   new1.sql: %s\n", slurp("new1.sql")); printf("   a.txt: %s\n", slurp("a.txt"));
	type(":e sub/new3.sql\riselect 3\x1b:w\r"); P(":e sub/new3.sql, :w"); printf("   full=%s\n", e.buf->full);
	type(" e"); P("SPC e from sub/new3.sql"); printf("   cursor line: %s\n", line(e.win->line));
	type("_"); P("_ (cwd)");
	put("late.txt", "late contents\n");
	if (at("b.txt")) { type("cwlate\x1b:w\r"); fl(); type("y"); P("rename b.txt onto late.txt made after the listing"); printf("   late.txt: %s\n", slurp("late.txt")); printf("   b.txt: %s\n", slurp("b.txt")); if (core_modified(e.buf)) type("\x0cy"); }
	if (at("a.txt")) { type("yyp$i2\x1b:w\r"); fl(); type("y"); P("copy a.txt to a2.txt"); printf("   a2.txt: %s\n", slurp("a2.txt")); }
	if (at("keepdir/")) { type("yypAcopy\x1b:w\r"); fl(); type("y"); P("copy keepdir/ to keepdir/copy?"); names("*"); }
	if (core_modified(e.buf)) type("\x0cy");
	if (at("a.txt")) { type("dd"); at("sub/"); type("\rp:w\r"); fl(); type("y"); P("move a.txt into sub/"); printf("   sub\\a.txt: %s\n", slurp("sub\\a.txt")); printf("   a.txt: %s\n", slurp("a.txt")); }
	snprintf(k, sizeof k, "%c:\\", d[0]);
	CHECK(!tools_oil(&e, k)); P("tools_oil(C:\\)"); dump();
	type("gg"); type("-"); P("- at the drive's root"); dump();
	type("-"); P("- again");
	CHECK(!tools_oil(&e, k)); type("gg\r"); P("Enter on ../ at the drive's root"); dump();
	type("q"); P("q");
	printf("wp2: done\n");
	return 0;
}
