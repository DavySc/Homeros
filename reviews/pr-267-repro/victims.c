/* The programs the probes debug: victims <which>.  Built by run.sh. */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

volatile long long ticks;
__attribute__((noinline)) void work(void) { ticks += 1; __asm__(""); }
static void *spin(void *a) { (void)a; for (;;) work(); }
static void *nap(void *a) { (void)a; for (;;) pause(); }
static void on(int s) { (void)s; }
static void *later_exec(void *a) { usleep(400000); execl(a, a, "loop", (char *)0); return 0; }

int main(int argc, char **argv)
{
	const char *which = argc > 1 ? argv[1] : "";
	pthread_t t;
	printf("work %p\n", (void *)work), fflush(stdout);
	if (!strcmp(which, "leader")) {   /* the first thread ends, the program runs on in another */
		pthread_create(&t, 0, spin, 0);
		pthread_exit(0);
	}
	if (!strcmp(which, "many")) {     /* twelve threads asleep */
		signal(SIGUSR1, on);
		for (int i = 0; i < 12; i += 1) pthread_create(&t, 0, nap, 0);
		for (;;) pause();
	}
	if (!strcmp(which, "fork")) {     /* a child runs work() and ends with 0; the parent ends with the child's status */
		int st = 0;
		pid_t c = fork();
		if (!c) { work(); _exit(0); }
		waitpid(c, &st, 0);
		return WIFSIGNALED(st) ? 100 + WTERMSIG(st) : WEXITSTATUS(st);
	}
	if (!strcmp(which, "exec")) execl(argv[0], argv[0], "loop", (char *)0);
	if (!strcmp(which, "loop")) for (;;) work();
	if (!strcmp(which, "int3")) {     /* the two-byte breakpoint instruction, with a handler: the program counts on its SIGTRAP */
		signal(SIGTRAP, on);
		__asm__(".byte 0xcd, 0x03");
		return 5;
	}
	if (!strcmp(which, "leader-exec")) {   /* the first thread ends; another, later, runs another program in the program's place */
		pthread_create(&t, 0, later_exec, argv[0]);
		pthread_exit(0);
	}
	if (!strcmp(which, "vfork-slow")) {   /* a vfork child that runs work() for a while in the shared memory before it ends */
		int st = 0;
		pid_t c = vfork();
		if (!c) { for (int i = 0; i < 300; i += 1) usleep(1000), work(); _exit(0); }
		waitpid(c, &st, 0);
		return WIFSIGNALED(st) ? 100 + WTERMSIG(st) : WEXITSTATUS(st);
	}
	if (!strcmp(which, "args")) return argc;
	if (!strcmp(which, "pipe")) { struct sigaction sa; sigaction(SIGPIPE, 0, &sa); return sa.sa_handler == SIG_IGN ? 9 : 0; }   /* 9: SIGPIPE came ignored */
	return 0;
}
