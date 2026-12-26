/* requirements (design/FEATURES.md): F4.15 */
/* Process control on Linux (src/debug/engine/target.c, ptrace behind target.h) under stress, as
   src/debug/check/stress_target.c does it on Windows: random runs of a program (spin, below, built
   here) with random traps, single steps (some halted at once), halts after random waits, started and
   attached.  After every stop: the program's own bytes are back (Clean), the program's file came with
   its path and its ELF header where the first event says, a trap stop stands on its trap with the
   function's argument in rdi (Reported), no thread stands behind a trap byte and no trap event comes
   late (Linux tells each thread's stop with its own siginfo: target.c puts a thread found on a trap
   back onto it), nothing moves, a step moved no other thread, no signal but the one the program
   raises and handles itself and no exit ever comes, and a thread that went on from behind a trap
   byte would run a torn instruction and fault (Whole).  At the end every thread has got somewhere,
   every kind of stop has happened, the program has handled each of its signals, and, told to quit
   by a write to its memory, it ends with its exit code.  usage: test_debug_target [rounds] [seed] */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include "check.h"
#include "../src/debug/engine/target.h"

/* counts[i] += n, written out so that the first instruction torn by a trap byte does harm (Whole) */
static const char spin[] =
	"#include <pthread.h>\n#include <signal.h>\n#include <stdio.h>\n#include <unistd.h>\n"
	"volatile long long counts[5], handled; volatile int quit;\n"
	"#define ADDER(name, n) void name(long long i); __asm__(\".text\\n\" #name \": lea counts(%rip), %rax\\n addq $\" #n \", (%rax,%rdi,8)\\n ret\\n\");\n"
	"ADDER(first, 1) ADDER(second, 2) ADDER(third, 3)\n"
	"static void *worker(void *a) { for (;;) first((long)a), second((long)a), third((long)a); }\n"
	"static void *brief(void *a) { third((long)a); return 0; }\n"
	"static void on(int s) { (void)s; handled += 1; }\n"
	"int main(int argc, char **argv) {\n"
	"  alarm(120);\n"   /* a failed test leaves no program spinning */
	"  signal(SIGUSR1, on);\n"
	"  FILE *f = fopen(argv[1], \"w\");\n"
	"  fprintf(f, \"spin %p %p %p %p %p %p\\n\", (void *)first, (void *)second, (void *)third, (void *)counts, (void *)&quit, (void *)&handled);\n"
	"  fclose(f);\n"
	"  pthread_t t;\n"
	"  for (long i = 0; i < 3; i += 1) pthread_create(&t, 0, worker, (void *)i);\n"
	"  for (int n = 0; !quit; n += 1) {\n"
	"    if (n % 8 == 7) raise(SIGUSR1);\n"
	"    for (int i = 0; i < 100000; i += 1) first(3), second(3);\n"
	"    pthread_create(&t, 0, brief, (void *)4), pthread_join(t, 0);\n"
	"  }\n"
	"  return argc == 2 ? 7 : 1;\n"
	"}\n";

