/* PR 220 review probe for Windows (under Wine): p220w.exe [utf8]
   The picker's Save, Use and Edit with no connections file, in %TEMP%.
   (the utf8 argument, a folder with a non-ASCII name, does not work yet:
   swprintf fails on it; not used in the review) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <direct.h>
#include <windows.h>
#include "core.h"
#include "keys.h"
#include "sql.h"
#include "text.h"
#include "tools.h"

static Editor e;
static void put(const char *path, const char *s) { FILE *f = fopen(path, "wb"); if (!f) { perror(path); exit(2); } fputs(s, f), fclose(f); }
static void cat(const wchar_t *path)
{
	unsigned char b[4096];
	FILE *f = _wfopen(path, L"rb");
	if (!f) { printf("  no file\n"); return; }
	size_t n = fread(b, 1, sizeof b - 1, f);
	fclose(f);
	printf("--- the file, %u bytes: ", (unsigned)n);
	for (size_t i = 0; i < n; i++) b[i] == '\r' ? printf("\\r") : b[i] == '\n' ? printf("\\n\n") : putchar(b[i]);
	printf("---\n");
}
static void buf(void)
{
	char b[4096];
	size_t n = text_read(e.buf->text, 0, b, text_len(e.buf->text) < sizeof b - 1 ? text_len(e.buf->text) : sizeof b - 1);
	b[n] = 0;
	printf("--- buffer %s (modified %d, cursor line %u)\n%s---\n", e.buf->path ? e.buf->path : "(none)", core_modified(e.buf), (unsigned)e.win->line, b);
}
static const char *item(const char *pre)
{
	static char t[4096];
	const char *n;
	*t = 0;
	for (int i = 0; (n = sql_pick(&e, i)); i++) { printf("  item %d: %s\n", i, n); if (!strncmp(n, pre, strlen(pre))) snprintf(t, sizeof t, "%s", n); }
	return t;
}
#define RUN(x) do { e.msg[0] = 0; int r_ = (x); printf("%s = %d   msg: %s\n", #x, r_, e.msg); } while (0)

int main(int argc, char **argv)
{
	wchar_t dir[600], w[700];
	char d8[1800], f[4096];
	int utf8 = argc > 1 && !strcmp(argv[1], "utf8");
	swprintf(dir, 600, L"%ls\\p220w%ls%u", _wgetenv(L"TEMP"), utf8 ? L"-caf\u00e9-" : L"", (unsigned)GetCurrentProcessId());
	if (_wmkdir(dir) || _wchdir(dir) || _mkdir("ms")) { perror("p220w: its folder (remove the last run's)"); return 2; }
	WideCharToMultiByte(CP_UTF8, 0, dir, -1, d8, sizeof d8, NULL, NULL);
	_wputenv_s(L"XDG_CONFIG_HOME", dir), _wputenv_s(L"XDG_STATE_HOME", dir), _wputenv_s(L"XDG_DATA_HOME", dir), _wputenv_s(L"USERPROFILE", dir);
	swprintf(w, 700, L"%ls\\homeros\\sql", dir);
	put("ms/a.sql", "select 1\n"), put("ms/b.sql", "select 2\n");
	if (core_open(&e, "ms/a.sql")) { printf("core_open: %s\n", e.msg); return 2; }
	printf("config folder: %s\n", d8);
	RUN(sql_connect(&e, "localhost trust"));
	item("");
	RUN(sql_connect(&e, "Save localhost as a connection"));
	buf();
	RUN(core_write(&e, e.buf, 0));
	cat(w);
	RUN(core_edit_file(&e, "ms/a.sql", 0));
	snprintf(f, sizeof f, "%s", item("Use "));
	RUN(sql_connect(&e, f));
	buf();
	RUN(core_write(&e, e.buf, 0));
	cat(w);
	RUN(core_edit_file(&e, "ms/b.sql", 0));
	const char *s = sql_status(&e, e.buf);
	printf("b.sql's connection (same folder): %s   want: localhost\n", s ? s : "(none)");
	item("");
	printf("p220w: done\n");
	return 0;
}
