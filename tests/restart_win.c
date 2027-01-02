/* requirements (design/FEATURES.md): F1.15 */
/* An update of Windows ends the editor and starts it again (DESIGN.md,
   Sessions): the Restart Manager, as an installer uses it, ends a program with
   the backend's window open, which the backend says as input gone for good
   (main.c then leaves the session marked), and starts it again without the
   arguments it had.  Windows only does so for a program that ran 60 s, so this
   takes 65.
   This program is the installer; it runs itself with "editor" as the one to
   end, and Windows then starts it with nothing, which the file beside it tells
   from the first start.
   Only the windows job runs it (check.yml): Wine's Restart Manager does
   nothing, so there it says so and fails. */
#include <windows.h>
#include <restartmanager.h>
#include <string.h>
#include "check.h"
#include "backend.h"
#include "keys.h"

static char mark[MAX_PATH + 8];   /* what the editor said last */

static void say(const char *s)
{
	FILE *f = fopen(mark, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}

/* s was said, within ms */
static int said(const char *s, int ms)
{
	char b[16];
	for (; ms > 0; ms -= 100, Sleep(100)) {
		FILE *f = fopen(mark, "r");
		size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
		b[n] = 0;
		if (f) fclose(f);
		if (!strcmp(b, s)) return 1;
	}
	return 0;
}

static int editor(void)
{
	int k[64], from[64], n;
	CHECK(!backend_win.open() && !backend_win.win_open(1));
	say("open");
	while ((n = backend_win.input(k, from, 64)) >= 0) {
		for (int i = 0; i < n; i++) CHECK(k[i] != KEY_CLOSE);
		WaitMessage();
	}
	say("ended");
	backend_win.close();
	return 0;
}

int main(int argc, char **argv)
{
	char self[MAX_PATH], line[MAX_PATH + 16];
	WCHAR key[CCH_RM_SESSION_KEY + 1] = { 0 };
	STARTUPINFOA si = { .cb = sizeof si };
	PROCESS_INFORMATION pi;
	RM_UNIQUE_PROCESS p;
	FILETIME t;
	DWORD s;
	(void)argv;
	CHECK(GetModuleFileNameA(NULL, self, sizeof self) < sizeof self);
	snprintf(mark, sizeof mark, "%s.said", self);
	if (argc > 1) return editor();
	if (said("ended", 1)) { say("again"); return 0; }
	if (GetProcAddress(GetModuleHandleA("ntdll"), "wine_get_version")) {
		puts("skipped: Wine's Restart Manager does nothing");
		return 1;
	}
	remove(mark);
	snprintf(line, sizeof line, "\"%s\" editor", self);
	CHECK(CreateProcessA(NULL, line, NULL, NULL, FALSE, DETACHED_PROCESS, NULL, NULL, &si, &pi));
	CHECK(said("open", 20000));
	Sleep(65000);
	p.dwProcessId = pi.dwProcessId;
	CHECK(GetProcessTimes(pi.hProcess, &p.ProcessStartTime, &t, &t, &t));
	CHECK(!RmStartSession(&s, 0, key) && !RmRegisterResources(s, 0, NULL, 1, &p, 0, NULL));
	CHECK(!RmShutdown(s, 0, NULL));
	CHECK(WaitForSingleObject(pi.hProcess, 10000) == WAIT_OBJECT_0 && said("ended", 1000));
	CHECK(!RmRestart(s, 0, NULL) && said("again", 30000));
	RmEndSession(s);
	remove(mark);
	puts("restart_win: ended by the Restart Manager as no close, and started again without its argument");
	return 0;
}