/* the cases' program: prog <case> [...] (built -no-pie: the test finds its functions with nm) */
static const char prog[] =
	"#define _GNU_SOURCE\n#include <pthread.h>\n#include <signal.h>\n#include <stdio.h>\n#include <string.h>\n#include <unistd.h>\n#include <sys/prctl.h>\n#include <sys/wait.h>\n"
	"volatile long long ticks;\n"
	"__attribute__((noinline)) void work(void) { ticks += 1; __asm__(\"\"); }\n"
	"static void *spin(void *a) { (void)a; for (;;) work(); }\n"
	"static void *nap(void *a) { (void)a; for (;;) pause(); }\n"
	"static void on(int s) { (void)s; }\n"
	"static void quit(int s) { (void)s; _exit(6); }\n"
	/* each register its number in the encoding's order (rsp aside), the carry flag set, then int3 and int 3 (CD 03) */
	"void marks(void); __asm__(\".text\\nmarks: push %rbx\\n push %rbp\\n push %r12\\n push %r13\\n push %r14\\n push %r15\\n"
	" mov $1, %eax\\n mov $2, %ecx\\n mov $3, %edx\\n mov $4, %ebx\\n mov $6, %ebp\\n mov $7, %esi\\n mov $8, %edi\\n"
	" mov $9, %r8d\\n mov $10, %r9d\\n mov $11, %r10d\\n mov $12, %r11d\\n mov $13, %r12d\\n mov $14, %r13d\\n mov $15, %r14d\\n mov $16, %r15d\\n"
	" stc\\n int3\\n .byte 0xcd, 0x03\\n pop %r15\\n pop %r14\\n pop %r13\\n pop %r12\\n pop %rbp\\n pop %rbx\\n ret\\n\");\n"
	"void leave(void); __asm__(\".text\\nleave: mov $60, %eax\\n mov $4, %edi\\n syscall\\n\");\n"
	"int main(int argc, char **argv) {\n"
	"  alarm(120);\n"   /* a failed test leaves no program spinning */
	"  const char *c = argv[1];\n"
	"  pthread_t t;\n"
	"  if (!strcmp(c, \"marks\")) return marks(), 5;\n"
	"  if (!strcmp(c, \"loop\")) for (;;) work();\n"
	"  if (!strcmp(c, \"term\")) raise(SIGTERM);\n"
	"  if (!strcmp(c, \"stop\")) return raise(SIGSTOP), 8;\n"
	/* attached apart, it is not the debugger's child: Yama's ptrace_scope 1 (Ubuntu, CI) refuses that unless the program allows it */
	"  if (!strcmp(c, \"leader\")) prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY), pthread_create(&t, 0, spin, 0), pthread_exit(0);\n"
	"  if (!strcmp(c, \"many\") || !strcmp(c, \"quit\")) {\n"
	"    signal(SIGUSR1, c[0] == 'm' ? on : quit);\n"
	"    for (int i = 0; i < 12; i += 1) pthread_create(&t, 0, nap, 0);\n"
	"    for (;;) pause();\n"
	"  }\n"
	"  if (!strcmp(c, \"fork\") || !strcmp(c, \"vfork\")) {\n"
	"    int st = 0;\n"
	"    pid_t k = c[0] == 'f' ? fork() : vfork();\n"
	"    if (!k) work(), execl(argv[0], argv[0], \"nap\", (char *)0), _exit(1);\n"
	"    work(), waitpid(k, &st, 0);\n"
	"    return WIFSIGNALED(st) ? 100 + WTERMSIG(st) : WEXITSTATUS(st) - 2;\n"
	"  }\n"
	"  if (!strcmp(c, \"exec\")) execl(argv[0], argv[0], \"loop\", (char *)0);\n"
	"  if (!strcmp(c, \"nap\")) return usleep(200000), 2;\n"
	"  if (!strcmp(c, \"ignore\")) return signal(SIGUSR2, SIG_IGN), raise(SIGUSR2), 2;\n"
	"  if (!strcmp(c, \"pipe\")) { struct sigaction sa; sigaction(SIGPIPE, 0, &sa); return sa.sa_handler == SIG_IGN ? 9 : 0; }\n"
	"  return argc;\n"
	"}\n";

static long long ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

#define FAIL(...) do { printf("test_debug_target: round %u: ", round), printf(__VA_ARGS__), printf("\n"), fflush(stdout); return 1; } while (0)   /* flushed: the sanitizer's leak report ends the process before exit() does */

