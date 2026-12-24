/* Review of PR 244: :Break hits and :Break log with the real engine thread under Wine (built and run by probe.sh, as
   src/debug/check/editor.c is), on check/subjects/tour.c.  Prints what happens; judges nothing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "core.h"
#include "debug.h"
#include "keys.h"
#include "loop.h"

static Editor e;
static void until(const char *want) { for (int i = 0; i < 600 && !strstr(e.msg, want); i++) loop_once(50); }
static void end(void) { debug_key(&e, KEY_S_F5); for (int i = 0; i < 600 && debug_key(&e, KEY_F10); i++) loop_once(50); }
/* Output: the window whose buffer has no path and is not the code's nor the windows' (which starts "Call Stack", or is
   one empty line before the first stop's answer) */
static const Buf *output(void)
{
	for (Win *w = e.wins; w; w = w->next) if (!w->buf->path && w->buf->nomodifiable && w->buf != e.buf) {
		char t[16]; t[text_read(w->buf->text, 0, t, 9)] = 0;
		if (strncmp(t, "Call Stac", 9) && strcmp(t, "\n") && *t) return w->buf;
	}
	return NULL;
}
static void print_output(const char *what)
{
	static char t[4096];
	for (int k = 0; k < 10; k++) loop_once(50);
	const Buf *b = output();
	t[b ? text_read(b->text, 0, t, sizeof t - 1) : 0] = 0;
	printf("  %s: Output (%zu lines):\n%s", what, b ? text_lines(b->text) : 0, t);
}
static void set(size_t l, const char *args) { core_goto(&e, l - 1, 0); if (debug_break(&e, args)) printf("  :Break %s refused: %s\n", args, e.msg); }
static void run(int key, const char *want)
{
	e.msg[0] = 'x', e.msg[1] = 0;
	debug_key(&e, key);
	if (want) until(want); else for (int k = 0; k < 600 && e.msg[0] == 'x'; k++) loop_once(50);
	printf("  key %d: message \"%s\", cursor on line %zu\n", key, e.msg, e.win->line + 1);
}

int main(void)
{
	if (core_open(&e, "Tour.c")) return 2;
	printf("1. a message on the for line (15), a breakpoint on line 20; the loop runs i = 0, then breaks at i = 1\n");
	set(15, "log for i={i}");
	core_goto(&e, 19, 0), debug_key(&e, KEY_F9);
	debug_start(&e, ".\\tour.exe");
	until("debug: breakpoint");
	print_output("at line 20");
	end();

	printf("2. line 15 with hits = 2 instead (no message): where it stops\n");
	set(15, "log"), set(15, "hits = 2");
	debug_start(&e, ".\\tour.exe");
	until("debug: breakpoint");
	printf("  stopped on line %zu, \"%s\"\n", e.win->line + 1, e.msg);
	debug_watch(&e, "i");
	for (int k = 0; k < 20; k++) loop_once(50);
	end();
	core_goto(&e, 14, 0), debug_key(&e, KEY_F9);

	printf("3. messages' texts, on line 18 (i 0, total 12): braces, a name that is not there, a struct, a text\n");
	set(18, "log open { brace, {nosuch}, pair {pair}, {}, 100% {total}, text {\"a}b\"}");
	debug_start(&e, ".\\tour.exe");
	until("debug: breakpoint");
	print_output("at line 20");
	end();
	core_goto(&e, 17, 0), debug_key(&e, KEY_F9);

	printf("4. a stop on line 12, a message on line 13: F10 twice\n");
	core_goto(&e, 19, 0), debug_key(&e, KEY_F9);
	core_goto(&e, 11, 0), debug_key(&e, KEY_F9);
	set(13, "log thirteen, total {total}");
	debug_start(&e, ".\\tour.exe");
	until("debug: breakpoint");
	run(KEY_F10, NULL);
	print_output("after the first F10");
	run(KEY_F10, NULL);
	print_output("after the second F10");
	end();
	core_goto(&e, 11, 0), debug_key(&e, KEY_F9);
	core_goto(&e, 12, 0), debug_key(&e, KEY_F9);

	/* PART=6 or 7 in the environment: that part instead of 5 (a part that cannot end its session is the last) */
	for (int part = getenv("PART") ? atoi(getenv("PART")) : 5, only = part; part == only; part++) {
		const char *how[] = {"log spin {spin}", "hits = 900000000", "if spin == 5"};
		printf("%d. Spin.c, line 7, in a loop of a thousand million turns: :Break %s; 3 s of it, then Shift+F5\n", part, how[part - 5]);
		if (core_edit_file(&e, "Spin.c", 0)) return 2;
		if (debug_sign(e.buf, 6)) core_goto(&e, 6, 0), debug_key(&e, KEY_F9);
		set(7, how[part - 5]);
		printf("  line 7's sign %d; :Debug answers %d\n", debug_sign(e.buf, 6), debug_start(&e, ".\\spin.exe"));
		DWORD t0 = GetTickCount(), turns = 0, longest = 0;
		while (GetTickCount() - t0 < 3000) { DWORD a = GetTickCount(); loop_once(20); DWORD d = GetTickCount() - a; turns++; if (d > longest) longest = d; }
		const Buf *b = output();
		printf("  message \"%s\"\n  %zu lines of Output in 3 s; %lu turns of the loop, the longest %lu ms\n", e.msg, b ? text_lines(b->text) : 0, (unsigned long)turns, (unsigned long)longest);
		t0 = GetTickCount();
		debug_key(&e, KEY_S_F5);
		printf("  Shift+F5: message \"%s\"\n", e.msg);
		int i = 400;
		while (GetTickCount() - t0 < 20000 && (i = debug_key(&e, KEY_F10) ? 400 : 0)) loop_once(50);
		printf("  the session %s after %lu ms; Output then %zu lines; :Debug again answers %d (\"%s\")\n", i < 400 ? "gone" : "NOT gone", (unsigned long)(GetTickCount() - t0), output() ? text_lines(output()->text) : 0, i < 400 ? 0 : debug_start(&e, ".\\spin.exe"), e.msg);
		if (i == 400) { printf("  (the probe ends here: the session cannot be ended)\n"); break; }
	}
	printf("probe: done\n");
	return 0;
}
