/* review of PR 206, Windows (run under Wine): file_watch has 64 directory
   handles, and each directory the file manager has shown keeps one while
   its buffer lives.  After 64 directories a file opened in another one
   gets no watch, so an outside change to it is not warned (W11). */
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "tools.h"
static Editor e;
static void put(const char *f, const char *s) { FILE *o = fopen(f, "wb"); CHECK(o && fputs(s, o) >= 0 && !fclose(o)); }
int main(void)
{
	char d[MAX_PATH], p[2 * MAX_PATH], st[3 * MAX_PATH];
	CHECK(GetTempPathA(sizeof d, d));
	strcat(d, "homeros-rv206");
	_mkdir(d);
	CHECK(!_chdir(d) && _getcwd(d, sizeof d));
	_mkdir("state");
	snprintf(st, sizeof st, "XDG_STATE_HOME=%s\\state", d); CHECK(!_putenv(st));
	snprintf(st, sizeof st, "LOCALAPPDATA=%s\\state", d); CHECK(!_putenv(st));
	put("a.txt", "a\n");
	CHECK(!core_open(&e, "a.txt"));
	int n = 0, first = -1;
	for (int i = 0; i < 70; i++) {
		snprintf(p, sizeof p, "%s\\dir%02d", d, i);
		_mkdir(p);
		CHECK(!tools_oil(&e, p));
		if (e.buf->watch >= 0) n++; else if (first < 0) first = i;
	}
	printf("70 directories shown: %d watched, the first without a watch is number %d\n", n, first + 1);
	_mkdir("last"); put("last\\f.txt", "x\n");
	CHECK(!core_edit_file(&e, "last\\f.txt", 0));
	printf("a file opened after them: watch %s\n", e.buf->watch >= 0 ? "set" : "NONE");
	put("last\\f.txt", "changed outside, longer\n");
	for (int k = 0; k < 10; k++) loop_once(100);
	printf("its outside change is %s\n", e.buf->changed ? "seen" : "NOT seen");
	/* the same on main's order: the file first, then the directories */
	core_free(&e);
	printf("rv_win64: done\n");
	return 0;
}
#else
int main(void) { return 0; }
#endif
