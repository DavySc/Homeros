/* The event loop: poll(2) over the watched fds, the child processes' pipes
   and a self-pipe for SIGCHLD, with timers as poll's timeout.  Writes to a
   child never block: what the pipe does not take waits in that child's
   queue until poll says the pipe has room (Pipe.tla "queue"; a blocking
   write deadlocks against a child that writes before it reads, as
   design/reviews/r1/dead.py shows).  win.c is the Windows twin. */
#ifndef _WIN32
#define _GNU_SOURCE   /* POSIX_SPAWN_SETSID, posix_openpt */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "loop.h"
#include "timer.h"

/* MAXW: as many watches as on Windows (src/loop/win.c), so both refuse
   the same one */
enum { MAXW = 31, MAXP = 32, MAXF = MAXW + 1 + 3 * MAXP, KILL_MS = 2000 };

int loop_int;

static struct { int fd; short ev; LoopFn fn; void *ctx; } w[MAXW];   /* fd 0 marks a free slot as fd + 1; ev: poll's events */
static struct Proc {
	pid_t pid;              /* 0: free slot */
	int fd[3];              /* stdin, stdout, stderr; -1 once closed */
	int closing;            /* close stdin when the queue is empty */
	ProcFn fn;
	void *ctx;
	long long killat;       /* when proc_kill's SIGKILL is due, else 0 */
	char *q;                /* bytes for stdin not yet taken by the pipe */
	size_t qoff, qlen, qcap;
} p[MAXP];
static int chld[2] = { -1, -1 };
/* proc_wait's child: no other child and no timer runs, the watches do, as
   in loop_breakcheck */
static int only = -1;
static int waited;   /* only was reported: a child its fn starts may get its slot */
static char buf[1 << 16];

