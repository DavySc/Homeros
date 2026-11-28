/* The debugger (debug.h) until package 23's src/debug/ exists: no
   sessions, no keys, no signs. */
#include "debug.h"
#include "core.h"

int debug_start(Editor *e, const char *cmdline)
{
	(void)cmdline;
	core_msg(e, "debug: not built yet");
	return -1;
}

int debug_key(Editor *e, int key) { (void)e; (void)key; return 0; }

int debug_sign(const Buf *b, size_t l) { (void)b; (void)l; return 0; }

int debug_signs(const Buf *b) { (void)b; return 0; }
