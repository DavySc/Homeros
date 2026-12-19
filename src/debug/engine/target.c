/* Process control behind target.h: the Win32 debug interface on Windows, ptrace on Linux. */
#include "target.h"
typedef struct { uint64_t addr; uint8_t own; bool in; } Trap;
#ifdef _WIN32
#include <windows.h>
#include <stdlib.h>

typedef struct { DWORD id; HANDLE handle; } Thread;
struct Target {
	HANDLE process;
	bool attached;                /* it ran before the debugger came, and runs on when the debugger goes */
	DWORD pid, held;              /* pid: 0 once it has ended. held: the thread whose debug event is not yet continued; 0 after a halt */
	DWORD held_status;            /* what to answer it with */
	DWORD step;                   /* the thread this run steps, or 0 */
	char *text; uint32_t text_cap;   /* the last debug string or module path */
	Thread *threads; uint32_t thread_count, thread_cap;
	Trap *traps; uint32_t trap_count, trap_cap;   /* of this run; all out of memory while stopped */
};
#else
/* Linux: every thread of the target is seized (PTRACE_SEIZE: a stop is asked with PTRACE_INTERRUPT, so no SIGSTOP is
   left pending in the program), and the target stops as a whole, as on Windows: once one thread stops for something,
   the others are interrupted and waited for before target_wait answers. Linux tells each thread's stop with its own
   siginfo, so a thread found on a trap of this run while the others are being stopped is known to be on ours, and
   goes back onto it (rip one byte back, as gdbserver's cancel_breakpoint did): it hits the trap again when it runs;
   a step that a halt catches is that halt. So no trap or step event comes late (Windows' TARGET_LATE). Anything else
   a thread stops for meanwhile (a signal, its end) is kept and answered by the next target_wait, before the target
   runs again (Windows: one event of a process at a time). */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wordexp.h>
#include <sys/ptrace.h>
#include <sys/user.h>
#include <sys/wait.h>

enum { OPTIONS = PTRACE_O_TRACECLONE | PTRACE_O_TRACEEXEC | PTRACE_O_EXITKILL, KEPT = 8 };
/* stopped: in a ptrace stop. eat: put back onto a trap, or halted in a step, whose SIGTRAP had not come yet, which
   comes as it runs on and is nothing. sig: the signal it gets when it runs on. */
typedef struct { pid_t id; bool stopped, eat; int sig; } Thread;
struct Target {
	pid_t pid;                    /* 0 once it has ended */
	bool attached;
	int mem;                      /* /proc/pid/mem: reads and writes of any size, the code's too */
	pid_t step;                   /* the thread this run steps, or 0 */
	pid_t told;                   /* the thread of the stop last told: target_swallow takes its signal, no other's */
	char path[4096];
	TargetEvent kept[KEPT];       /* what came while the others were stopped, for the next waits */
	uint32_t kept_count;
	Thread *threads; uint32_t thread_count, thread_cap;
	Trap *traps; uint32_t trap_count, trap_cap;   /* of this run; all out of memory while stopped */
};
#endif

/* A new thread's place, at the end */
static Thread *thread_new(Target *t)
{
	if (t->thread_count == t->thread_cap && !(t->threads = realloc(t->threads, (t->thread_cap = t->thread_cap * 2 + 8) * sizeof *t->threads))) abort();
	return &t->threads[t->thread_count++];
}

/* All own bytes are read before any trap is written, so an address named twice keeps its own byte. */
static void traps_in(Target *t, const uint64_t *traps, uint32_t count)
{
	if (count > t->trap_cap && !(t->traps = realloc(t->traps, (t->trap_cap = count) * sizeof *t->traps))) abort();
	t->trap_count = count;
	for (uint32_t i = 0; i < count; i += 1) t->traps[i] = (Trap){.addr = traps[i]}, t->traps[i].in = target_read(t, traps[i], &t->traps[i].own, 1);
	for (uint32_t i = 0; i < count; i += 1) if (t->traps[i].in) t->traps[i].in = target_write(t, traps[i], &(uint8_t){0xcc}, 1);
}