long long loop_now(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int loop_watch(int fd, LoopFn fn, void *ctx)
{
	for (int i = 0; i < MAXW; i++)
		if (!w[i].fd) { w[i].fd = fd + 1; w[i].ev = POLLIN; w[i].fn = fn; w[i].ctx = ctx; return 0; }
	return -1;
}

void loop_unwatch(int fd)
{
	for (int i = 0; i < MAXW; i++) if (w[i].fd == fd + 1) w[i].fd = 0;
}

void loop_write(int fd, int on)
{
	for (int i = 0; i < MAXW; i++) if (w[i].fd == fd + 1) w[i].ev = on ? POLLIN | POLLOUT : POLLIN;
}

/* Polls the watched fds without waiting; their slots go to slot. */
static int ready(struct pollfd *pf, int *slot)
{
	int n = 0;
	for (int i = 0; i < MAXW; i++)
		if (w[i].fd) { pf[n] = (struct pollfd){ .fd = w[i].fd - 1, .events = POLLIN }; slot[n++] = i; }
	return poll(pf, (nfds_t)n, 0) > 0 ? n : 0;
}

int loop_waiting(void)
{
	struct pollfd pf[MAXW];
	int slot[MAXW];
	return ready(pf, slot) > 0;
}

/* Neovim's line_breakcheck counts to 32 before it looks at input, so a
   caller in a tight loop pays one poll per 32 calls. */
int loop_breakcheck(void)
{
	static int count;
	struct pollfd pf[MAXW];
	int slot[MAXW];
	if (loop_int || ++count < 32) return loop_int;
	count = 0;
	for (int k = 0, n = ready(pf, slot); k < n; k++)
		if (pf[k].revents && w[slot[k]].fd == pf[k].fd + 1) w[slot[k]].fn(w[slot[k]].ctx, pf[k].fd);
	return loop_int;
}

static void on_chld(int sig)
{
	int e = errno;
	(void)sig;
	if (write(chld[1], "c", 1) < 0) {}   /* a full pipe already holds a wake-up */
	errno = e;
}

static int setup(void)
{
	if (chld[0] >= 0) return 0;
	if (pipe(chld)) return -1;
	for (int i = 0; i < 2; i++) {
		fcntl(chld[i], F_SETFL, O_NONBLOCK);
		fcntl(chld[i], F_SETFD, FD_CLOEXEC);
	}
	struct sigaction sa = { .sa_handler = on_chld, .sa_flags = SA_RESTART | SA_NOCLDSTOP };
	sigaction(SIGCHLD, &sa, NULL);
	/* a child that closed its stdin gives EPIPE on write, not a dead editor */
	signal(SIGPIPE, SIG_IGN);
	return 0;
}

/* rows > 0: the child gets a pseudo-terminal of rows x cols as its stdin,
   stdout and stderr and as its controlling terminal (Neovim's pty_proc:
   setsid, then the slave opened without O_NOCTTY), and TERM as Neovim's
   :terminal sets it.  The editor's ends are the master, twice, so stdin
   and stdout still close on their own. */
int proc_start(char *const argv[], const char *dir, int rows, int cols, ProcFn fn, void *ctx)
{
	extern char **environ;
	int id = 0, fd[6] = { -1, -1, -1, -1, -1, -1 }, ok = 0;
	char **env = environ, *pts = NULL;
	while (id < MAXP && p[id].pid) id++;
	if (id == MAXP || setup()) return -1;
	if (rows) {
		struct winsize ws = { .ws_row = (unsigned short)rows, .ws_col = (unsigned short)cols };
		size_t n = 0;
		while (environ[n]) n++;
		if ((fd[2] = posix_openpt(O_RDWR | O_NOCTTY)) < 0 || grantpt(fd[2]) || unlockpt(fd[2])
		    || !(pts = ptsname(fd[2])) || (fd[1] = dup(fd[2])) < 0 || ioctl(fd[2], TIOCSWINSZ, &ws)
		    || !(env = malloc((n + 3) * sizeof *env))) goto out;
		n = 0;
		for (char **v = environ; *v; v++)
			if (strncmp(*v, "TERM=", 5) && strncmp(*v, "COLORTERM=", 10)) env[n++] = *v;
		env[n++] = "TERM=xterm-256color";
		env[n++] = "COLORTERM=truecolor";
		env[n] = NULL;
	} else if (pipe(fd) || pipe(fd + 2) || pipe(fd + 4)) goto out;
	for (int i = 0; i < 6; i++) if (fd[i] >= 0) fcntl(fd[i], F_SETFD, FD_CLOEXEC);
	/* the editor's ends: stdin's write end, stdout's and stderr's read ends */
	fcntl(fd[1], F_SETFL, O_NONBLOCK);
	fcntl(fd[2], F_SETFL, O_NONBLOCK);
	if (!rows) fcntl(fd[4], F_SETFL, O_NONBLOCK);
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	sigset_t def;
	posix_spawn_file_actions_init(&fa);
	posix_spawnattr_init(&at);
	if (rows) {
		posix_spawn_file_actions_addopen(&fa, 0, pts, O_RDWR, 0);
		posix_spawn_file_actions_adddup2(&fa, 0, 1);
		posix_spawn_file_actions_adddup2(&fa, 0, 2);
	} else {
		posix_spawn_file_actions_adddup2(&fa, fd[0], 0);
		posix_spawn_file_actions_adddup2(&fa, fd[3], 1);
		posix_spawn_file_actions_adddup2(&fa, fd[5], 2);
	}
	if (dir) posix_spawn_file_actions_addchdir_np(&fa, dir);
	/* the editor ignores SIGPIPE, and exec keeps an ignored signal; git and
	   friends expect the default (a caught SIGCHLD is reset by exec) */
	sigemptyset(&def); sigaddset(&def, SIGPIPE);
	posix_spawnattr_setsigdefault(&at, &def);
	posix_spawnattr_setpgroup(&at, 0);
	/* a new session is a new process group too, so proc_kill's -pid holds */
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGDEF | (rows ? POSIX_SPAWN_SETSID : POSIX_SPAWN_SETPGROUP));
	pid_t pid;
	ok = !posix_spawnp(&pid, argv[0], &fa, &at, argv, env);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	if (ok) p[id] = (struct Proc){ .pid = pid, .fd = { fd[1], fd[2], rows ? -1 : fd[4] }, .fn = fn, .ctx = ctx };
out:
	if (env != environ) free(env);
	for (int i = 0; i < 6; i++)
		if (fd[i] >= 0 && (!ok || !(i == 1 || i == 2 || (i == 4 && !rows)))) close(fd[i]);
	return ok ? id : -1;
}