static int stress(const char *exe, const char *where, uint32_t rounds, int attach)
{
	uint32_t round = 0, seen[TARGET_EXIT + 1] = {0}, halts = 0, live[64], lives = 0;
	char line[300];
	snprintf(line, sizeof line, "%s %s", exe, where);
	remove(where);
	Target *t;
	TargetEvent image = {0};
	pid_t pid = 0;
	if (attach) {   /* started on its own, and let get going */
		if (!(pid = fork())) execl(exe, exe, where, (char *)0), _exit(127);
		for (int i = 0; i < 500 && access(where, R_OK); i += 1) usleep(10000);
		usleep(100000);
		t = target_open(NULL, (uint32_t)pid, &image);
	} else t = target_open(line, 0, &image);
	char elf[4];
	if (!t) FAIL("cannot open the target");
	if (image.kind != TARGET_MODULE || strcmp(image.text, exe) || !target_read(t, image.addr, elf, 4) || memcmp(elf, "\177ELF", 4))
		FAIL("the program is not where the first event says (%s at %llx)", image.text, (unsigned long long)image.addr);
	unsigned long long fn[3] = {0}, counts = 0, quit = 0, handled = 0;
	uint32_t raised = 0, swallowed = 0;
	uint64_t traps[4];
	uint8_t own[3], now[3];
	long long before[5], after[5], first[5], base = 0;
	TargetEvent e = {.kind = TARGET_RUNNING};
	int mover = 0;
	int known = 0;   /* the program has said where its functions are, and a stop without traps has shown their bytes */
	for (; round < rounds; round += 1) {
		uint32_t trap_count = 0, step = (e.kind == TARGET_TRAP || e.kind == TARGET_STEP) && rnd(3) == 0 ? e.thread : 0;
		int rush = step && rnd(8) == 0;
		for (int i = 0; i < 3; i += 1) if (known && !step && rnd(3) == 0) traps[trap_count++] = fn[i];
		if (trap_count && rnd(8) == 0) traps[trap_count] = traps[0], trap_count += 1;
		target_resume(t, traps, trap_count, step);
		int stopped = 0;
		for (long long start = ms(), halt_after = rnd(4); !stopped;) {
			stopped = target_wait(t, rush ? 0 : rnd(3), &e);
			seen[e.kind] += 1;
			if (e.kind == TARGET_LATE) FAIL("a trap event came late");
			if (e.kind == TARGET_THREAD && lives < 64) live[lives++] = e.thread;
			for (uint32_t i = 0; e.kind == TARGET_THREAD_GONE && i < lives; i += 1) if (live[i] == e.thread) live[i--] = live[--lives];
			if (stopped || (step && !rush) || (!rush && ms() - start < halt_after)) {
				if (ms() - start > 20000) FAIL("no stop in 20 s (step of thread %u)", step);
				continue;
			}
			if (!target_halt(t)) FAIL("a halt said it did none");
			halts += 1, e.kind = TARGET_RUNNING;
			break;
		}
		/* every other signal swallowed: it never reaches the program (and is not counted) */
		if (e.kind == TARGET_EXCEPTION && e.code == SIGUSR1 && swallowed < raised) target_swallow(t), e.kind = TARGET_RUNNING, swallowed += 1;
		raised += e.kind == TARGET_EXCEPTION && e.code == SIGUSR1;
		if ((e.kind == TARGET_EXCEPTION && (e.code != SIGUSR1 || e.unhandled)) || e.kind == TARGET_EXIT || e.kind == TARGET_BREAK)
			FAIL("event %d code %llu at %llx", e.kind, (unsigned long long)e.code, (unsigned long long)e.addr);
		TargetRegs regs;
		if (e.kind == TARGET_TRAP) {
			int mine = 0;
			for (uint32_t i = 0; i < trap_count; i += 1) mine = mine || traps[i] == e.addr;
			if (!mine || !target_regs(t, e.thread, &regs) || regs.rip != e.addr || regs.gp[7] > 4 || regs.gp[4] % 8 != 0 || regs.gp[4] == 0)
				FAIL("a trap stop at %llx is not on a trap of this run with its argument in rdi", (unsigned long long)e.addr);
			mover = (int)regs.gp[7];
		}
		if (e.kind == TARGET_STEP && e.thread != step) FAIL("a step of thread %u was not asked for", e.thread);
		uint32_t ids[70], n = target_threads(t, ids, 70);
		for (uint32_t i = 0; i < n; i += 1)
			for (uint32_t k = 0; k < trap_count; k += 1)
				if (target_regs(t, ids[i], &regs) && regs.rip == traps[k] + 1) FAIL("thread %u stands behind a trap byte", ids[i]);
		if (!fn[0]) {
			FILE *f = fopen(where, "r");
			if (!f || !fgets(line, sizeof line, f) || sscanf(line, "spin %llx %llx %llx %llx %llx %llx", &fn[0], &fn[1], &fn[2], &counts, &quit, &handled) != 6) fn[0] = 0;
			if (f) fclose(f);
			continue;   /* this stop may have had traps of no run */
		}
		if (!target_read(t, fn[0], now, 1) || !target_read(t, fn[1], now + 1, 1) || !target_read(t, fn[2], now + 2, 1) || !target_read(t, counts, before, sizeof before)) FAIL("cannot read the target");
		if (!known) {
			/* base is read on a signal of the program's: only main raises them, one after the other, so every
			   earlier one is handled; at any other stop one may be in its handler, not yet counted */
			if (e.kind != TARGET_EXCEPTION) continue;
			if (!target_read(t, handled, &base, sizeof base)) FAIL("cannot read the target");
			memcpy(own, now, 3), memcpy(first, before, sizeof first), known = 1, raised = 1;
		}
		if (memcmp(own, now, 3) != 0) FAIL("a trap byte is in memory while stopped");
		for (int i = 0; step && i < 5; i += 1)
			if (before[i] != after[i] && (i != mover || before[i] - after[i] > 3)) FAIL("other threads ran during a step: counter %d went from %lld to %lld", i, after[i], before[i]);
		if (round % 16 == 0) usleep(2000);
		if (!target_read(t, counts, after, sizeof after) || memcmp(before, after, sizeof after) != 0) FAIL("the target moves while stopped");
	}
	for (int i = 0; i < 5; i += 1) if (!known || after[i] <= first[i]) FAIL("thread %d of the target got nowhere", i);
	if (!seen[TARGET_TRAP] || !seen[TARGET_STEP] || !halts || !seen[TARGET_THREAD] || !seen[TARGET_THREAD_GONE] || !raised) FAIL("a kind of event never came");
	/* two signals at once: the second, met while the target stops for the first, is kept and told by the next wait
	   before anything runs, and swallowing the first leaves it be; every other round it goes to the program (and is
	   counted with the others at the end).  The signal the rounds' last stop stands on is swallowed first. */
	if (e.kind == TARGET_EXCEPTION) target_swallow(t), raised -= 1;
	long long h1;   /* counted from base: a signal given in the rounds may still be on its way (its thread stepped since, or not yet run) */
	uint32_t given = 0;
	for (int i = 0; i < 100; i += 1) {
		uint32_t ids[70], n = target_threads(t, ids, 70), got = 0, sent = 0;   /* sent while stopped: both are there as the threads run */
		for (uint32_t k = 0; k < 2 && k < n; k += 1) sent += syscall(SYS_tgkill, (int)image.thread, (int)ids[k], SIGUSR1) == 0;
		target_resume(t, NULL, 0, 0);
		nanosleep(&(struct timespec){0, 20000000}, NULL);   /* both threads stand on their signals before the wait stops the rest */
		while (got < sent) {
			if (!target_wait(t, 1000, &e)) {
				if (e.kind != TARGET_RUNNING) continue;   /* a thread begun or ended */
				if (!got) FAIL("no stop for a signal sent");
				target_halt(t);
				break;
			}
			if (e.kind == TARGET_EXCEPTION && e.code == SIGUSR1 && (got += 1) == 2 && i % 2) given += 1;
			else if (e.kind == TARGET_EXCEPTION && e.code == SIGUSR1) target_swallow(t);
			else if (e.kind == TARGET_EXCEPTION || e.kind == TARGET_EXIT || e.kind == TARGET_LATE) FAIL("event %d while signalled", e.kind);
			if (got < sent) target_resume(t, NULL, 0, 0);
		}
		if (!target_read(t, handled, &h1, sizeof h1) || h1 - base > raised + given) FAIL("a swallowed signal was handled");
	}
	raised += given, e.kind = TARGET_RUNNING;
	/* steps halted at once, which the rounds meet rarely: a step's SIGTRAP may come after the halt, and is no event */
	for (int i = 0; i < 1000; i += 1) {
		uint32_t ids[70], n = target_threads(t, ids, 70);
		target_resume(t, NULL, 0, ids[rnd(n)]);
		target_halt(t);
		target_resume(t, NULL, 0, 0);
		if (!target_wait(t, rnd(2), &e)) target_halt(t), e.kind = TARGET_RUNNING;
		if (e.kind == TARGET_LATE || e.kind == TARGET_STEP || (e.kind == TARGET_EXCEPTION && e.code != SIGUSR1) || e.kind == TARGET_EXIT)
			FAIL("after a halted step: event %d code %llu", e.kind, (unsigned long long)e.code);
		raised += e.kind == TARGET_EXCEPTION;
	}
	/* halts as the threads run onto the traps, which the rounds meet rarely: a thread stopped by the halt after
	   its trap byte ran, its SIGTRAP not yet taken, is put back onto the trap, never left behind it */
	uint64_t all[3] = { fn[0], fn[1], fn[2] };
	for (int i = 0; i < 3000; i += 1) {
		target_resume(t, all, 3, 0);
		for (volatile int spin = (int)rnd(2000); spin > 0; spin -= 1) {}
		if (!target_wait(t, 0, &e)) target_halt(t), e.kind = TARGET_RUNNING;
		if (e.kind == TARGET_LATE || e.kind == TARGET_STEP || (e.kind == TARGET_EXCEPTION && e.code != SIGUSR1) || e.kind == TARGET_EXIT)
			FAIL("halted on the traps: event %d code %llu", e.kind, (unsigned long long)e.code);
		raised += e.kind == TARGET_EXCEPTION;
		uint32_t ids[70], n = target_threads(t, ids, 70);
		TargetRegs regs;
		for (uint32_t k = 0; k < n; k += 1)
			for (int j = 0; j < 3; j += 1)
				if (target_regs(t, ids[k], &regs) && regs.rip == all[j] + 1) FAIL("halted on the traps: thread %u stands behind a trap byte", ids[k]);
	}
	/* a signal the target stands on is still to be handled: the program runs on until none is on its way */
	long long did = 0;
	for (int more = 0; more < 200; more += 1) {
		if (!target_read(t, handled, &did, sizeof did)) FAIL("cannot read the target");
		if (did - base == raised - (e.kind == TARGET_EXCEPTION)) break;
		target_resume(t, NULL, 0, 0);
		if (target_wait(t, 5, &e)) raised += e.kind == TARGET_EXCEPTION; else target_halt(t), e.kind = TARGET_RUNNING;
	}
	if (did - base != raised - (e.kind == TARGET_EXCEPTION)) FAIL("the program handled %lld of its %u signals", did - base, raised);
	if (attach) {   /* the debugger goes while the program runs on its traps; it runs on without them, and quits when told (as its parent) */
		int st, one = 1;
		target_resume(t, all, 3, 0);
		target_close(t);
		snprintf(line, sizeof line, "/proc/%d/mem", (int)pid);
		FILE *m = fopen(line, "r+");
		if (!m || fseek(m, (long)quit, SEEK_SET) || fwrite(&one, sizeof one, 1, m) != 1 || fclose(m)) FAIL("cannot tell it to quit");
		if (waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 7) FAIL("attached, it did not run on to its end");
	} else {
		if (!target_write(t, quit, &(int){1}, sizeof(int))) FAIL("cannot write the target");
		for (long long start = ms(); e.kind != TARGET_EXIT;) {
			target_resume(t, NULL, 0, 0);
			while (!target_wait(t, 100, &e)) if (ms() - start > 20000) FAIL("it does not quit");
			if (e.kind != TARGET_EXIT && !(e.kind == TARGET_EXCEPTION && e.code == SIGUSR1)) FAIL("event %d while it quits", e.kind);
		}
		if (e.code != 7) FAIL("exit code %llu", (unsigned long long)e.code);
		target_close(t);
	}
	printf("test_debug_target: %s, %u rounds: %u trap stops, %u steps, %u halts, %u threads begun, %u ended, %u signals handled by the program\n",
	       attach ? "attached" : "started", round, seen[TARGET_TRAP], seen[TARGET_STEP], halts, seen[TARGET_THREAD], seen[TARGET_THREAD_GONE], raised);
	return 0;
}