static void traps_out(Target *t)
{
	for (uint32_t i = 0; i < t->trap_count; i += 1) if (t->traps[i].in) target_write(t, t->traps[i].addr, &t->traps[i].own, 1);
}

#ifdef _WIN32

static HANDLE thread_handle(const Target *t, DWORD id)
{
	for (uint32_t i = 0; i < t->thread_count; i += 1) if (t->threads[i].id == id) return t->threads[i].handle;
	return NULL;
}

static void thread_add(Target *t, DWORD id, HANDLE handle)
{
	*thread_new(t) = (Thread){id, handle};
}

static char *text_room(Target *t, uint32_t n)
{
	if (n > t->text_cap && !(t->text = realloc(t->text, t->text_cap = n))) abort();
	return t->text;
}

/* The path of the file a module event came with (the event's handle is ours to close), in t->text. */
static const char *module_path(Target *t, HANDLE file)
{
	char *text = text_room(t, MAX_PATH);
	DWORD n = file ? GetFinalPathNameByHandleA(file, text, t->text_cap, 0) : 0;
	if (n >= t->text_cap) text = text_room(t, n + 1), n = GetFinalPathNameByHandleA(file, text, t->text_cap, 0);   /* a longer path: the size it needs came back */
	if (file) CloseHandle(file);
	text[n < t->text_cap ? n : 0] = 0;
	return t->text;
}

/* The first event of a process is its creation; it is held, so the target is stopped. */
Target *target_open(const char *command_line, uint32_t pid, TargetEvent *first)
{
	STARTUPINFOA start = {.cb = sizeof start};
	PROCESS_INFORMATION made = {0};
	char *line = command_line ? _strdup(command_line) : NULL;   /* CreateProcess may write to it */
	BOOL ok = line ? CreateProcessA(NULL, line, NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, NULL, &start, &made) : DebugActiveProcess(pid);
	free(line);
	DEBUG_EVENT e;
	if (!ok || !WaitForDebugEvent(&e, INFINITE) || e.dwDebugEventCode != CREATE_PROCESS_DEBUG_EVENT) return NULL;
	if (made.hProcess) CloseHandle(made.hProcess), CloseHandle(made.hThread);   /* the event's handles serve */
	Target *t = calloc(1, sizeof *t);
	if (!t) abort();
	*t = (Target){.attached = !command_line, .process = e.u.CreateProcessInfo.hProcess, .pid = e.dwProcessId, .held = e.dwThreadId, .held_status = DBG_CONTINUE};
	thread_add(t, e.dwThreadId, e.u.CreateProcessInfo.hThread);
	*first = (TargetEvent){.kind = TARGET_MODULE, .thread = e.dwThreadId, .addr = (uintptr_t)e.u.CreateProcessInfo.lpBaseOfImage, .text = module_path(t, e.u.CreateProcessInfo.hFile)};
	return t;
}

bool target_read(Target *t, uint64_t addr, void *bytes, uint32_t n)
{
	SIZE_T got = 0;
	return ReadProcessMemory(t->process, (LPCVOID)(uintptr_t)addr, bytes, n, &got) && got == n;
}

bool target_write(Target *t, uint64_t addr, const void *bytes, uint32_t n)
{
	SIZE_T put = 0;
	return WriteProcessMemory(t->process, (LPVOID)(uintptr_t)addr, bytes, n, &put) && put == n && FlushInstructionCache(t->process, (LPCVOID)(uintptr_t)addr, n);
}

uint32_t target_threads(const Target *t, uint32_t *ids, uint32_t room)
{
	uint32_t n = 0;
	for (; n < room && n < t->thread_count; n += 1) ids[n] = t->threads[n].id;
	return n;
}

bool target_regs(Target *t, uint32_t thread, TargetRegs *regs)
{
	CONTEXT c = {.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER};
	if (!GetThreadContext(thread_handle(t, thread), &c)) return false;
	const DWORD64 *gp = &c.Rax;   /* Rax, Rcx, Rdx, Rbx, Rsp, Rbp, Rsi, Rdi, R8 to R15 lie in a row */
	for (int i = 0; i < 16; i += 1) regs->gp[i] = gp[i];
	regs->rip = c.Rip, regs->rflags = c.EFlags;
	return true;
}

