/* Probes of src/debug/engine/target.c on Linux for the review of PR 267: probe <which> <victims>.
   Each prints what it saw; exit 0 = as target.h says, 1 = not, 3 = hung (alarm). */
#define _GNU_SOURCE
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include "../../src/debug/engine/target.h"

static void hung(int s) { (void)s; if (write(1, "HUNG (10 s)\n", 12)) {} _exit(3); }
static long long ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000; }
static const char *names[] = {"RUNNING", "THREAD", "THREAD_GONE", "MODULE", "MODULE_GONE", "OUTPUT", "LATE", "TRAP", "BREAK", "STEP", "HALT", "EXCEPTION", "EXIT"};

/* waits up to `limit` ms for a stop; prints notes */
static bool wait_stop(Target *t, int limit, TargetEvent *e)
{
	for (long long start = ms(); ms() - start < limit; ) {
		bool s = target_wait(t, 10, e);
		if (e->kind != TARGET_RUNNING) printf("  wait: %s %s thread %u addr %llx code %llu unhandled %d\n", s ? "stop" : "note", names[e->kind], e->thread, (unsigned long long)e->addr, (unsigned long long)e->code, e->unhandled);
		if (s) return true;
	}
	return false;
}

/* started on its own with stdout in a pipe: its pid, and where work() is */
static pid_t start(const char *exe, const char *which, unsigned long long *work)
{
	int p[2];
	if (pipe(p)) exit(2);
	pid_t pid = fork();
	if (!pid) { dup2(p[1], 1); close(p[0]); execl(exe, exe, which, (char *)0); _exit(127); }
	close(p[1]);
	char line[64] = {0};
	if (read(p[0], line, sizeof line - 1) <= 0 || sscanf(line, "work %llx", work) != 1) exit(2);
	return pid;
}

