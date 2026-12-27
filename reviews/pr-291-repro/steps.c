/* Review of PR 291: runs EXE to address MAIN (hex, as nm gives it), then single-steps N instructions and prints at
   each the whole chain of pcs unwind_step gives, to diff against gdb's (steps.gdb.py). */
#include "../Homeros/src/debug/engine/unwind.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	TargetEvent e;
	UnwindModule m;
	Target *t = target_open(argv[1], 0, &e);
	if (!t || !unwind_module(target_read, t, e.addr, &m)) return printf("no target\n"), 1;
	uint64_t at = strtoull(argv[2], 0, 16);
	if (at < m.base) at += m.base;
	do { target_resume(t, &at, 1, 0); while (!target_wait(t, 5000, &e)) continue; } while (e.kind != TARGET_TRAP && e.kind != TARGET_EXIT);
	for (long i = 0, n = atol(argv[3]); i < n && e.kind != TARGET_EXIT; i += 1) {
		TargetRegs r;
		if (!target_regs(t, e.thread, &r)) break;
		printf("%ld:", i);
		for (int k = 0; k < 64; k += 1) {
			printf(" %llx", (unsigned long long)(r.rip - m.base < m.size ? r.rip - m.base : r.rip));
			if (!unwind_step(target_read, t, r.rip - (k > 0) - m.base < m.size ? &m : 0, &r, k > 0)) { printf(" FAILED"); break; }
			if (!r.rip) break;
		}
		printf("\n");
		do { target_resume(t, NULL, 0, e.thread); while (!target_wait(t, 5000, &e)) continue; } while (e.kind != TARGET_STEP && e.kind != TARGET_EXIT);
	}
	target_close(t);
	return 0;
}
