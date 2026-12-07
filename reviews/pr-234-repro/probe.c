/* Review of PR 234: the new keys with the real engine thread under Wine (built and run by probe.sh, as
   src/debug/check/editor.c is).  Prints what happens; judges nothing.
   1. Run To Cursor to a line already passed: the program ends.  The next :Debug, with no breakpoint set.
   2. A template's line, which has code in two functions: Set Next Statement in each. */
#include <stdio.h>
#include <string.h>
#include "core.h"
#include "debug.h"
#include "keys.h"
#include "loop.h"

static Editor e;
static void until(const char *want) { for (int i = 0; i < 600 && !strstr(e.msg, want); i++) loop_once(50); }
static void press(int key, size_t l)
{
	core_goto(&e, l, 0);
	e.msg[0] = 'x', e.msg[1] = 0;
	debug_key(&e, key);
	for (int k = 0; k < 600 && e.msg[0] == 'x'; k++) loop_once(50);
	printf("  key %d on line %zu: message \"%s\", cursor on line %zu, stopped sign there %d\n", key, l + 1, e.msg, e.win->line + 1, debug_sign(e.buf, e.win->line));
}
static void end(void) { for (int i = 0; i < 600 && debug_key(&e, KEY_F10); i++) loop_once(50); }

int main(void)
{
	if (core_open(&e, "Tour.c")) return 2;
	printf("1. a breakpoint on line 12, :Debug, the breakpoint taken away, Ctrl+F10 on line 11 (passed)\n");
	core_goto(&e, 11, 0);
	debug_key(&e, KEY_F9);
	debug_start(&e, ".\\tour.exe");
	until("debug: breakpoint");
	debug_key(&e, KEY_F9);
	press(KEY_C_F10, 10);
	until("ended with code");
	end();
	printf("  :Debug again, no breakpoint set, nothing pressed:\n");
	debug_start(&e, ".\\tour.exe");
	e.msg[0] = 'x', e.msg[1] = 0;
	for (int k = 0; k < 600 && e.msg[0] == 'x'; k++) loop_once(50);
	for (int k = 0; k < 40; k++) loop_once(50);
	printf("  message \"%s\", cursor on line %zu, stopped sign on line 11: %d, a session is open: %d\n", e.msg, e.win->line + 1, debug_sign(e.buf, 10), debug_key(&e, KEY_S_F5));
	end();

	printf("2. Tmpl.cpp: a breakpoint on line 3, in twice<T>\n");
	if (core_edit_file(&e, "Tmpl.cpp", 0)) return 2;
	core_goto(&e, 2, 0);
	debug_key(&e, KEY_F9);
	debug_start(&e, ".\\tmpl.exe");
	until("debug: breakpoint");
	printf("  first stop (twice<int>), line %zu; Ctrl+Shift+F10 on line 4:\n", e.win->line + 1);
	press(KEY_CS_F10, 3);
	e.msg[0] = 0;
	debug_key(&e, KEY_F5);
	until("debug: breakpoint");
	printf("  second stop (twice<long long>), line %zu; Ctrl+Shift+F10 on line 4:\n", e.win->line + 1);
	press(KEY_CS_F10, 3);
	printf("  Ctrl+F10 on line 5:\n");
	press(KEY_C_F10, 4);
	debug_key(&e, KEY_S_F5);
	end();
	printf("probe: done\n");
	return 0;
}