/* Sets the instruction pointer, and with `step` the flag that traps after one instruction. True when the pointer was elsewhere. */
static bool thread_at(HANDLE thread, const uint64_t *rip, bool step)
{
	CONTEXT c = {.ContextFlags = CONTEXT_CONTROL};
	if (!GetThreadContext(thread, &c)) return false;
	bool moved = rip && c.Rip != *rip;
	if (rip) c.Rip = *rip;
	if (step) c.EFlags |= 0x100;
	return SetThreadContext(thread, &c) && moved;
}

bool target_goto(Target *t, uint32_t thread, uint64_t rip) { return thread_at(thread_handle(t, thread), &rip, false); }

void target_resume(Target *t, const uint64_t *traps, uint32_t count, uint32_t step_thread)
{
	traps_in(t, traps, count);
	if ((t->step = step_thread)) thread_at(thread_handle(t, step_thread), NULL, true);
	for (uint32_t i = 0; step_thread && i < t->thread_count; i += 1) if (t->threads[i].id != step_thread) SuspendThread(t->threads[i].handle);   /* until the stop */
	if (t->held) ContinueDebugEvent(t->pid, t->held, t->held_status);
	else for (uint32_t i = 0; i < t->thread_count; i += 1) ResumeThread(t->threads[i].handle);
	t->held = 0;
}

/* The stop: the traps are out. A thread can have run a trap byte without its event having come yet (Windows
   hands over one event of a process at a time, design/specs/DebugRun.tla): it stands one byte behind the trap until its
   event comes in a later run (TARGET_LATE, or TARGET_TRAP when the trap is planted again), which puts it back.
   Not here: asked, the system says that such a thread is inside an exception (CONTEXT_EXCEPTION_REQUEST), but
   so is a thread that ran the program's own one-byte instruction there earlier and whose next instruction
   faults, and that one, put back, runs the instruction twice (Run_flag_twice; on Windows about once in 3,000
   stops of three threads on one breakpoint). As RAD, which leaves all threads where they are. */
static void stop(Target *t)
{
	traps_out(t);
	for (uint32_t i = 0; t->step && i < t->thread_count; i += 1) if (t->threads[i].id != t->step) ResumeThread(t->threads[i].handle);
}

