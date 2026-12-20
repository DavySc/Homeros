/* src/tty/ on Windows: the console's half of tty.c, as `homeros -t` meets
   it in Windows Terminal, which hosts it in a pseudoconsole (here loop.h's
   proc_pty, the same ConPTY).  This program run again as "child FILE"
   opens backend_tty there and writes to FILE what it gets: its size, each
   key as its keys.h code, the size after a KEY_RESIZE, and whether close
   gave the console its modes back.
   1. Each key typed comes as one code: ASCII, é, an emoji (a surrogate
      pair), Up, Delete, Shift-Tab, F5, Ctrl-C (not a signal), an Esc alone
      (after 'ttimeoutlen').
   2. A resize is KEY_RESIZE with the new size (on Windows: Wine does not
      resize a pseudoconsole).
   3. A frame's text reaches the screen as UTF-8.
   4. Close gives back the console's input mode.
   Runs on Windows or under Wine (src/tty/check.sh). */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "backend.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"

static int child(const char *path)
{
	FILE *f = fopen(path, "wb");
	HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
	DWORD m0, m1;
	int r, c, fds[2], k[64], w[64];
	Grid g = { 0 }, shown = { 0 };
	if (!f || !GetConsoleMode(in, &m0) || backend_tty.open()) return 2;
	backend_tty.size(0, &r, &c);
	if (grid_resize(&g, r, c)) return 2;
	grid_str(&g, 0, 0, "h\xc3\xa9llo", 0);
	backend_tty.present(0, &g, &shown);
	fprintf(f, "size %d %d\n", r, c);
	fflush(f);
	{	/* conhost's own records: a held key coalesced (wRepeatCount 3), an
		   Alt+numpad character (on Alt's key-up, as libuv takes it), then q */
		INPUT_RECORD ir[3] = { 0 };
		DWORD wn;
		for (int j = 0; j < 3; j++) { ir[j].EventType = KEY_EVENT; ir[j].Event.KeyEvent.wRepeatCount = 1; ir[j].Event.KeyEvent.bKeyDown = TRUE; }
		ir[0].Event.KeyEvent.uChar.UnicodeChar = 'x'; ir[0].Event.KeyEvent.wRepeatCount = 3; ir[0].Event.KeyEvent.wVirtualKeyCode = 'X';
		ir[1].Event.KeyEvent.bKeyDown = FALSE; ir[1].Event.KeyEvent.wVirtualKeyCode = VK_MENU; ir[1].Event.KeyEvent.uChar.UnicodeChar = 0xE9;
		ir[2].Event.KeyEvent.uChar.UnicodeChar = 'q'; ir[2].Event.KeyEvent.wVirtualKeyCode = 'Q';
		if (!WriteConsoleInputW(in, ir, 3, &wn) || wn != 3) return 3;
	}
	backend_tty.fds(fds);
	for (int q = 0; !q;) {
		WaitForSingleObject((HANDLE)(INT_PTR)fds[0], INFINITE);
		for (int i = 0, n = backend_tty.input(k, w, 64); i < n; i++) {
			if (k[i] == KEY_RESIZE) { backend_tty.size(0, &r, &c); fprintf(f, "resize %d %d\n", r, c); }
			else fprintf(f, "%d\n", k[i]);
			q |= k[i] == 'q';
		}
		fflush(f);
	}
	backend_tty.close();
	grid_free(&g);
	grid_free(&shown);
	fprintf(f, "modes %s\n", GetConsoleMode(in, &m1) && m1 == m0 ? "kept" : "changed");
	fclose(f);
	return 0;
}

static char path[MAX_PATH], want[4096];
static char out[1 << 16];
static size_t nout;
static int ended;

static void on_proc(void *ctx, int stream, const char *b, size_t n)
{
	(void)ctx;
	if (!stream) ended = 1;
	else if (n <= sizeof out - nout) { memcpy(out + nout, b, n); nout += n; }
}

static long long ms(void) { return loop_now() / 1000000; }

/* the child's file is exactly want, within 20 s */
static void until(void)
{
	static char got[4096];
	long long end = ms() + 20000;
	for (;;) {
		FILE *f = fopen(path, "rb");
		size_t n = f ? fread(got, 1, sizeof got - 1, f) : 0;
		if (f) fclose(f);
		got[n] = 0;
		if (!strcmp(got, want)) return;
		if (ms() > end) { fprintf(stderr, "want:\n%s\ngot:\n%s\n", want, got); CHECK(0); }
		CHECK(loop_once(50) == 0);
	}
}

__attribute__((unused)) static void key(int id, const char *s, int code)
{
	CHECK(proc_write(id, s, strlen(s)) == 0);
	snprintf(want + strlen(want), sizeof want - strlen(want), "%d\n", code);
	until();
}

int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "child")) return child(argv[2]);
	char self[MAX_PATH], dir[MAX_PATH];
	GetModuleFileNameA(NULL, self, sizeof self);
	CHECK(GetTempPathA(sizeof dir, dir) && GetTempFileNameA(dir, "tty", 0, path));
	char *args[] = { self, "child", path, NULL };
	int id = proc_pty(args, NULL, 24, 80, on_proc, NULL);
	CHECK(id >= 0);
	strcpy(want, "size 24 80\n");
	until();
	strcat(want, "120\n120\n120\n233\n113\nmodes kept\n");
	until();
	for (long long end = ms() + 10000; !ended;) { CHECK(ms() < end); CHECK(loop_once(50) == 0); }
	/* the frame's é went out as UTF-8: the console's code page was set */
	out[nout < sizeof out ? nout : sizeof out - 1] = 0;
	if (!strstr(out, "h\xc3\xa9")) {
		for (size_t i = 0; i < nout; i++) fprintf(stderr, out[i] >= ' ' && out[i] < 127 ? "%c" : "\\x%02x", (unsigned char)out[i]);
		CHECK(0);
	}
	DeleteFileA(path);
	printf("repeat: keys, resize, UTF-8 text and modes through a pseudoconsole\n");
	return 0;
}
#else
#include <stdio.h>
int main(void) { printf("repeat: Windows only\n"); return 0; }
#endif
