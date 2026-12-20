/* What the console gives a program in tty.c's input mode (VT input, window
   input) when a pseudoconsole is written UTF-8: each input record's type,
   key-down, virtual key, repeat count, control keys and UTF-16 unit, as the
   child reads them raw.  The parent writes "a", an emoji, "é", Esc, "q". */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "check.h"
#include "loop.h"

static int child(const char *path)
{
	FILE *f = fopen(path, "wb");
	HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
	if (!f || !SetConsoleMode(in, ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_WINDOW_INPUT)) return 2;
	fprintf(f, "ready\n");
	fflush(f);
	for (int q = 0; !q;) {
		INPUT_RECORD r[64];
		DWORD n;
		if (!ReadConsoleInputW(in, r, 64, &n)) return 3;
		for (DWORD i = 0; i < n; i++) {
			if (r[i].EventType != KEY_EVENT) { fprintf(f, "type %u\n", r[i].EventType); continue; }
			KEY_EVENT_RECORD *k = &r[i].Event.KeyEvent;
			fprintf(f, "key %s vk %u rep %u ctl %lx u %04x\n", k->bKeyDown ? "down" : "up", k->wVirtualKeyCode, k->wRepeatCount, (unsigned long)k->dwControlKeyState, k->uChar.UnicodeChar);
			q |= k->uChar.UnicodeChar == 'q';
		}
		fflush(f);
	}
	fclose(f);
	return 0;
}

static void on_proc(void *ctx, int stream, const char *b, size_t n) { (void)ctx; (void)stream; (void)b; (void)n; }

int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "child")) return child(argv[2]);
	char self[MAX_PATH], dir[MAX_PATH], path[MAX_PATH];
	GetModuleFileNameA(NULL, self, sizeof self);
	CHECK(GetTempPathA(sizeof dir, dir) && GetTempFileNameA(dir, "dmp", 0, path));
	char *args[] = { self, "child", path, NULL };
	int id = proc_pty(args, NULL, 24, 80, on_proc, NULL);
	CHECK(id >= 0);
	const char *keys[] = { "a", "\xf0\x9f\x98\x80", "\xc3\xa9", "\x1b", "q" };
	long long end = loop_now() / 1000000 + 3000;
	while (loop_now() / 1000000 < end) CHECK(loop_once(50) == 0);
	for (int i = 0; i < 5; i++) {
		CHECK(proc_write(id, keys[i], strlen(keys[i])) == 0);
		for (end = loop_now() / 1000000 + 700; loop_now() / 1000000 < end;) CHECK(loop_once(50) == 0);
	}
	for (end = loop_now() / 1000000 + 2000; loop_now() / 1000000 < end;) CHECK(loop_once(50) == 0);
	FILE *f = fopen(path, "rb");
	char b[8192];
	size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
	b[n] = 0;
	printf("%s", b);
	return 0;
}
