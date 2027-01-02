/* review of PR 402: acts on the editor's windows (class "homeros") from outside.
   ender title        prints each window's title
   ender end [L]      the Restart Manager's messages: WM_QUERYENDSESSION, WM_ENDSESSION(TRUE), WM_CLOSE, lParam L (default 1 = ENDSESSION_CLOSEAPP); waits 15 s for the process
   ender close        WM_CLOSE alone
   ender keys TEXT    WM_CHAR for each byte of TEXT (\e = Esc, \r = Enter) */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static HWND all[16]; static int n;
static BOOL CALLBACK each(HWND h, LPARAM l) { WCHAR c[64]; (void)l; GetClassNameW(h, c, 64); if (!wcscmp(c, L"homeros") && n < 16) all[n++] = h; return TRUE; }
int main(int argc, char **argv)
{
	EnumWindows(each, 0);
	if (!n) { puts("no window"); return 2; }
	if (argc < 2 || !strcmp(argv[1], "title")) {
		for (int i = 0; i < n; i++) { WCHAR t[512]; char u[1024]; GetWindowTextW(all[i], t, 512); WideCharToMultiByte(CP_UTF8, 0, t, -1, u, 1024, NULL, NULL); printf("title: %s\n", u); }
		return 0;
	}
	DWORD pid; GetWindowThreadProcessId(all[0], &pid);
	HANDLE p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!strcmp(argv[1], "fit")) {
		RECT r; GetWindowRect(all[0], &r); printf("was %ld,%ld %ldx%ld zoomed %d\n", r.left, r.top, r.right - r.left, r.bottom - r.top, IsZoomed(all[0]));
		ShowWindow(all[0], SW_RESTORE); SetWindowPos(all[0], NULL, 0, 0, 1180, 700, SWP_NOZORDER);
		return 0;
	}
	if (!strcmp(argv[1], "keys")) {
		for (char *s = argv[2]; *s; s++) {
			int c = *s;
			if (c == '\\' && s[1]) { s++; c = *s == 'e' ? 27 : *s == 'r' ? 13 : *s; }
			PostMessageW(all[0], WM_CHAR, c, 0); Sleep(60);
		}
		return 0;
	}
	if (!strcmp(argv[1], "end")) {
		LPARAM l = argc > 2 ? atoi(argv[2]) : ENDSESSION_CLOSEAPP;
		DWORD_PTR r = 0; int ok = 1;
		for (int i = 0; i < n; i++) { SendMessageTimeoutW(all[i], WM_QUERYENDSESSION, 0, l, SMTO_ABORTIFHUNG, 5000, &r); printf("query: %d\n", (int)r); ok &= r != 0; }
		for (int i = 0; i < n; i++) SendMessageTimeoutW(all[i], WM_ENDSESSION, ok, l, SMTO_ABORTIFHUNG, 5000, &r);
		Sleep(200);
		for (int i = 0; i < n; i++) PostMessageW(all[i], WM_CLOSE, 0, 0);
	} else PostMessageW(all[0], WM_CLOSE, 0, 0);
	DWORD w = WaitForSingleObject(p, 15000), code = 0;
	GetExitCodeProcess(p, &code);
	if (w == WAIT_OBJECT_0) printf("exited: %lu\n", code); else puts("still running after 15 s");
	return 0;
}
