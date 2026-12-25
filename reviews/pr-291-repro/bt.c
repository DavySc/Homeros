/* Review of PR 291: runs EXE to the function SYMBOL and prints the frames unwind_step gives from there, as
   module-relative addresses of the program (resolved by bt.sh with nm), to lay beside gdb's bt. */
#include "../Homeros/src/debug/engine/unwind.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static UnwindModule mods[64];
static int nmods;
static const UnwindModule *mod(uint64_t a) { for (int i = 0; i < nmods; i += 1) if (a - mods[i].base < mods[i].size) return &mods[i]; return 0; }
static void note(Target *t, const TargetEvent *e) { if (e->kind != TARGET_MODULE) return; bool ok = nmods < 64 && unwind_module(target_read, t, e->addr, &mods[nmods]); fprintf(stderr, "module %llx %s: %s size %llx fdes %u\n", (unsigned long long)e->addr, e->text ? e->text : "", ok ? "read" : "NOT READ", ok ? (unsigned long long)mods[nmods].size : 0, ok ? mods[nmods].count : 0); nmods += ok; }

int main(int argc, char **argv)
{
	if (argc < 3) return 2;
	TargetEvent e;
	Target *t = target_open(argv[1], 0, &e);
	if (!t) return printf("no target\n"), 1;
	note(t, &e);
	uint64_t at = strtoull(argv[2], 0, 16);
	if (at < mods[0].base) at += mods[0].base;
	for (;;) {
		target_resume(t, &at, 1, 0);
		while (!target_wait(t, 5000, &e)) continue;
		note(t, &e);
		if (e.kind == TARGET_TRAP) break;
		if (e.kind == TARGET_EXIT) return printf("exit %llu before the trap\n", (unsigned long long)e.code), 1;
	}
	TargetRegs r;
	if (!target_regs(t, e.thread, &r)) return 1;
	for (int i = 0; i < 40; i += 1) {
		const UnwindModule *m = mod(r.rip - (i > 0));
		printf("#%d %s %llx%s\n", i, m == &mods[0] ? "prog" : m ? "lib" : "none", (unsigned long long)(m ? r.rip - m->base : r.rip), m && m->count ? "" : " (no table)");
		if (!unwind_step(target_read, t, m, &r, i > 0)) { printf("   step failed\n"); break; }
		if (!r.rip) { printf("   rip 0: the end\n"); break; }
	}
	target_close(t);
	return 0;
}
