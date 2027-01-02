/* homeros-clr finds libdbgshim.so beside itself when HOMEROS_DBGSHIM is not set (its RUNPATH $ORIGIN), in the sanitizer
   build too (PR 348's review, note b: a shared libasan's dlopen looked from its own RUNPATH).  A copy of the engine in a
   folder of its own is asked to start a program that is not there: with no library beside it, it says "no dbgshim"; with
   the library beside it, it gets as far as the launch.  Needs HOMEROS_DBGSHIM (CI's, or tools-env's) for the library. */
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/debug/engine/session.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #c); fails += 1; } } while (0)

/* Everything the engine in dir says to an OPEN of a missing assembly, until it ends once its input is closed */
static size_t said(const char *dir, char *out, size_t cap)
{
	int to[2], from[2];
	char exe[4096];
	snprintf(exe, sizeof exe, "%s/homeros-clr", dir);
	if (pipe(to) || pipe(from)) return 0;
	pid_t p = fork();
	if (p == 0) {
		dup2(to[0], 0), dup2(from[1], 1), close(to[1]), close(from[0]);
		unsetenv("HOMEROS_DBGSHIM");
		execl(exe, exe, (char *)NULL);
		_exit(127);
	}
	close(to[0]), close(from[1]);
	struct { uint32_t n; SessionCommand c; char line[32]; } m = {sizeof m - 4, {.kind = SESSION_OPEN}, "dotnet /none/App.dll"};
	size_t k = 0;
	ssize_t r = write(to[1], &m, sizeof m);
	close(to[1]);
	while (r > 0 && k < cap && (r = read(from[0], out + k, cap - k)) > 0) k += (size_t)r;
	close(from[0]);
	int st;
	waitpid(p, &st, 0);
	return k;
}

static int has(const char *b, size_t n, const char *s) { return memmem(b, n, s, strlen(s)) != NULL; }

int main(void)
{
	const char *shim = getenv("HOMEROS_DBGSHIM");
	char dir[] = "/tmp/homeros-clrXXXXXX", cmd[8192], out[65536];
	if (!shim || !mkdtemp(dir)) return fprintf(stderr, "test_debug_clr: needs HOMEROS_DBGSHIM (libdbgshim.so) and /tmp\n"), 1;
	snprintf(cmd, sizeof cmd, "cp build/san/homeros-clr %s/", dir);
	CHECK(!system(cmd));
	size_t n = said(dir, out, sizeof out);
	CHECK(n > 0 && has(out, n, "no dbgshim"));
	snprintf(cmd, sizeof cmd, "ln -s '%s' %s/libdbgshim.so", shim, dir);
	CHECK(!system(cmd));
	n = said(dir, out, sizeof out);
	CHECK(n > 0 && !has(out, n, "no dbgshim"));
	snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
	CHECK(!system(cmd));
	return fails != 0;
}
