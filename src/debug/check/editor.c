/* The editor's side (src/debug/debug.c) with the real engine thread, its queues and its wake (CreateEventA, SetEvent,
   CloseHandle), below the window, on subjects/tour.c (check.sh, step editor; PR 183's review, S4, after its e2e.c).
   Run in a directory holding Tour.c, Other/Tour.c (another file of that name, not the program's) and tour.exe:
   1. F9 on Tour.c:12 and :Debug: the stop is there, Locals has pair as Visual Studio's has it and :Watch pair.a its
      value; F10 to 13, F11 into twice() at 5, Shift+F11 back to 13; F11 into twice() again, Call Stack has twice() over
      main(), and Enter on main's frame opens Tour.c at 13 with total in Locals; F5 to the end;
   2. a breakpoint in Other/Tour.c is not one of the program's: it runs to its end;
   3. the program's source gone from the disk: the stop says "no source" and opens no empty buffer;
   4. Shift+F5 ends a stopped program; F5 is no key of the debugger's after;
   5. in Tmpl.cpp (tmpl.exe), a line in each instance of a template: at the stop in each, Ctrl+Shift+F10 moves
      within it, not refused for the other's place;
   6. in Loop.c (loop.exe), a message on a line of a loop that never waits: Output fills, and Shift+F5 still ends it;
   7. in Loop.c with no breakpoint: Ctrl-C halts it in the loop; run on, F9 on the loop's line while it runs stops it
      there (Davy, 2026-12-23).
   In 1, before F5: Ctrl+F10 (Run To Cursor), Ctrl+Shift+F10 (Set Next Statement), :Break hits, if and log, K (a
   DataTip) and :Memory, as the steps there say. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "debug.h"
#include "keys.h"
#include "loop.h"

static Editor e;
static int failed;
#define WANT(c) ((c) ? (void)0 : (void)(printf("FAIL %s:%d: %s (msg \"%s\", line %zu)\n", __FILE__, __LINE__, #c, e.msg, e.win->line + 1), failed = 1))

/* turns of the loop until the message holds `want` (the engine answers on its own thread: 20 s at most) */
static void until(const char *want)
{
	for (int i = 0; i < 400 && !strstr(e.msg, want); i++) loop_once(50);
}
static int buffers(void)
{
	int n = 0;
	for (const Buf *b = e.bufs; b; b = b->next) n++;
	return n;
}
/* turns of the loop until a buffer without a file (the windows', Output) holds `want` (20 s at most) */
static int shown(const char *want)
{
	static char t[8192];
	for (int i = 0; i < 400; i++) {
		for (const Buf *b = e.bufs; b; b = b->next)
			if (!b->path && (t[text_read(b->text, 0, t, sizeof t - 1)] = 0, strstr(t, want))) return 1;
		loop_once(50);
	}
	printf("the windows hold:\n%s", t);
	return 0;
}
/* the cursor to line l (from 0), then key, and turns of the loop until the message changes (20 s at most) */
static void press(int key, size_t l)
{
	core_goto(&e, l, 0);
	e.msg[0] = 'x', e.msg[1] = 0;
	WANT(debug_key(&e, key));
	for (int k = 0; k < 400 && e.msg[0] == 'x'; k++) loop_once(50);
}
/* a window below the code shows Output, which holds `want` (whole, or as its start) */
static int output(const char *want, int whole)
{
	char t[256];
	for (Win *w = e.wins; w; w = w->next)
		if (!w->buf->path && (t[text_read(w->buf->text, 0, t, sizeof t - 1)] = 0, whole ? !strcmp(t, want) : !strncmp(t, want, strlen(want)))) return 1;
	return 0;
}
/* K at line l, byte c (from 0): the float there holds want first (20 s at most) */
static int tip(size_t l, size_t c, const char *want)
{
	char t[256] = "";
	core_float(&e, NULL, 0, 0, NULL), core_goto(&e, l, c);
	if (!debug_key(&e, 'K')) return 0;
	for (int k = 0; k < 400 && !e.pop; k++) loop_once(50);
	if (e.pop) t[text_read(e.pop->buf->text, 0, t, sizeof t - 1)] = 0;
	if (strncmp(t, want, strlen(want))) printf("K shows: %s\n", t);
	return !strncmp(t, want, strlen(want));
}
/* the cursor's window to the one of the windows' buffer */
static void into(void)
{
	long k = 1;
	for (Win *w = e.wins; w && w->buf->path; w = w->next) k++;
	core_win_goto(&e, 'w', k);
}