bool target_wait(Target *t, uint32_t ms, TargetEvent *out)
{
	DEBUG_EVENT e;
	*out = (TargetEvent){.kind = TARGET_RUNNING};
	if (!WaitForDebugEvent(&e, ms)) return false;
	out->thread = e.dwThreadId;
	DWORD status = DBG_CONTINUE;
	switch (e.dwDebugEventCode) {
	case CREATE_THREAD_DEBUG_EVENT:
		thread_add(t, e.dwThreadId, e.u.CreateThread.hThread), out->kind = TARGET_THREAD;
		if (t->step) SuspendThread(e.u.CreateThread.hThread);   /* begun before the step, heard of only now: it has run nothing yet, and waits like the others */
		break;
	case EXIT_THREAD_DEBUG_EVENT:
		for (uint32_t i = 0; i < t->thread_count; i += 1) if (t->threads[i].id == e.dwThreadId) t->threads[i] = t->threads[--t->thread_count];
		out->kind = TARGET_THREAD_GONE;
		break;
	case LOAD_DLL_DEBUG_EVENT:
		out->kind = TARGET_MODULE, out->addr = (uintptr_t)e.u.LoadDll.lpBaseOfDll, out->text = module_path(t, e.u.LoadDll.hFile);
		break;
	case UNLOAD_DLL_DEBUG_EVENT: out->kind = TARGET_MODULE_GONE, out->addr = (uintptr_t)e.u.UnloadDll.lpBaseOfDll; break;
	case OUTPUT_DEBUG_STRING_EVENT:   /* readable now, while the thread that wrote it waits for the answer */
		out->code = e.u.DebugString.nDebugStringLength;
		if (target_read(t, (uintptr_t)e.u.DebugString.lpDebugStringData, text_room(t, (uint32_t)out->code), (uint32_t)out->code)) out->kind = TARGET_OUTPUT, out->text = t->text;
		break;
	case EXIT_PROCESS_DEBUG_EVENT:   /* nothing is left to hold */
		ContinueDebugEvent(e.dwProcessId, e.dwThreadId, DBG_CONTINUE);
		*out = (TargetEvent){.kind = TARGET_EXIT, .thread = e.dwThreadId, .code = e.u.ExitProcess.dwExitCode};
		t->pid = t->held = 0;
		return true;
	case EXCEPTION_DEBUG_EVENT: {
		uint64_t at = (uintptr_t)e.u.Exception.ExceptionRecord.ExceptionAddress;
		out->addr = at, out->code = e.u.Exception.ExceptionRecord.ExceptionCode, out->unhandled = !e.u.Exception.dwFirstChance;
		/* a step asked of another thread in an earlier run, done only now, is no stop of this run */
		out->kind = out->code != EXCEPTION_SINGLE_STEP ? TARGET_EXCEPTION : e.dwThreadId == t->step ? TARGET_STEP : TARGET_LATE;
		if (out->code == EXCEPTION_BREAKPOINT) {
			/* A trap of this run: the thread goes back onto it. Else the byte there says whose it was: a breakpoint
         of the program's own stays behind the thread (as RAD: win32_demon.c, "explicit trap"); anything else
         was a trap of an earlier run whose event comes only now (design/specs/DebugRun.tla), and the thread goes back to
         run the instruction that is there. */
			uint8_t own = 0;
			out->kind = TARGET_LATE;
			for (uint32_t i = 0; i < t->trap_count; i += 1) if (t->traps[i].addr == at && t->traps[i].in) out->kind = TARGET_TRAP;
			if (out->kind == TARGET_LATE && target_read(t, at, &own, 1) && (own == 0xcc || own == 0xcd)) out->kind = TARGET_BREAK;
			else out->code = thread_at(thread_handle(t, e.dwThreadId), &at, false);
		} else if (out->kind == TARGET_EXCEPTION) status = DBG_EXCEPTION_NOT_HANDLED;   /* the program's handlers get it */
	} break;
	default: break;   /* RIP_EVENT, and a second process cannot come (DEBUG_ONLY_THIS_PROCESS) */
	}
	if (out->kind < TARGET_TRAP) return ContinueDebugEvent(e.dwProcessId, e.dwThreadId, status), false;
	stop(t);
	t->held = e.dwThreadId, t->held_status = status;
	return true;
}

void target_swallow(Target *t) { t->held_status = DBG_CONTINUE; }

/* SuspendThread only asks: GetThreadContext returns once the thread has stopped (DebugRun.tla, Run_nowait) */
void target_halt(Target *t)
{
	for (uint32_t i = 0; i < t->thread_count; i += 1) SuspendThread(t->threads[i].handle);
	for (uint32_t i = 0; i < t->thread_count; i += 1) GetThreadContext(t->threads[i].handle, &(CONTEXT){.ContextFlags = CONTEXT_CONTROL});
	stop(t);
}

void target_close(Target *t)
{
	bool end = t->pid && !t->attached;
	DEBUG_EVENT e = {.dwDebugEventCode = end ? 0 : EXIT_PROCESS_DEBUG_EVENT};
	if (end) TerminateProcess(t->process, 0);
	if (t->held) ContinueDebugEvent(t->pid, t->held, DBG_CONTINUE);
	else for (uint32_t i = 0; i < t->thread_count; i += 1) ResumeThread(t->threads[i].handle);   /* after a halt */
	if (t->pid && t->attached) DebugActiveProcessStop(t->pid);
	while (e.dwDebugEventCode != EXIT_PROCESS_DEBUG_EVENT && WaitForDebugEvent(&e, 5000)) ContinueDebugEvent(e.dwProcessId, e.dwThreadId, DBG_CONTINUE);
	free(t->threads), free(t->traps), free(t->text), free(t);
}
#else
static Thread *thread_of(Target *t, pid_t id)
{
	for (uint32_t i = 0; i < t->thread_count; i += 1) if (t->threads[i].id == id) return &t->threads[i];
	return NULL;
}

static Thread *thread_add(Target *t, pid_t id)
{
	Thread *th = thread_new(t);
	*th = (Thread){.id = id};
	return th;
}

