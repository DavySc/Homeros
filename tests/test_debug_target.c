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


static long long ms(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

#define FAIL(...) do { printf("test_debug_target: round %u: ", round), printf(__VA_ARGS__), printf("\n"); return 1; } while (0)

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
			target_halt(t);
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
			if (!target_read(t, handled, &base, sizeof base)) FAIL("cannot read the target");
			memcpy(own, now, 3), memcpy(first, before, sizeof first), known = 1, raised = e.kind == TARGET_EXCEPTION;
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
	long long h0, h1;
	uint32_t given = 0;
	if (!target_read(t, handled, &h0, sizeof h0)) FAIL("cannot read the target");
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
		if (!target_read(t, handled, &h1, sizeof h1) || h1 - h0 > given) FAIL("a swallowed signal was handled");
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
		uint64_t all[3] = { fn[0], fn[1], fn[2] };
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