void proc_resize(int id, int rows, int cols)
{
	struct winsize ws = { .ws_row = (unsigned short)rows, .ws_col = (unsigned short)cols };
	if (id >= 0 && id < MAXP && p[id].pid && p[id].fd[1] >= 0) ioctl(p[id].fd[1], TIOCSWINSZ, &ws);
}

void proc_beside(char *exe, size_t n, const char *name)
{
	ssize_t k = readlink(proc_self(), exe, n);
	size_t l = strlen(name), d = k > 0 && (size_t)k < n ? (size_t)k : 0;
	while (d > 0 && exe[d - 1] != '/') d--;
	if (d > 0 && d + l < n) {
		memcpy(exe + d, name, l + 1);
		if (!access(exe, X_OK)) return;
	}
	snprintf(exe, n, "%s", name);
}

/* 'shell' as Neovim sets it */
const char *proc_shell_path(void)
{
	const char *sh = getenv("SHELL");
	return sh && *sh ? sh : "sh";
}

const char *proc_self(void) { return "/proc/self/exe"; }

/* and 'shellcmdflag' */
int proc_shell(const char *cmd, const char *dir, ProcFn fn, void *ctx)
{
	char *argv[] = { (char *)proc_shell_path(), "-c", (char *)cmd, NULL };
	return proc_spawn(argv, dir, fn, ctx);
}

static void close_in(struct Proc *c)
{
	close(c->fd[0]);
	c->fd[0] = -1;
	free(c->q);
	c->q = NULL;
	c->qoff = c->qlen = c->qcap = 0;
}

/* Writes what the pipe takes now; 0 ok (some may stay queued), -1 the
   child's stdin is gone. */
static int flush(struct Proc *c)
{
	while (c->qoff < c->qlen) {
		ssize_t r = write(c->fd[0], c->q + c->qoff, c->qlen - c->qoff);
		if (r < 0 && errno == EINTR) continue;
		if (r < 0 && errno == EAGAIN) return 0;
		if (r < 0) { close_in(c); return -1; }
		c->qoff += (size_t)r;
	}
	c->qoff = c->qlen = 0;
	if (c->closing) close_in(c);
	return 0;
}

static struct Proc *proc(int id)
{
	return id >= 0 && id < MAXP && p[id].pid ? &p[id] : NULL;
}

int proc_write(int id, const void *b, size_t n)
{
	struct Proc *c = proc(id);
	if (!c || c->fd[0] < 0 || c->closing) return -1;
	if (!n) return 0;
	if (c->qlen + n > c->qcap) {
		if (c->qoff) { memmove(c->q, c->q + c->qoff, c->qlen - c->qoff); c->qlen -= c->qoff; c->qoff = 0; }
		size_t cap = c->qcap ? c->qcap : 4096;
		while (cap < c->qlen + n) cap *= 2;
		if (cap != c->qcap) {
			char *q = realloc(c->q, cap);
			if (!q) return -1;
			c->q = q;
			c->qcap = cap;
		}
	}
	memcpy(c->q + c->qlen, b, n);
	c->qlen += n;
	return flush(c);
}

void proc_close(int id)
{
	struct Proc *c = proc(id);
	if (!c || c->fd[0] < 0) return;
	c->closing = 1;
	if (c->qoff == c->qlen) close_in(c);
}

/* Signals the child's process group, so what it started dies with it
   (Neovim's os_proc_tree_kill sends to -pid).  The slot is free from the
   reap on, so -pid always names a group whose leader is ours. */
void proc_kill(int id)
{
	struct Proc *c = proc(id);
	if (!c) return;
	kill(-c->pid, SIGTERM);
	c->killat = loop_now() + KILL_MS * 1000000LL;
}

/* Reports a reaped child at once, as Neovim's on_exit: what its output
   pipes hold now is read and the pipes are closed, so a process it left
   behind holding them cannot delay the report (Exit.tla "ok").  FIONREAD
   bounds the read: such a process may keep writing. */