static void keep(Target *t, TargetEvent e) { if (t->kept_count < KEPT) t->kept[t->kept_count++] = e; }

static bool regs_of(pid_t id, struct user_regs_struct *r) { return ptrace(PTRACE_GETREGS, id, 0, r) == 0; }

/* Lets a stopped thread go: one instruction when it is the one stepped */
static void go(Target *t, Thread *th)
{
	/* not stopped even if it fails: then it is ending (another thread ended the program), and its end is to be waited for */
	ptrace(th->id == t->step ? PTRACE_SINGLESTEP : PTRACE_CONT, th->id, 0, (void *)(intptr_t)th->sig);
	th->stopped = false, th->sig = 0;
}

static bool trap_of_run(const Target *t, uint64_t addr)
{
	for (uint32_t i = 0; i < t->trap_count; i += 1) if (t->traps[i].addr == addr && t->traps[i].in) return true;
	return false;
}

/* Bit sig of the mask /proc/id/task/id/status names `key` (SigCgt: the program has a handler for it, so it is not
   its end, Windows' first chance; SigPnd: it is on its way to the thread) */
static bool sig_in(pid_t id, const char *key, int sig)
{
	char f[64], line[256];
	unsigned long long mask = 0;
	snprintf(f, sizeof f, "/proc/%d/task/%d/status", (int)id, (int)id);
	FILE *s = fopen(f, "r");
	while (s && fgets(line, sizeof line, s)) if (!strncmp(line, key, strlen(key))) mask = strtoull(line + strlen(key), NULL, 16);
	if (s) fclose(s);
	return mask >> (sig - 1) & 1;
}

/* What thread th's wait status st says: false with e->kind TARGET_RUNNING when it is nothing to tell (th runs on,
   or waits as asked); false with e set for a note while running; true for a stop (th stays stopped) */
static bool status(Target *t, Thread *th, int st, TargetEvent *e)
{
	*e = (TargetEvent){.kind = TARGET_RUNNING, .thread = (uint32_t)th->id};
	if (WIFEXITED(st) || WIFSIGNALED(st)) {
		pid_t id = th->id;
		*th = t->threads[--t->thread_count];
		if (id != t->pid) return e->kind = TARGET_THREAD_GONE, false;
		e->kind = TARGET_EXIT, e->code = WIFEXITED(st) ? (uint64_t)WEXITSTATUS(st) : 128 + (uint64_t)WTERMSIG(st);
		t->pid = 0;
		return true;
	}
	if (!WIFSTOPPED(st)) return false;
	th->stopped = true;
	int event = st >> 16, sig = WSTOPSIG(st);
	if (event == PTRACE_EVENT_CLONE) {
		unsigned long id = 0;
		ptrace(PTRACE_GETEVENTMSG, th->id, 0, &id);
		if (!thread_of(t, (pid_t)id)) thread_add(t, (pid_t)id);
		e->kind = TARGET_THREAD, e->thread = (uint32_t)id;
		return false;   /* th stays stopped: the caller lets it go */
	}
	struct user_regs_struct r;
	if (event == PTRACE_EVENT_STOP) {   /* asked for, a new thread's first, or a group stop the program was sent */
		/* stopped as it ran a trap of this run, or its step, before the SIGTRAP came: back onto the trap; a step
		   halted is a halt.  Either way that SIGTRAP is eaten when it comes. */
		bool back = regs_of(th->id, &r) && trap_of_run(t, r.rip - 1);
		if ((back || th->id == t->step) && sig_in(th->id, "SigPnd:", SIGTRAP))
			th->eat = !back || (r.rip -= 1, ptrace(PTRACE_SETREGS, th->id, 0, &r) == 0);
		return false;
	}
	if (event) return false;   /* exec: a program that runs another in its place goes on */
	siginfo_t si;
	if (!regs_of(th->id, &r) || ptrace(PTRACE_GETSIGINFO, th->id, 0, &si)) return false;
	if (sig == SIGTRAP && th->eat) return th->eat = false;
	e->addr = r.rip;
	/* one instruction done: TRAP_TRACE, or after a syscall TRAP_BRKPT or TRAP_UNK by kernel version (no int3, not sent) */
	if (sig == SIGTRAP && si.si_code > 0 && si.si_code != SI_KERNEL) {
		e->kind = th->id == t->step ? TARGET_STEP : TARGET_LATE;
		return true;
	}
	if (sig == SIGTRAP && si.si_code == SI_KERNEL) {   /* an int3 ran: rip is the byte after it */
		uint8_t own = 0;
		e->addr = r.rip - 1;
		if (trap_of_run(t, e->addr)) {
			r.rip -= 1;
			e->kind = ptrace(PTRACE_SETREGS, th->id, 0, &r) ? TARGET_LATE : TARGET_TRAP;
		} else if (target_read(t, e->addr, &own, 1) && own == 0xcc) e->kind = TARGET_BREAK, e->addr = r.rip;
		else e->kind = TARGET_LATE;
		return true;
	}
	e->kind = TARGET_EXCEPTION, e->code = (uint64_t)sig, e->unhandled = !sig_in(t->pid, "SigCgt:", sig);
	th->sig = sig;   /* the program gets it when it runs on, unless swallowed */
	return true;
}

