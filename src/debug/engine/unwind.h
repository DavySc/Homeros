/* One step up the stack of a 64-bit program: from a thread's registers inside a function to its
   registers in the caller, just after the call. On Linux the rules are DWARF's call frame
   information in the image's .eh_frame (after gdb's dwarf2/frame.c); on Windows they are the system's own
   (RtlVirtualUnwind, as published in .NET's unwinder_amd64.cpp): the function's entry in the
   module's exception table names its unwind codes; inside an epilogue, which the table does not
   describe, the instructions themselves are read (the system also reads the epilogue's first
   instruction, the one that frees the frame; before it has run the codes give the same answer). */
#ifndef DBG_UNWIND_H
#define DBG_UNWIND_H
#include "target.h"

/* A module: where it is mapped, and its exception table as it lies in memory (`count` entries of 12 bytes, sorted).
   An ELF image's (elf) table is made of its .eh_frame's FDEs the same way, the third word the FDE's offset in eh,
   a copy of .eh_frame in the same allocation. */
typedef struct { uint64_t base, size; uint8_t *table; uint32_t count; bool elf; const uint8_t *eh; uint64_t eh_n; } UnwindModule;

/* Reads the module mapped at base out of the target's memory (read: target_read, or a test's stand-in
   for it); the caller frees m->table. False when there is no 64-bit program image at base. */
bool unwind_module(TargetRead *read, Target *t, uint64_t base, UnwindModule *m);
/* An ELF image's table of FDEs from its .eh_frame, n bytes at eh in the target, when unwind_module made none (no
   PT_GNU_EH_FRAME to find it by: gcc -static writes none); the caller has found the section. */
void unwind_eh_frame(TargetRead *read, Target *t, UnwindModule *m, uint64_t eh, uint64_t n);

/* m: the module that holds regs->rip, or null (then the function made no frame: only the return
   address is popped). False when memory cannot be read or the table makes no sense; regs are
   then worthless. Only the general registers, rip and the stack pointer are followed. caller: regs
   are a caller's, from an earlier step, so rip is a return address (an ELF image's FDE is looked up
   at rip - 1, as gdb does: the call may be its function's last instruction). An ELF image's FDE that
   leaves the return address undefined (the outermost frame) gives rip 0; a caller's rip in an ELF image
   that no FDE covers gives false (no rule; gdb's walk ends there too). Not yet as gdb: the frame above
   a signal trampoline (CIE augmentation 'S') is looked up at rip - 1 like any caller's. */
bool unwind_step(TargetRead *read, Target *t, const UnwindModule *m, TargetRegs *regs, bool caller);
#endif
