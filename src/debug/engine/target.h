/* Process control: the one place the debugger touches the operating system's debug interface
   (design/specs/DebugRun.tla). One target process; every call comes from the engine thread, the thread
   that opened the target (Windows gives a process's debug events only to that thread).

   The target is stopped or running. While it is stopped its memory holds the program's own
   bytes: target_resume writes the breakpoint instructions ("traps") and every stop takes them
   out again, so nothing remembers between runs what is planted. */
#ifndef DBG_TARGET_H
#define DBG_TARGET_H
#include <stdbool.h>
#include <stdint.h>

enum { TARGET_RUNNING,                                   /* nothing happened in the time given */
       TARGET_THREAD, TARGET_THREAD_GONE,                /* noted while it runs on: a thread began or ended, */
       TARGET_MODULE, TARGET_MODULE_GONE,                /*   a module was mapped at addr (`text`: its file's path, good until the next wait) or unmapped, */
       TARGET_OUTPUT,                                    /*   the program wrote `code` bytes of debug text (`text`, good until the next wait), */
       TARGET_LATE,                                      /*   the event of a trap or a step of an earlier run came only now: nothing to stop for
                                                              (code 1: its thread still stood behind the trap byte and was put back) */
       TARGET_TRAP, TARGET_BREAK, TARGET_STEP,           /* stopped: on a trap at addr, after a breakpoint of the program's own before addr, after one instruction, */
       TARGET_HALT,                                      /*   by target_halt (target_wait never says so: who halts knows; the engine reports it), */
       TARGET_EXCEPTION, TARGET_EXIT };                  /*   by exception `code` at addr (`unhandled`: the program's handlers have seen it and none took it),
                                                              or ended with exit code `code` */
typedef struct { int kind; uint32_t thread; uint64_t addr, code; const char *text; bool unhandled; } TargetEvent;

/* in the order of the instruction encoding, which is also RDI's register codes 1 to 16 */
typedef struct { uint64_t gp[16], rip, rflags; } TargetRegs;

typedef struct Target Target;

/* Starts command_line under the debugger, or attaches to process `pid` when command_line is
   null. The target is stopped before its first instruction (attached: wherever it was). Its words
   are split as a Windows program's C runtime splits its line: at blanks, double quotes keeping a
   word together, \" a quote; nothing is expanded.
   first: the program itself, as a TARGET_MODULE event. */
Target *target_open(const char *command_line, uint32_t pid, TargetEvent *first);
/* Plants the traps and lets the target run; or, with step_thread, lets that thread alone run one
   instruction (alone, so that no other thread passes a place whose trap is out for the step). */
void target_resume(Target *t, const uint64_t *traps, uint32_t count, uint32_t step_thread);
/* While stopped by an exception: the program will not get it (else its handlers do, on the resume); the
   instruction that raised it runs again (RAD: ignore_previous_exception). */
void target_swallow(Target *t);
/* While running: waits up to ms for something to happen. True once the target is stopped. */
bool target_wait(Target *t, uint32_t ms, TargetEvent *e);
/* While running: stops every thread where it is. False, having done nothing, while an attached target's breakpoint
   of the system for the debugger is still to come: that breakpoint stops it soon (DebugRun.tla, Attach). */
bool target_halt(Target *t);
/* While stopped. False when the memory or the thread is not there. */
typedef bool TargetRead(Target *t, uint64_t addr, void *bytes, uint32_t n);   /* for code that tests run on memory of their own */
TargetRead target_read;
bool target_write(Target *t, uint64_t addr, const void *bytes, uint32_t n);
bool target_regs(Target *t, uint32_t thread, TargetRegs *regs);
/* While stopped: the thread's instruction pointer set to rip. True when it was elsewhere. */
bool target_goto(Target *t, uint32_t thread, uint64_t rip);
/* While stopped: the threads' ids, as many as there is room for; how many were written. */
uint32_t target_threads(const Target *t, uint32_t *ids, uint32_t room);
/* Ends the target process, or lets one that was attached to run on without the debugger (as Visual Studio's "stop debugging"), and frees t. */
void target_close(Target *t);
#endif
