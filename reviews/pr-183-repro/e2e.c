/* PR 183 review: the editor's side (src/debug/debug.c) with the real engine
   thread, on Windows (Wine): no check in the PR runs the two together.
   e2e <file to open> <line of the breakpoint, from 1> <command line> [second file]
   Built with tools/winpass.sh's winlink (reviews/pr-183-repro/e2e.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "debug.h"
#include "keys.h"
#include "loop.h"

static Editor e;
/* turns of the loop until the message changes or the session ends */
static void turn(const char *what)
{
	char was[sizeof e.msg];
	snprintf(was, sizeof was, "%s", e.msg);
	const Buf *b0 = e.buf; size_t l0 = e.win->line;
	for (int i = 0; i < 100 && !strcmp(was, e.msg) && b0 == e.buf && l0 == e.win->line; i++) loop_once(50);
	for (int i = 0; i < 5; i++) loop_once(20);
	int bufs = 0;
	for (const Buf *b = e.bufs; b; b = b->next) bufs++;
	printf("%-10s msg=\"%s\" buf=%s line=%zu sign(cursor)=%d buffers=%d\n", what, e.msg, e.buf->path ? e.buf->path : "(none)", e.win->line + 1, debug_sign(e.buf, e.win->line), bufs);
	fflush(stdout);
}

int main(int argc, char **argv)
{
	if (argc < 4 || core_open(&e, argv[1])) return 2;
	const Buf *first = e.buf;
	size_t bl = (size_t)atoi(argv[2]) - 1;
	core_goto(&e, bl, 0);
	debug_key(&e, KEY_F9);
	printf("F9         buf=%s line=%zu sign=%d\n", e.buf->path, bl + 1, debug_sign(e.buf, bl));
	if (argc > 4) { core_edit_file(&e, argv[4], 0); core_goto(&e, bl, 0); debug_key(&e, KEY_F9); core_edit_file(&e, argv[1], 0); printf("F9         buf=%s too\n", argv[4]); }
	if (debug_start(&e, argv[3])) { printf("start: %s\n", e.msg); return 1; }
	turn("start");
	printf("           same buffer as the one F9 was pressed in: %s; breakpoint sign on its line in the buffer shown: %d\n", e.buf == first ? "yes" : "NO", debug_sign(e.buf, bl));
	debug_key(&e, KEY_F10), turn("F10");
	debug_key(&e, KEY_F11), turn("F11");
	debug_key(&e, KEY_S_F11), turn("S-F11");
	debug_key(&e, KEY_F5), turn("F5");
	debug_key(&e, KEY_S_F5), turn("S-F5");
	for (int i = 0; i < 20; i++) loop_once(50);
	printf("e2e: done, F5 taken after the end: %d\n", debug_key(&e, KEY_F5));
	return 0;
}