static void report(struct Proc *c, int code)
{
	waited |= c - p == only;
	for (int s = 1; s < 3; s++) {
		if (c->fd[s] < 0) continue;
		int left = 0;
		ioctl(c->fd[s], FIONREAD, &left);
		for (ssize_t got; left > 0 && (got = read(c->fd[s], buf, (size_t)left < sizeof buf ? (size_t)left : sizeof buf)) > 0; left -= (int)got)
			c->fn(c->ctx, s, buf, (size_t)got);
		close(c->fd[s]);
		c->fd[s] = -1;
		c->fn(c->ctx, s, NULL, 0);
	}
	if (c->fd[0] >= 0) close_in(c);
	c->killat = 0;
	c->pid = 0;
	c->fn(c->ctx, 0, NULL, (size_t)code);
}

/* Ctrl-C reaches loop_int through the watches.  The others' exits wait for
   the next loop_once: the wake-up the wait drained is written again. */
int proc_wait(int id, int ms)
{
	long long end = loop_now() + ms * 1000000LL;
	int r = 0;
	only = id;
	for (waited = !proc(id); !waited; ) {
		long long due = r ? p[id].killat : end, d = due - loop_now();
		if (!r && (d <= 0 || loop_int)) { proc_kill(id); r = -1; continue; }
		loop_once(!due ? -1 : d <= 0 ? 0 : (int)(d / 1000000) + 1);
	}
	only = -1;
	on_chld(0);
	return r;
}

int loop_once(int timeout_ms)
{
	static struct pollfd pf[MAXF];
	static short who[MAXF], what[MAXF];   /* slot, and -1 for a watch or the stream */
	int n = 0;
	for (int i = 0; i < MAXW; i++)
		if (w[i].fd) { pf[n] = (struct pollfd){ .fd = w[i].fd - 1, .events = w[i].ev }; who[n] = (short)i; what[n++] = -1; }
	if (chld[0] >= 0) { pf[n] = (struct pollfd){ .fd = chld[0], .events = POLLIN }; who[n] = -1; what[n++] = -2; }
	for (int i = 0; i < MAXP; i++)
		for (int s = 0; s < 3 && p[i].pid && (only < 0 || i == only); s++)
			if (p[i].fd[s] >= 0 && (s || p[i].qoff < p[i].qlen)) {
				pf[n] = (struct pollfd){ .fd = p[i].fd[s], .events = s ? POLLIN : POLLOUT };
				who[n] = (short)i; what[n++] = (short)s;
			}
	long long first = -1;
	for (int i = 0; i < MAXP; i++) if (p[i].killat && (first < 0 || p[i].killat < first)) first = p[i].killat;
	if (only < 0) timeout_ms = timer_wait(first, timeout_ms);
	int r = poll(pf, (nfds_t)n, timeout_ms), sig = 0;
	if (r < 0 && errno != EINTR) return -1;
	for (int k = 0; k < n && r > 0; k++) {
		if (!pf[k].revents) continue;
		r--;
		int i = who[k], s = what[k];
		if (s == -1) {
			if (w[i].fd == pf[k].fd + 1) w[i].fn(w[i].ctx, pf[k].fd);
			continue;
		}
		if (s < 0) { sig = 1; continue; }          /* SIGCHLD: reaped below */
		struct Proc *c = &p[i];
		if (!s) { flush(c); continue; }
		ssize_t got = read(c->fd[s], buf, sizeof buf);
		if (got < 0 && (errno == EAGAIN || errno == EINTR)) continue;
		if (got > 0) { c->fn(c->ctx, s, buf, (size_t)got); continue; }
		close(c->fd[s]);
		c->fd[s] = -1;
		c->fn(c->ctx, s, NULL, 0);
	}
	long long tn = only < 0 ? timer_run() : loop_now();
	for (int i = 0; i < MAXP; i++)
		if (p[i].killat && p[i].killat <= tn) { p[i].killat = 0; kill(-p[i].pid, SIGKILL); }
	if (sig) {
		char drain[64];
		while (read(chld[0], drain, sizeof drain) > 0) {}
		for (int i = 0; i < MAXP; i++) {
			int st;
			if (p[i].pid && (only < 0 || i == only) && waitpid(p[i].pid, &st, WNOHANG) == p[i].pid)
				report(&p[i], WIFSIGNALED(st) ? 128 + WTERMSIG(st) : WEXITSTATUS(st));
		}
	}
	return 0;
}
#endif