static char exe2[64];

/* prog's function `name`, from nm's list */
static uint64_t sym(const char *name)
{
	char line[300], n[64];
	unsigned long long at = 0, found = 0;
	snprintf(line, sizeof line, "nm %s", exe2);
	FILE *p = popen(line, "r");
	while (p && fgets(line, sizeof line, p)) if (sscanf(line, "%llx %*s %63s", &at, n) == 2 && !strcmp(n, name)) found = at;
	if (p) pclose(p);
	return found;
}

/* prog started with words after it */
static Target *started(const char *words, TargetEvent *first)
{
	char line[300];
	snprintf(line, sizeof line, "%s %s", exe2, words);
	Target *t = target_open(line, 0, first);
	CHECK(t);
	return t;
}

/* Runs on (giving the program every signal) until a stop of kind `kind` or the end; the stop's event */
static TargetEvent run_to(Target *t, int kind)
{
	TargetEvent e = {0};
	for (long long start = ms(); e.kind != kind && e.kind != TARGET_EXIT; ) {
		target_resume(t, NULL, 0, 0);
		while (!target_wait(t, 100, &e)) CHECK(ms() - start < 5000);
	}
	return e;
}

/* Lets it run for `span` ms: no stop comes */
static void idle(Target *t, long long span)
{
	TargetEvent e;
	target_resume(t, NULL, 0, 0);
	for (long long start = ms(); ms() - start < span; ) CHECK(!target_wait(t, 10, &e));
}