int main(int argc, char **argv)
{
	const char *prog = argc > 1 ? argv[1] : ".\\tour.exe";   /* Wine finds it only by its path */
	if (core_open(&e, "Tour.c")) return 2;
	/* 1 */
	core_goto(&e, 11, 0);
	WANT(debug_key(&e, KEY_F9) && debug_sign(e.buf, 11) == 1);
	WANT(!debug_start(&e, prog));
	until("debug: breakpoint");
	/* Tour.c and the windows' buffer, below it */
	WANT(e.win->line == 11 && debug_sign(e.buf, 11) == 2 && !strcmp(e.buf->path, "Tour.c") && buffers() == 2);
	WANT(shown("tour.exe!main() Line 12") && shown("pair") && shown("{1, 'b' (98), 3.0}  Pair"));
	WANT(!debug_watch(&e, "pair.a + 1") && shown("pair.a + 1  2 ") && !strcmp(e.buf->path, "Tour.c"));
	static const struct { int key, line; } steps[] = {{KEY_F10, 13}, {KEY_F11, 5}, {KEY_S_F11, 13}, {KEY_F11, 14}, {KEY_F11, 5}};
	for (int i = 0; i < 5; i++) {
		e.msg[0] = 'x', e.msg[1] = 0;
		WANT(debug_key(&e, steps[i].key));
		for (int k = 0; k < 400 && e.msg[0] == 'x'; k++) loop_once(50);
		WANT(e.win->line + 1 == (size_t)steps[i].line && debug_sign(e.buf, e.win->line) == 2);
	}
	/* in twice(), called from line 13: Switch To Frame main, from the Call Stack's second line */
	WANT(shown("tour.exe!twice() Line 5\n  tour.exe!main() Line 14"));
	into();
	core_goto(&e, 2, 0);
	WANT(debug_key(&e, KEY_ENTER) && e.buf->path && !strcmp(e.buf->path, "Tour.c") && e.win->line == 13 && debug_sign(e.buf, 13) == 2);
	WANT(shown("\xe2\x86\x92 tour.exe!main() Line 14") && shown("total"));
	/* Ctrl+F10 Run To Cursor and Ctrl+Shift+F10 Set Next Statement: none in a file not the program's, no move out of
	   twice(); on to line 16, back to 13 without running it, onto a breakpoint, which F10 then leaves, and back, and on to
	   the breakpoint, which says so; onto another, from which F5 runs to the end */
	WANT(!core_edit_file(&e, "Other/Tour.c", 0));
	press(KEY_C_F10, 11);
	WANT(strstr(e.msg, "no code at this line"));
	WANT(!core_edit_file(&e, "Tour.c", 0));
	press(KEY_CS_F10, 15);
	WANT(strstr(e.msg, "within the current function"));
	press(KEY_CS_F10, 4);   /* the line it stands on: it stays, twice()'s frame shown */
	WANT(!e.msg[0] && e.win->line == 4 && shown("\xe2\x86\x92 tour.exe!twice() Line 5"));
	press(KEY_C_F10, 15);
	WANT(!e.msg[0] && e.win->line == 15 && debug_sign(e.buf, 15) == 2 && shown("tour.exe!main() Line 16"));
	press(KEY_CS_F10, 12);
	WANT(!e.msg[0] && e.win->line == 12 && debug_sign(e.buf, 12) == 2 && shown("tour.exe!main() Line 13"));
	press(KEY_F10, 12);
	WANT(e.win->line == 13);
	core_goto(&e, 15, 0);
	WANT(debug_key(&e, KEY_F9));
	press(KEY_CS_F10, 15);
	WANT(!e.msg[0] && e.win->line == 15 && debug_sign(e.buf, 15) == 2);
	press(KEY_F10, 15);
	WANT(!e.msg[0] && e.win->line == 16);
	press(KEY_CS_F10, 12);
	press(KEY_C_F10, 15);
	WANT(strstr(e.msg, "breakpoint") && e.win->line == 15);
	core_goto(&e, 15, 0);
	WANT(debug_key(&e, KEY_F9));
	/* :Break if, hits, log, from line 16 with i 0: line 16's condition says no (i 1), line 18, run with i 0 only, says so in
	   Output, and line 17, its condition yes each time, is passed at its first hit (i 0) and stopped at on its second
	   (i 1), so F10 leaves the loop */
	core_goto(&e, 15, 0);
	WANT(!debug_break(&e, "if i == 5") && debug_sign(e.buf, 15) == 2);
	core_goto(&e, 16, 0);
	WANT(!debug_break(&e, "if i >= 0") && !debug_break(&e, "hits 2") && debug_sign(e.buf, 16) == 3);
	core_goto(&e, 17, 0);
	WANT(!debug_break(&e, "log i is {i}, odd {odd}") && debug_sign(e.buf, 17) == 4);
	press(KEY_F5, 15);
	WANT(strstr(e.msg, "breakpoint") && e.win->line == 16 && output("i is 0, odd 0\n", 1));
	WANT(tip(16, 8, "odd = 1") && tip(11, 25, "pair.a = 1"));   /* K: the value under the cursor (DataTip), a member's with its record */
	WANT(!debug_memory(&e, "&pair") && shown("  01 00 00 00 62 ") && !debug_memory(&e, ""));   /* Memory 1: pair's a (1) and b ('b') */
	/* Disassembly: the code read around main's instruction, instructions before it and the frame's with the arrow */
	WANT(!debug_disassembly(&e) && shown("Disassembly\n  0000") && shown("\n\xe2\x86\x92 0000") && !debug_disassembly(&e));
	press(KEY_F10, 16);
	WANT(e.win->line == 19);
	for (size_t l = 15; l < 18; l++) core_goto(&e, l, 0), WANT(debug_key(&e, KEY_F9) && !debug_sign(e.buf, l));
	core_goto(&e, 12, 0);
	WANT(debug_key(&e, KEY_F9));
	press(KEY_CS_F10, 12);
	WANT(!e.msg[0] && e.win->line == 12);
	WANT(debug_key(&e, KEY_F5));
	until("ended with code");
	for (int i = 0; i < 400 && debug_key(&e, KEY_F10); i++) loop_once(50);   /* the session's end comes after the message */
	WANT(!debug_key(&e, KEY_F10) && debug_sign(e.buf, 11) == 1);
	core_goto(&e, 12, 0);
	WANT(debug_key(&e, KEY_F9) && !debug_sign(e.buf, 12));
	/* 2 */
	core_goto(&e, 11, 0);
	WANT(debug_key(&e, KEY_F9) && !debug_sign(e.buf, 11));
	WANT(!core_edit_file(&e, "Other/Tour.c", 0));
	core_goto(&e, 11, 0);
	WANT(debug_key(&e, KEY_F9));
	WANT(!debug_start(&e, prog));
	until("debug: the program ended");
	WANT(!strcmp(e.buf->path, "Other/Tour.c"));
	for (int i = 0; i < 400 && debug_key(&e, KEY_F10); i++) loop_once(50);
	WANT(debug_key(&e, KEY_F9) && !debug_sign(e.buf, 11));
	/* 3 */
	WANT(!core_edit_file(&e, "Tour.c", 0));
	core_goto(&e, 11, 0);
	WANT(debug_key(&e, KEY_F9));
	WANT(!rename("Tour.c", "Tour.away"));
	WANT(!core_edit_file(&e, "Other/Tour.c", 0));
	int n = buffers();
	WANT(!debug_start(&e, prog));
	until("no source");
	WANT(!strcmp(e.buf->path, "Other/Tour.c") && buffers() == n);
	WANT(!rename("Tour.away", "Tour.c"));
	/* 4 */
	WANT(debug_key(&e, KEY_S_F5) && strstr(e.msg, "ended"));
	for (int i = 0; i < 400 && debug_key(&e, KEY_F5); i++) loop_once(50);
	WANT(!debug_key(&e, KEY_F5));
	/* 5 */
	WANT(!core_edit_file(&e, "Tmpl.cpp", 0));
	core_goto(&e, 3, 0);
	WANT(debug_key(&e, KEY_F9));
	WANT(!debug_start(&e, ".\\tmpl.exe"));
	until("debug: breakpoint");   /* in twice<int> */
	press(KEY_CS_F10, 4);
	WANT(!e.msg[0] && e.win->line == 4);
	WANT(debug_key(&e, KEY_F5));
	until("debug: breakpoint");   /* in twice<long long> */
	press(KEY_CS_F10, 4);
	WANT(!e.msg[0] && e.win->line == 4);
	press(KEY_CS_F10, 3);
	WANT(!e.msg[0] && e.win->line == 3);
	WANT(debug_key(&e, KEY_S_F5));
	for (int i = 0; i < 400 && debug_key(&e, KEY_F5); i++) loop_once(50);
	/* 6 */
	WANT(!core_edit_file(&e, "Loop.c", 0));
	core_goto(&e, 6, 0);
	WANT(!debug_break(&e, "log turn {spin}"));
	WANT(!debug_start(&e, ".\\loop.exe"));
	for (int i = 0; i < 400 && !output("turn 9999999", 0); i++) loop_once(50);
	WANT(output("turn 9999999", 0));
	WANT(debug_key(&e, KEY_S_F5) && strstr(e.msg, "ended"));
	for (int i = 0; i < 200 && debug_key(&e, KEY_F5); i++) loop_once(50);   /* 10 s */
	WANT(!debug_key(&e, KEY_F5));
	/* 7 */
	WANT(debug_key(&e, KEY_CS_F9));
	core_goto(&e, 5, 0);
	WANT(debug_key(&e, KEY_F9));   /* a breakpoint in the loop says when the program is there: no wait to guess by */
	WANT(!debug_start(&e, ".\\loop.exe"));
	until("debug: breakpoint");
	WANT(strstr(e.msg, "breakpoint") && e.win->line == 5 && debug_key(&e, KEY_F9));   /* off again */
	WANT(debug_key(&e, KEY_F5));
	core_goto(&e, 0, 0), e.msg[0] = 0;   /* off the loop: the halt brings the cursor there */
	WANT(debug_key(&e, KEY_CTRL_C));
	until("debug: halted");
	WANT(strstr(e.msg, "halted") && !strstr(e.msg, "no source") && e.win->line >= 3 && e.win->line <= 6);
	WANT(debug_key(&e, KEY_F5));
	for (int i = 0; i < 10; i++) loop_once(50);
	core_goto(&e, 5, 0), e.msg[0] = 0;
	WANT(debug_key(&e, KEY_F9));   /* while it runs */
	until("debug: breakpoint");
	WANT(strstr(e.msg, "breakpoint") && e.win->line == 5);
	WANT(debug_key(&e, KEY_S_F5));
	for (int i = 0; i < 200 && debug_key(&e, KEY_F5); i++) loop_once(50);
	WANT(!debug_key(&e, KEY_F5));
	if (failed) return 1;
	printf("editor: a breakpoint, F10, F11, Shift+F11, Run To Cursor, Set Next Statement, a breakpoint's hit count, condition and message, K's value, Memory 1, Disassembly and F5 to the end with the engine thread; a file of the same name is no breakpoint; a source gone says so; Shift+F5 ends; Set Next Statement in each of a template's instances; Shift+F5 ends a loop through a breakpoint with a message; Ctrl-C halts it, F9 while it runs stops it there\n");
	return 0;
}
