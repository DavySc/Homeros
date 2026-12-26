/* The debugger's engine: a target process with its modules and their debug info, and the one
   function that runs it: freely to a breakpoint, or as a step (the knowledge base, 03: "Running
   and stepping: the one algorithm" and "Trap nets"; RAD's d_ctrl_thread__run and
   d_trap_net_from_thread__*). A step is a run with a net of traps around the place the thread is
   in; what each trap means when the thread reaches it is written on the trap.
   Every call comes from one thread. */
#ifndef DBG_ENGINE_H
#define DBG_ENGINE_H
#include "rdi.h"
#include "target.h"
#include "unwind.h"

/* A module of the target: where it is mapped, its file. Without debug info rdi is empty: every lookup in it finds nothing. */
typedef struct { UnwindModule image; char *path; Rdi rdi; void *rdi_bytes; } EngineModule;
typedef struct { uint64_t addr; uint32_t flags; } EngineTrap;
typedef struct { uint64_t from, value; } EngineReturn;   /* a function, by an address in it, and what was in rax when it returned */
/* told: where the thread stood when a stop of its own was last reported, until it runs (design/specs/DebugHit.tla). */
typedef struct { uint32_t id; uint64_t told; } EngineThread;
typedef struct {
	Target *target;
	EngineModule *modules;   /* the first is the program */
	EngineThread *threads;
	/* room that grows to the largest step and stays: the net, the addresses a run plants, a line's ranges, its code */
	EngineTrap *net;
	uint64_t *traps, *ranges;
	uint8_t *code;
	/* asked while the target runs, between the waits for it and after each breakpoint passed: true to stop it now (the engine thread looks at its command queue). Null: never. */
	bool (*halt)(void *arg);
	void *halt_arg;
	/* asked when a thread comes to a breakpoint: true to let it pass (its condition says no, its hit count is not met, or it has a message). Null: none passes. */
	bool (*pass)(void *arg, const void *engine, uint32_t thread, uint64_t addr);
	void *pass_arg;
	/* what the functions returned that came back to the stepping thread's frame during the last step, in turn (a step out: the one it
     left; a step over or into a line: each call of the line that was run), and the stack pointer the frame had then: a thread that
     stands there has run nothing of another frame since (eval.c, $ReturnValue). called: the function such a call is in now. */
	EngineReturn *returns;
	uint64_t returned_sp, called;
	uint32_t module_count, module_cap, thread_count, thread_cap, net_count, net_cap, return_count, return_cap, trap_cap, range_cap, code_cap;
} Engine;

enum { ENGINE_RUN, ENGINE_STEP_INTO_INST, ENGINE_STEP_OVER_INST, ENGINE_STEP_INTO_LINE, ENGINE_STEP_OVER_LINE, ENGINE_STEP_OUT };

/* Starts command_line, or attaches to pid when it is null; the target is stopped. first_thread: the thread it began with. */
bool engine_open(Engine *e, const char *command_line, uint32_t pid, uint32_t *first_thread);
/* regs one frame up (unwind.h; caller: regs are a frame's above the innermost), false where there is no rule for it */
bool engine_unwind(const Engine *e, TargetRegs *regs, bool caller);
/* The module that holds addr, or null. */
const EngineModule *engine_module(const Engine *e, uint64_t addr);
/* Behind the prologue of the ELF function that begins at addr, where its first line ends, as gdb stops there
   (skip_prologue_using_sal): DWARF's places of its arguments hold from there on (MSVC's hold at its first instruction:
   eval.c, arrives). Any other addr, and on Windows, addr itself. */
uint64_t engine_past_prologue(const EngineModule *m, uint64_t addr);
/* Where the module's function of that name begins (behind its prologue on Linux); 0 when it has none. */
uint64_t engine_function(const EngineModule *m, const char *name, uint64_t n);
/* Where the program's own code begins: WinMain, wWinMain, main or wmain, the first there is, else the entry its header names. */
uint64_t engine_entry(const Engine *e);
/* Lets the target run until it stops, and says why: TARGET_TRAP on a breakpoint (addr), TARGET_STEP when
   the step of `thread` is done (addr: where it stands), TARGET_HALT when e->halt said so and target_halt did it, or what else stopped it (target.h). how ENGINE_RUN: thread is not used. */
TargetEvent engine_run(Engine *e, int how, uint32_t thread, const uint64_t *breakpoints, uint32_t count);
void engine_close(Engine *e);
#endif