/* prog started on its own, not as the debugger's: the test's child, or (apart) nobody's here */
static pid_t alone(const char *c, int apart)
{
	int p[2];
	pid_t pid;
	CHECK(!pipe(p));
	if (!(pid = fork())) {
		if (apart && fork()) _exit(0);
		pid = getpid();
		if (write(p[1], &pid, sizeof pid) == sizeof pid) execl(exe2, exe2, c, (char *)0);
		_exit(127);
	}
	if (apart) waitpid(pid, NULL, 0);
	CHECK(read(p[0], &pid, sizeof pid) == sizeof pid);
	close(p[0]), close(p[1]);
	usleep(100000);
	return pid;
}

/* prog started with words after it, run to its end: its exit code */
static uint64_t exit_of(const char *words)
{
	TargetEvent first;
	Target *t = started(words, &first);
	uint64_t code = run_to(t, TARGET_EXIT).code;
	target_close(t);
	return code;
}

static int ended(pid_t pid)
{
	int st;
	return waitpid(pid, &st, 0) == pid && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* What the stress does not meet, one case each */
static void cases(void)
{
	TargetEvent e, first;
	TargetRegs r;
	uint8_t b;
	uint32_t ids[16];
	/* the program's own breakpoints, CC and CD 03: TARGET_BREAK after each, every register as the program set it */
	Target *t = started("marks", &first);
	e = run_to(t, TARGET_BREAK);
	CHECK(e.kind == TARGET_BREAK && target_regs(t, e.thread, &r) && e.addr == r.rip);
	for (int i = 0; i < 16; i += 1) CHECK(i == 4 || r.gp[i] == (uint64_t)i + 1);
	CHECK((r.rflags & 3) == 3);   /* the carry, and the bit that is always set */
	CHECK(!target_read(t, 0, &b, 1));   /* no memory there */
	target_resume(t, NULL, 0, 0);
	while (!target_wait(t, 100, &e)) {}
	CHECK(e.kind == TARGET_BREAK && target_regs(t, e.thread, &r) && e.addr == r.rip && target_read(t, e.addr - 2, &b, 1) && b == 0xcd);
	CHECK(run_to(t, TARGET_EXIT).code == 5);
	target_close(t);
	/* a signal it does not handle: unhandled, where it was raised; given, the program ends of it */
	t = started("term", &first);
	e = run_to(t, TARGET_EXCEPTION);
	CHECK(e.code == SIGTERM && e.unhandled && target_regs(t, e.thread, &r) && e.addr == r.rip && e.addr);
	CHECK(run_to(t, TARGET_EXIT).code == 128 + SIGTERM);
	target_close(t);
	t = started("ignore", &first);   /* one it ignores is none either */
	e = run_to(t, TARGET_EXCEPTION);
	CHECK(e.code == SIGUSR2 && !e.unhandled && run_to(t, TARGET_EXIT).code == 2);
	target_close(t);
	/* sent SIGSTOP, it stops and stays so (not unhandled: it is no end) until SIGCONT */
	t = started("stop", &first);
	e = run_to(t, TARGET_EXCEPTION);
	CHECK(e.code == SIGSTOP && !e.unhandled);
	idle(t, 300);
	kill((pid_t)first.thread, SIGCONT);
	CHECK(run_to(t, TARGET_EXIT).code == 8);
	target_close(t);
	/* set where it runs on: at leave(), which ends it with 4; and target_close ends a program that runs */
	t = started("loop", &first);
	idle(t, 50);
	target_halt(t);
	CHECK(target_goto(t, first.thread, sym("leave")) && !target_goto(t, first.thread, sym("leave")));
	CHECK(run_to(t, TARGET_EXIT).code == 4);
	target_close(t);
	t = started("loop", &first);
	idle(t, 50);
	target_close(t);
	CHECK(kill((pid_t)first.thread, 0) && errno == ESRCH);
	/* the first thread has ended while another runs on: it halts, and the other is its one thread; attached alike */
	t = started("leader", &first);
	idle(t, 100);
	target_halt(t);
	CHECK(target_threads(t, ids, 16) == 1 && ids[0] != first.thread && target_regs(t, ids[0], &r));
	CHECK(target_goto(t, ids[0], sym("leave")) && run_to(t, TARGET_EXIT).code == 4);
	target_close(t);
	for (int detach = 0; detach < 2; detach += 1) {   /* its end told by the last thread's: the first's is not the debugger's to wait for */
		pid_t pid = alone("leader", 1);
		CHECK((t = target_open(NULL, (uint32_t)pid, &first)) && target_threads(t, ids, 16) == 1 && ids[0] != (uint32_t)pid);
		idle(t, 50);
		target_halt(t);
		if (!detach) CHECK(target_goto(t, ids[0], sym("leave")) && run_to(t, TARGET_EXIT).code == 4);
		target_close(t), kill(pid, SIGKILL);
	}
	/* thirteen threads: a signal to each is told, each; killed, its end is told after the thirteen threads' */
	t = started("many", &first);
	target_resume(t, NULL, 0, 0);
	while (target_wait(t, 100, &e) || e.kind != TARGET_RUNNING) {}
	target_halt(t);
	uint32_t n = target_threads(t, ids, 16), told = 0;
	CHECK(n == 13);
	for (uint32_t i = 0; i < n; i += 1) syscall(SYS_tgkill, (int)first.thread, (int)ids[i], SIGUSR1);
	for (target_resume(t, NULL, 0, 0); told < n; told += 1) {
		while (!target_wait(t, 1000, &e)) CHECK(e.kind == TARGET_RUNNING);
		CHECK(e.kind == TARGET_EXCEPTION && e.code == SIGUSR1 && !e.unhandled);
		target_resume(t, NULL, 0, 0);
	}
	kill((pid_t)first.thread, SIGKILL);
	target_halt(t);
	CHECK(run_to(t, TARGET_EXIT).code == 128 + SIGKILL);
	target_close(t);
	/* a child it forks, or vforks (sharing its memory), runs work() and then another program, the trap on work()
	   never its; the parent's call stops on it after (back in, for vfork's, once the child is done with the
	   memory, at its exec); SIGCHLD is no end */
	for (int v = 0; v < 2; v += 1) {
		uint64_t work = sym("work");
		uint32_t traps = 0;
		t = started(v ? "vfork" : "fork", &first);
		for (e.kind = TARGET_RUNNING; e.kind != TARGET_EXIT; ) {
			target_resume(t, &work, 1, 0);
			while (!target_wait(t, 100, &e)) {}
			CHECK(e.kind == TARGET_EXIT || (e.kind == TARGET_TRAP && e.addr == work && e.thread == first.thread) || (e.kind == TARGET_EXCEPTION && e.code == SIGCHLD && !e.unhandled));
			if (e.kind == TARGET_TRAP) {   /* off it, as the engine does: one step without the traps */
				target_resume(t, NULL, 0, e.thread), traps += 1;
				while (!target_wait(t, 100, &e)) {}
				CHECK(e.kind == TARGET_STEP);
			}
		}
		CHECK(e.code == 0 && traps == 1);
		target_close(t);
	}
	/* it runs another program in its place: told as the program's file, whose memory then reads */
	t = started("exec", &first);
	target_resume(t, NULL, 0, 0);
	while (!target_wait(t, 100, &e) && e.kind != TARGET_MODULE) {}
	CHECK(e.kind == TARGET_MODULE && !strcmp(e.text, exe2));
	CHECK(!target_wait(t, 50, &e));
	target_halt(t);
	CHECK(target_regs(t, first.thread, &r) && target_read(t, r.rip, &b, 1));
	target_close(t);
	/* attached to a program with threads: they are no events; a signal a thread stands on reaches the program
	   when the debugger goes */
	pid_t pid = alone("quit", 0);
	CHECK((t = target_open(NULL, (uint32_t)pid, &first)));
	target_resume(t, NULL, 0, 0);
	CHECK(!target_wait(t, 100, &e) && e.kind == TARGET_RUNNING);
	kill(pid, SIGUSR1);
	e = run_to(t, TARGET_EXCEPTION);
	CHECK(e.code == SIGUSR1 && !e.unhandled);
	target_close(t);
	CHECK(ended(pid) == 6);
	/* the program runs as alone: SIGPIPE as by default though the debugger ignores it; its words split at blanks,
	   double quotes kept together, nothing expanded */
	signal(SIGPIPE, SIG_IGN);
	CHECK(exit_of("pipe") == 0);
	signal(SIGPIPE, SIG_DFL);
	CHECK(exit_of("args \"a b\" c") == 4 && exit_of("args * a;b (x) $HOME a|b") == 7 && exit_of("args \\\"a b\\\"") == 4);
}

int main(int argc, char **argv)
{
	uint32_t rounds = argc > 1 ? (uint32_t)atoi(argv[1]) : 300;
	unsigned seed = argc > 2 ? (unsigned)atoi(argv[2]) : (unsigned)time(NULL);
	rng += seed;
	printf("test_debug_target: seed %u\n", seed);
	char dir[] = "/tmp/debug_targetXXXXXX", src[64], exe[64], where[64], cc[256];
	CHECK(mkdtemp(dir));
	snprintf(src, sizeof src, "%s/spin.c", dir), snprintf(exe, sizeof exe, "%s/spin", dir), snprintf(where, sizeof where, "%s/where", dir);
	FILE *f = fopen(src, "w");
	CHECK(f && fputs(spin, f) >= 0 && !fclose(f));
	snprintf(cc, sizeof cc, "cc -O1 -pthread -o %s %s", exe, src);
	CHECK(!system(cc));
	snprintf(src, sizeof src, "%s/prog.c", dir), snprintf(exe2, sizeof exe2, "%s/prog", dir);
	CHECK((f = fopen(src, "w")) && fputs(prog, f) >= 0 && !fclose(f));
	snprintf(cc, sizeof cc, "cc -O1 -pthread -no-pie -o %s %s", exe2, src);
	CHECK(!system(cc));
	alarm(60);   /* a hang fails */
	cases();
	alarm(0);
	printf("test_debug_target: cases pass\n");
	int r = stress(exe, where, rounds, 0) || stress(exe, where, rounds / 2, 1);
	/* a command line that names no program, and one that cannot run */
	TargetEvent e;
	CHECK(!target_open("", 0, &e));
	Target *t = target_open("/nonexistent/x", 0, &e);
	if (t) {   /* it starts as a child that then cannot exec: it ends with 127 */
		target_resume(t, NULL, 0, 0);
		while (!target_wait(t, 100, &e)) {}
		CHECK(e.kind == TARGET_EXIT && e.code == 127);
		target_close(t);
	}
	snprintf(cc, sizeof cc, "rm -rf %s", dir);
	CHECK(!system(cc));
	return r;
}