/* Every thread of /proc/pid/task not yet known: seized, or already ours (begun by one of ours, its clone event not
   yet waited for; or, the program ending, gone before it was); true if any */
static bool scan(Target *t)
{
	char f[64];
	bool more = false;
	snprintf(f, sizeof f, "/proc/%d/task", (int)t->pid);
	DIR *d = opendir(f);
	for (struct dirent *de; d && (de = readdir(d)); ) {
		pid_t id = (pid_t)atoi(de->d_name);
		if (id > 0 && !thread_of(t, id) && (!ptrace(PTRACE_SEIZE, id, 0, (void *)(intptr_t)(OPTIONS & ~PTRACE_O_EXITKILL)) || errno == EPERM))
			thread_add(t, id), more = true;
	}
	if (d) closedir(d);
	return more;
}

/* Every thread stopped, the one that stopped first (`by`) aside: interrupted, then each waited for. A thread on one
   of this run's traps goes back onto it, and a step that ends meanwhile is the halt (the interrupt comes after it
   runs on, and is let go then); any other stop is kept for the next waits, and so is a thread that begins or ends
   meanwhile. */
static void stop_all(Target *t)
{
	for (bool more = true; more; ) {   /* again for a thread begun meanwhile */
		more = scan(t);
		for (uint32_t i = 0; i < t->thread_count; i += 1)
			if (!t->threads[i].stopped) ptrace(PTRACE_INTERRUPT, t->threads[i].id, 0, 0), more = true;
		/* the program's first thread (index 0) last: its end is told only once every other thread's has been */
		for (uint32_t i = t->thread_count; i-- > 0; ) {
			Thread *th = &t->threads[i];
			int st;
			TargetEvent e;
			if (th->stopped) continue;
			if (waitpid(th->id, &st, __WALL) != th->id) {
				if (errno == EINTR) i += 1;
				else *th = t->threads[--t->thread_count];
				continue;
			}
			bool stop = status(t, th, st, &e);
			if (e.kind != TARGET_TRAP && e.kind != TARGET_STEP && (stop || e.kind != TARGET_RUNNING)) keep(t, e);
		}
	}
}

/* The stop: every thread stopped, the traps out */
static void stop(Target *t)
{
	stop_all(t);
	traps_out(t);
}

/* The lowest mapping of the program's file, where its ELF header is, from /proc/pid/maps */
static uint64_t image_base(const Target *t)
{
	char f[64], line[4400];
	unsigned long long lo = 0, at = 0, base = 0;
	snprintf(f, sizeof f, "/proc/%d/maps", (int)t->pid);
	FILE *m = fopen(f, "r");
	while (m && fgets(line, sizeof line, m)) {
		int n = 0;
		if (sscanf(line, "%llx-%*x %*s %llx %*s %*s %n", &lo, &at, &n) >= 2 && n && !at && !strncmp(line + n, t->path, strlen(t->path)) && !base) base = lo;
	}
	if (m) fclose(m);
	return base;
}