int main(int argc, char **argv)
{
	if (argc < 3) return 2;
	const char *which = argv[1], *exe = argv[2];
	char line[600];
	TargetEvent e = {0};
	unsigned long long work = 0;
	signal(SIGALRM, hung), alarm(10);
	setvbuf(stdout, 0, _IONBF, 0);
	if (!strcmp(which, "leader")) {
		snprintf(line, sizeof line, "%s leader", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		target_resume(t, 0, 0, 0);
		if (wait_stop(t, 200, &e)) return puts("unexpected stop"), 1;
		puts("halting a program whose first thread has ended...");
		target_halt(t);
		puts("halted");
		target_close(t);
		return 0;
	}
	if (!strcmp(which, "leader-attach")) {
		pid_t pid = start(exe, "leader", &work);
		usleep(100000);
		Target *t = target_open(0, (uint32_t)pid, &e);
		printf("attach to a program whose first thread has ended: %s\n", t ? "ok" : "refused");
		if (t) target_close(t);
		kill(pid, SIGKILL), waitpid(pid, 0, 0);
		return t ? 0 : 1;
	}
	if (!strcmp(which, "many-exit")) {   /* the program is killed as the debugger halts it */
		snprintf(line, sizeof line, "%s many", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		pid_t pid = (pid_t)e.thread;
		target_resume(t, 0, 0, 0);
		wait_stop(t, 200, &e);
		kill(pid, SIGKILL);
		target_halt(t);
		for (int i = 0; i < 20; i += 1) {
			target_resume(t, 0, 0, 0);
			if (wait_stop(t, 100, &e) && e.kind == TARGET_EXIT) return target_close(t), puts("told of the end"), 0;
		}
		printf("the program is dead (kill(pid, 0) = %d) and its end was never told in 2 s\n", kill(pid, 0));
		return 1;
	}
	if (!strcmp(which, "many-signal")) {   /* one signal to each of 13 threads at once: every one told? */
		snprintf(line, sizeof line, "%s many", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		pid_t pid = (pid_t)e.thread;
		target_resume(t, 0, 0, 0);
		wait_stop(t, 300, &e);
		target_halt(t);
		uint32_t ids[70], n = target_threads(t, ids, 70), told = 0;
		for (uint32_t i = 0; i < n; i += 1) syscall(SYS_tgkill, pid, (int)ids[i], SIGUSR1);
		for (int i = 0; i < 40; i += 1) {
			target_resume(t, 0, 0, 0);
			if (wait_stop(t, 50, &e)) told += e.kind == TARGET_EXCEPTION; else target_halt(t);
		}
		printf("%u threads signalled, %u signal stops told\n", n, told);
		target_close(t);
		return told == n ? 0 : 1;
	}
	if (!strcmp(which, "fork")) {   /* a trap on work(), which only the program's child runs */
		pid_t pid = start(exe, "loop", &work);   /* only to learn where work() is (no PIE: built -no-pie) */
		kill(pid, SIGKILL), waitpid(pid, 0, 0);
		snprintf(line, sizeof line, "%s fork", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		uint64_t traps[1] = {work};
		int stops = 0;
		for (int i = 0; i < 10 && e.kind != TARGET_EXIT; i += 1) {
			target_resume(t, traps, 1, 0);
			if (!wait_stop(t, 2000, &e)) break;
			stops += e.kind != TARGET_EXIT;
		}
		printf("exit code %llu (0 without a debugger; 105 = its child died of SIGTRAP), %d stops before\n", (unsigned long long)e.code, stops);
		target_close(t);
		return e.kind == TARGET_EXIT && e.code == 0 && !stops ? 0 : 1;
	}
	if (!strcmp(which, "exec")) {
		snprintf(line, sizeof line, "%s exec", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		target_resume(t, 0, 0, 0);
		wait_stop(t, 300, &e);
		target_halt(t);
		TargetRegs r;
		uint8_t b;
		uint32_t id;
		bool regs = target_threads(t, &id, 1) && target_regs(t, id, &r), mem = regs && target_read(t, r.rip, &b, 1);
		printf("after the program ran another in its place: registers %s, its code at rip %s\n", regs ? "read" : "not read", mem ? "read" : "NOT readable");
		target_close(t);
		return mem ? 0 : 1;
	}
	if (!strcmp(which, "int3")) {
		snprintf(line, sizeof line, "%s int3", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		int bad = 0;
		for (int i = 0; i < 5 && e.kind != TARGET_EXIT; i += 1) {
			target_resume(t, 0, 0, 0);
			bool s = wait_stop(t, 1000, &e);
			if (s && e.kind < TARGET_TRAP) bad = 1, puts("  target_wait said stopped (true) with a kind that is a note while it runs on");
		}
		target_close(t);
		return bad;
	}
	if (!strcmp(which, "steps")) {   /* how long 2000 single steps take */
		snprintf(line, sizeof line, "%s loop", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		uint32_t id = e.thread;
		long long start = ms();
		for (int i = 0; i < 2000; i += 1) {
			target_resume(t, 0, 0, id);
			while (!target_wait(t, 100, &e)) {}
			if (e.kind != TARGET_STEP) return printf("step %d: %s\n", i, names[e.kind]), 1;
		}
		printf("2000 steps in %lld ms\n", ms() - start);
		target_close(t);
		return 0;
	}
	if (!strcmp(which, "sigstop")) {
		snprintf(line, sizeof line, "%s loop", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		pid_t pid = (pid_t)e.thread;
		target_resume(t, 0, 0, 0);
		kill(pid, SIGSTOP);
		for (int i = 0; i < 3; i += 1) { if (wait_stop(t, 300, &e)) target_resume(t, 0, 0, 0); }
		snprintf(line, sizeof line, "grep State /proc/%d/status", (int)pid);
		if (system(line)) {}
		target_halt(t), target_close(t);
		return 0;
	}
	if (!strcmp(which, "pipe")) {   /* the editor ignores SIGPIPE (src/loop/loop.c, setup); proc_spawn gives its children the default back */
		signal(SIGPIPE, SIG_IGN);
		snprintf(line, sizeof line, "%s pipe", exe);
		Target *t = target_open(line, 0, &e);
		if (!t) return puts("no target"), 2;
		target_resume(t, 0, 0, 0);
		while (!target_wait(t, 100, &e)) {}
		printf("started from a process that ignores SIGPIPE, the program %s\n", e.code == 9 ? "ignores it too" : "has the default");
		target_close(t);
		return e.code == 9;
	}
	if (!strcmp(which, "line")) {   /* command lines: what the program gets as argc (its exit code) */
		static const char *const tails[] = {"args a b", "args 'a b'", "args *", "args a;b", "args (x)", "args $HOME", "args a|b"};
		for (unsigned i = 0; i < sizeof tails / sizeof *tails; i += 1) {
			snprintf(line, sizeof line, "%s %s", exe, tails[i]);
			Target *t = target_open(line, 0, &e);
			if (!t) { printf("%-12s: not started\n", tails[i]); continue; }
			target_resume(t, 0, 0, 0);
			while (!target_wait(t, 100, &e)) {}
			printf("%-12s: argc %llu\n", tails[i], (unsigned long long)e.code);
			target_close(t);
		}
		return 0;
	}
	return 2;
}
