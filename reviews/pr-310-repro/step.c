/* Review of PR 310, with the real engine under Wine (built as src/debug/check/editor.c is):
   1. a breakpoint on line 14 (work();), F5, F10 over the call, and F9 on line 3 (never run) while the step runs:
      where does the step end?  Visual Studio: on line 15, when work() returns.
   2. Ctrl-C as soon as the session starts, then F5: is the loader's own breakpoint shown as a stop? */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "debug.h"
#include "keys.h"
#include "loop.h"

static Editor e;

int main(int argc, char **argv)
{
	int part = argc > 1 ? atoi(argv[1]) : 1;
	if (core_open(&e, "Work.c")) return 2;
	if (part == 1) {
		core_goto(&e, 13, 0);
		debug_key(&e, KEY_F9);
		if (debug_start(&e, ".\\work.exe")) return 2;
		for (int i = 0; i < 400 && !strstr(e.msg, "debug: breakpoint"); i++) loop_once(50);
		printf("1: stopped at line %zu (\"%s\")\n", e.win->line + 1, e.msg);
		for (int with = 0; with < 2; with++) {
			if (with) {   /* the same again in a new session, now with F9 during the step */
				debug_key(&e, KEY_S_F5);
				for (int i = 0; i < 200 && debug_key(&e, KEY_F5); i++) loop_once(50);
				if (debug_start(&e, ".\\work.exe")) return 2;
				e.msg[0] = 0;
				for (int i = 0; i < 400 && !strstr(e.msg, "debug: breakpoint"); i++) loop_once(50);
			}
			core_goto(&e, 13, 0);
			e.msg[0] = 'x', e.msg[1] = 0;
			debug_key(&e, KEY_F10);
			for (int i = 0; i < 10; i++) loop_once(50);   /* half a second into work() */
			if (with) core_goto(&e, 2, 0), debug_key(&e, KEY_F9);
			int turns = 0;
			for (; turns < 1200 && e.msg[0] == 'x'; turns++) loop_once(50);
			printf("1: F10 over work()%s: the step ended after %d more turns of 50 ms on line %zu (\"%s\")\n", with ? ", F9 on line 3 while it runs" : "", turns, e.win->line + 1, e.msg);
		}
	} else {
		if (debug_start(&e, ".\\work.exe")) return 2;
		debug_key(&e, KEY_CTRL_C);
		for (int i = 0; i < 400 && !strstr(e.msg, "debug: halted"); i++) loop_once(50);
		printf("2: Ctrl-C at the start: \"%s\", file %s line %zu\n", e.msg, e.buf->path ? e.buf->path : "(none)", e.win->line + 1);
		e.msg[0] = 'x', e.msg[1] = 0;
		debug_key(&e, KEY_F5);
		for (int i = 0; i < 100 && e.msg[0] == 'x'; i++) loop_once(50);   /* 5 s: work() runs for longer */
		printf("2: F5 after it: %s (\"%s\")\n", e.msg[0] == 'x' ? "runs on, no stop" : "a stop is shown", e.msg);
	}
	debug_key(&e, KEY_S_F5);
	for (int i = 0; i < 200 && debug_key(&e, KEY_F5); i++) loop_once(50);
	fflush(stdout);
	return 0;
}