/* Seizes and stops every thread of t->pid, the program's own first */
static bool seize_all(Target *t)
{
	if (ptrace(PTRACE_SEIZE, t->pid, 0, (void *)(intptr_t)(OPTIONS & ~PTRACE_O_EXITKILL))) return false;
	thread_add(t, t->pid);
	stop_all(t);
	t->kept_count = 0;   /* what was running before the debugger came is no event of it */
	return t->thread_count > 0;
}

/* Started: the child stops itself, is seized, and is let go up to its exec, where it is stopped before the
   program's first instruction.  command_line is split as the shell would, without running anything (wordexp). */
Target *target_open(const char *command_line, uint32_t pid, TargetEvent *first)
{
	Target *t = calloc(1, sizeof *t);
	if (!t) abort();
	*t = (Target){.attached = !command_line, .pid = (pid_t)pid, .mem = -1};
	wordexp_t w = {0};
	if (command_line) {
		int bad = wordexp(command_line, &w, WRDE_NOCMD);
		if (bad || !w.we_wordc) {
			if (!bad) wordfree(&w);
			free(t);
			return NULL;
		}
		if (!(t->pid = fork())) {
			raise(SIGSTOP);
			execvp(w.we_wordv[0], w.we_wordv);
			_exit(127);
		}
		wordfree(&w);
		int st;
		if (t->pid < 0 || waitpid(t->pid, &st, WUNTRACED) != t->pid || ptrace(PTRACE_SEIZE, t->pid, 0, (void *)(intptr_t)OPTIONS)) {
			if (t->pid > 0) kill(t->pid, SIGKILL), waitpid(t->pid, &st, 0);
			free(t);
			return NULL;
		}
		Thread *th = thread_add(t, t->pid);
		kill(t->pid, SIGCONT);
		for (;;) {   /* its stop and SIGCONT, up to the exec */
			if (waitpid(t->pid, &st, __WALL) != t->pid || !WIFSTOPPED(st)) { free(t->threads), free(t); return NULL; }
			th->stopped = true;
			if (st >> 16 == PTRACE_EVENT_EXEC) break;
			go(t, th);
		}
	} else if (!seize_all(t)) {
		free(t->threads), free(t);
		return NULL;
	}
	char f[64];
	snprintf(f, sizeof f, "/proc/%d/exe", (int)t->pid);
	ssize_t n = readlink(f, t->path, sizeof t->path - 1);
	t->path[n > 0 ? n : 0] = 0;
	snprintf(f, sizeof f, "/proc/%d/mem", (int)t->pid);
	t->mem = open(f, O_RDWR | O_CLOEXEC);
	*first = (TargetEvent){.kind = TARGET_MODULE, .thread = (uint32_t)t->pid, .addr = image_base(t), .text = t->path};
	return t;
}

bool target_read(Target *t, uint64_t addr, void *bytes, uint32_t n) { return pread(t->mem, bytes, n, (off_t)addr) == (ssize_t)n; }

bool target_write(Target *t, uint64_t addr, const void *bytes, uint32_t n) { return pwrite(t->mem, bytes, n, (off_t)addr) == (ssize_t)n; }

uint32_t target_threads(const Target *t, uint32_t *ids, uint32_t room)
{
	uint32_t n = 0;
	for (; n < room && n < t->thread_count; n += 1) ids[n] = (uint32_t)t->threads[n].id;
	return n;
}

bool target_regs(Target *t, uint32_t thread, TargetRegs *regs)
{
	struct user_regs_struct r;
	if (!thread_of(t, (pid_t)thread) || !regs_of((pid_t)thread, &r)) return false;
	const unsigned long long gp[16] = {r.rax, r.rcx, r.rdx, r.rbx, r.rsp, r.rbp, r.rsi, r.rdi, r.r8, r.r9, r.r10, r.r11, r.r12, r.r13, r.r14, r.r15};
	for (int i = 0; i < 16; i += 1) regs->gp[i] = gp[i];
	regs->rip = r.rip, regs->rflags = r.eflags;
	return true;
}

bool target_goto(Target *t, uint32_t thread, uint64_t rip)
{
	struct user_regs_struct r;
	if (!thread_of(t, (pid_t)thread) || !regs_of((pid_t)thread, &r) || r.rip == rip) return false;
	r.rip = rip;
	return ptrace(PTRACE_SETREGS, (pid_t)thread, 0, &r) == 0;
}

/* All own bytes are read before any trap is written, so an address named twice keeps its own byte.  With a stop
   kept from the last one, nothing runs: the next wait answers it. */
void target_resume(Target *t, const uint64_t *traps, uint32_t count, uint32_t step_thread)
{
	traps_in(t, traps, count);
	t->step = (pid_t)step_thread;
	for (uint32_t i = 0; i < t->kept_count; i += 1) if (t->kept[i].kind >= TARGET_TRAP) return;
	for (uint32_t i = 0; i < t->thread_count; i += 1)
		if (t->threads[i].stopped && (!step_thread || t->threads[i].id == t->step)) go(t, &t->threads[i]);
}

void target_swallow(Target *t)
{
	Thread *th = thread_of(t, t->told);
	if (th) th->sig = 0;
}

static long long now_ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

/* Each thread asked in turn (waitpid of one id: the editor's own children are its loop's), 1 ms apart */
bool target_wait(Target *t, uint32_t ms, TargetEvent *out)
{
	*out = (TargetEvent){.kind = TARGET_RUNNING};
	for (long long end = now_ms() + ms; ; nanosleep(&(struct timespec){0, 1000000}, NULL)) {
		if (t->kept_count) {
			*out = t->kept[0];
			memmove(t->kept, t->kept + 1, --t->kept_count * sizeof *t->kept);
			if (out->kind < TARGET_TRAP) return false;
			if (out->kind != TARGET_EXIT) stop(t);
			return t->told = (pid_t)out->thread, true;
		}
		for (uint32_t i = 0; i < t->thread_count; i += 1) {
			Thread *th = &t->threads[i];
			int st;
			if (th->stopped || waitpid(th->id, &st, __WALL | WNOHANG) != th->id) continue;
			pid_t id = th->id;
			if (status(t, th, st, out)) {
				if (out->kind != TARGET_EXIT) stop(t);
				return t->told = (pid_t)out->thread, true;
			}
			/* the maker of a thread, a thread's first stop, a stop asked for in an earlier run: it runs on,
			   unless another thread is being stepped (a new one is held then, as on Windows) */
			if ((th = thread_of(t, id)) && th->stopped && (!t->step || id == t->step)) go(t, th);
			if (out->kind != TARGET_RUNNING) return false;
		}
		if (now_ms() >= end) return false;
	}
}

void target_halt(Target *t) { stop(t); }

void target_close(Target *t)
{
	if (t->pid && !t->attached) {
		kill(t->pid, SIGKILL);
		scan(t);
		for (uint32_t i = t->thread_count; i-- > 0; ) {   /* the first thread last, as in stop_all */
			pid_t id = t->threads[i].id;
			int st;
			while (waitpid(id, &st, __WALL) == id && !WIFEXITED(st) && !WIFSIGNALED(st)) {}
		}
	} else if (t->pid) {   /* attached: the program runs on without the debugger, the traps out */
		stop(t);
		/* a SIGTRAP still to be eaten is taken first: once let go with it, the program would die of it */
		for (uint32_t i = 0; i < t->thread_count; i += 1) {
			Thread *th = &t->threads[i];
			pid_t id = th->id;
			int st;
			TargetEvent e;
			while (th->eat && (go(t, th), waitpid(id, &st, __WALL) == id) && !status(t, th, st, &e)) {}
		}
		/* a thread let go may end the program before the others are: each that is ending then is waited for, as its
		   tracer must */
		for (uint32_t i = 0; i < t->thread_count; i += 1) {
			pid_t id = t->threads[i].id;
			int st;
			if (ptrace(PTRACE_DETACH, id, 0, (void *)(intptr_t)t->threads[i].sig))
				while (waitpid(id, &st, __WALL) == id && WIFSTOPPED(st) && ptrace(PTRACE_DETACH, id, 0, 0)) {}
		}
	}
	if (t->mem >= 0) close(t->mem);
	free(t->threads), free(t->traps), free(t);
}
#endif
