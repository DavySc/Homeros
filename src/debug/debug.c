/* Package 23, the editor's side of the debugger (debug.h): the keys, the
   breakpoints, the signs.  It reaches the engine thread only through the two
   queues (engine/session.h, engine/ask.h; DESIGN.md "The one exception",
   rule 4) and never waits: it pushes a command and takes the events when the
   thread wakes its loop.  The engine keeps nothing between commands, so the
   breakpoints, the thread looked at and where it stands are kept here, and a
   run carries the breakpoints' addresses, asked of the engine just before it
   (knowledge base 09, "What the editor asks"). */
#include "debug.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "tools.h"
#include "engine/ask.h"
#include "engine/session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/eventfd.h>
#endif

enum { BREAKPOINTS = 64, FRAME = BREAKPOINTS };   /* an ask's tag: a breakpoint's number, or the frame of a stop */
enum { NONE, BUSY, STOPPED };   /* no session; a command is out and its event not in; the program stands still */

static Session s;
static int state, wakefd = -1, loader, asks;
static uint32_t thread, how;   /* the thread that stopped (a halt names none: it stays); the run the asks are for */
static struct { char *path; size_t line; } bp[BREAKPOINTS], at;   /* at: where the program stands (path NULL: no line) */
static int nbp;
static char said[64];   /* why it stopped, said once the frame is in */
/* the run being made: its head, then the addresses the answers bring */
static union { uint64_t align[QUEUE_BYTES / 8]; struct { SessionCommand c; uint64_t at[(QUEUE_BYTES - 4 - sizeof(SessionCommand)) / 8]; } m; } run;
static union { uint64_t align[QUEUE_BYTES / 8]; SessionEvent ev; } in;   /* the event last taken, with its answer */

/* Visual Studio's word for each stop (its Output window's), and what is said for an end */
static const char *const why[] = {[TARGET_RUNNING] = "the thread is gone", [TARGET_TRAP] = "breakpoint", [TARGET_BREAK] = "the program's own breakpoint",
                                  [TARGET_STEP] = "", [TARGET_HALT] = "halted", [TARGET_EXCEPTION] = "exception"};

#ifdef _WIN32
#define NO_START "debug: the program does not start"
#else
#define NO_START "debug: debugging is Windows only for now"   /* target.c has no target elsewhere yet */
#endif

/* Wakes the editor's loop: called on the engine thread after each event (queue.h); the one call that crosses back */
static void wake(void *arg)
{
	(void)arg;
#ifdef _WIN32
	SetEvent((HANDLE)(intptr_t)wakefd);
#else
	if (write(wakefd, &(uint64_t){1}, 8) < 0) abort();
#endif
}

/* One command; the editor sends only a few at a time and each is small, so there is room (else the queues' contract is broken) */
static void push(const void *m, size_t n)
{
	if (!queue_push(&s.commands, m, (uint32_t)n, false)) abort();
}

static void shut(void)
{
#ifdef _WIN32
	CloseHandle((HANDLE)(intptr_t)wakefd);
#else
	close(wakefd);
#endif
	wakefd = -1;
}

static void ask(Ask a, const char *text)
{
	struct { SessionCommand c; Ask a; char text[1100]; } m = {.c.kind = SESSION_ASK, .a = a};
	size_t n = (size_t)snprintf(m.text, sizeof m.text, "%s", text) + 1;
	push(&m, sizeof m - sizeof m.text + (n < sizeof m.text ? n : sizeof m.text));
}

static void forget(char **p) { free(*p), *p = NULL; }

/* A run of kind h (engine.h): first the addresses of the breakpoints, one ask each, then the run with them (go) */
static void go(void)
{
	run.m.c = (SessionCommand){.kind = SESSION_RUN, .how = how, .thread = thread};
	if (!(asks = nbp)) push(&run.m, sizeof run.m.c);
	char cwd[1024], place[1100];
	int here = getcwd(cwd, sizeof cwd) != NULL;
	/* a file under the current directory by its path from there, else by its whole path: the engine matches the end of
	   the debug information's path part by part, so Other/Tour.c is not Proj/Tour.c, and a tree built elsewhere is found */
	for (int i = 0; i < nbp; i += 1) {
		size_t n = strlen(bp[i].path);
		const char *f = here ? path_rel(cwd, strlen(cwd), bp[i].path, &n) : bp[i].path;
		snprintf(place, sizeof place, "%.*s:%zu", (int)n, f, bp[i].line + 1);
		ask((Ask){.kind = ASK_PLACES, .tag = (uint32_t)i}, place);
	}
	forget(&at.path);
}

static void start_run(uint32_t h) { how = h, state = BUSY, go(); }

/* Where the program stopped: the editor opens the file at the line (the buffer has it: knowledge base L74, no file is read here) */
static void stood(Editor *e, const AskFrame *f)
{
	struct stat st;
	/* Visual mode and insert mode end first (git's views end Visual so): a key typed next acts in the stop's file */
	if (e->mode != MODE_NORMAL) keys_feed(e, KEY_ESC, 0);
	keys_visual(e, 0, 0);
	/* a file not on disk (built elsewhere, the C runtime's) is no source: :e would make it a new, empty file */
	if (f && f->line && !stat(f->file, &st) && !core_edit_file(e, f->file, 0)) {
		core_goto(e, f->line - 1, 0);
		at.path = strdup(e->buf->path), at.line = f->line - 1;
		if (*said) core_msg(e, "debug: %s", said);
		else e->msg[0] = 0;   /* a step: the last stop's word goes */
	} else if (f)
		core_msg(e, "debug: %s%sat 0x%llx%s%s, no source", said, *said ? " " : "", (unsigned long long)f->addr, f->name[0] || f->module[0] ? " in " : "", f->name[0] ? f->name : f->module);
	else core_msg(e, "debug: %s%sno frame", said, *said ? ", " : "");
	core_changed = 1;
}

static void stopped(Editor *e, const TargetEvent *t)
{
	if (t->kind == TARGET_EXIT) {
		core_msg(e, loader > 1 ? NO_START : "debug: the program ended with code %llu", (unsigned long long)t->code);
		push(&(SessionCommand){.kind = SESSION_QUIT}, sizeof(SessionCommand));
		return;
	}
	if (t->thread) thread = t->thread;
	/* the loader's breakpoint is the program's own, first (knowledge base 02): Visual Studio runs on past it, and from the start */
	if (t->kind == TARGET_MODULE || (t->kind == TARGET_BREAK && loader == 1)) {
		loader -= 1;
		start_run(ENGINE_RUN);
		return;
	}
	loader = 0, state = STOPPED;
	snprintf(said, sizeof said, t->kind == TARGET_EXCEPTION ? "%s 0x%llx%s" : "%s", why[t->kind] ? why[t->kind] : "stopped", (unsigned long long)t->code, t->unhandled ? ", which no handler took" : "");
	ask((Ask){.kind = ASK_STACK, .thread = thread, .most = 1, .tag = FRAME}, "");
}

/* The engine thread's events, taken when it woke the loop: cleared first, then all taken, so none is left behind a wake (DebugQueue.tla) */
static void woke(void *ctx, int fd)
{
	Editor *e = ctx;
#ifndef _WIN32
	uint64_t n;
	if (read(fd, &n, 8) < 0) return;
#endif
	(void)fd;
	while (queue_pop(&s.events, &in, sizeof in, false)) {
		const SessionEvent *ev = &in.ev;
		if (ev->gone) {
			pthread_join(s.thread, NULL), loop_unwatch(wakefd), shut();
			state = NONE, core_changed = 1;
			forget(&at.path);
			return;
		}
		if (!ev->asked) stopped(e, &ev->stop);
		else if (ev->tag == FRAME) { if (state == STOPPED) stood(e, ev->answer ? (const AskFrame *)(ev + 1) : NULL); }   /* a key may have run it on meanwhile */
		else {   /* a breakpoint's addresses: the run goes once all are in */
			uint32_t room = (uint32_t)(sizeof run.m.at / 8) - run.m.c.count, k = ev->answer / 8 < room ? ev->answer / 8 : room;
			memcpy(run.m.at + run.m.c.count, ev + 1, 8 * (size_t)k), run.m.c.count += k;
			if (--asks == 0) push(&run.m, sizeof run.m.c + 8 * (size_t)run.m.c.count);
		}
	}
}

int debug_start(Editor *e, const char *cmdline)
{
	if (state != NONE) { core_msg(e, "debug: a program is being debugged (Shift+F5 ends it)"); return -1; }
	if (!*cmdline) { core_msg(e, "E471: Argument required"); return -1; }
	struct { SessionCommand c; char text[1024]; } m = {.c.kind = SESSION_OPEN};
	size_t n = strlen(cmdline) + 1;
	if (n > sizeof m.text) { core_msg(e, "debug: the command line is too long"); return -1; }
#ifdef _WIN32
	HANDLE h = CreateEventA(NULL, FALSE, FALSE, NULL);   /* auto-reset: the loop's wait clears it (rule 3) */
	wakefd = h ? (int)(intptr_t)h : -1;
#else
	wakefd = eventfd(0, EFD_CLOEXEC);
#endif
	if (wakefd < 0 || loop_watch(wakefd, woke, e)) {
		if (wakefd >= 0) shut();
		core_msg(e, "debug: cannot watch the engine thread");
		return -1;
	}
	memcpy(m.text, cmdline, n);
	state = BUSY, loader = 2;
	session_start(&s, wake, NULL);
	push(&m, sizeof m.c + n);
	core_msg(e, "debug: starting %s", cmdline);   /* said now: the first stop comes on a later turn of the loop */
	return 0;
}

/* F9: a breakpoint on the cursor's line, or none again (Visual Studio's Toggle Breakpoint); it goes with the next run */
static void toggle(Editor *e)
{
	const char *path = e->buf->path;
	size_t line = e->win->line;
	int i = 0;
	if (!path) { core_msg(e, "debug: a breakpoint needs a file"); return; }
	while (i < nbp && (bp[i].line != line || strcmp(bp[i].path, path))) i += 1;
	if (i < nbp) free(bp[i].path), bp[i] = bp[--nbp];
	else if (nbp == BREAKPOINTS) core_msg(e, "debug: %d breakpoints are the most", BREAKPOINTS);
	else bp[nbp].path = strdup(path), bp[nbp++].line = line;
	core_changed = 1;
}

int debug_key(Editor *e, int key)
{
	static const struct { int key; uint32_t how; } runs[] = {{KEY_F5, ENGINE_RUN}, {KEY_F10, ENGINE_STEP_OVER_LINE}, {KEY_F11, ENGINE_STEP_INTO_LINE}, {KEY_S_F11, ENGINE_STEP_OUT}};
	if (key == KEY_F9) return toggle(e), 1;
	if (key == KEY_S_F5 && state != NONE) {
		push(&(SessionCommand){.kind = SESSION_QUIT}, sizeof(SessionCommand));
		state = BUSY;
		core_msg(e, "debug: ended");
		return 1;
	}
	for (size_t i = 0; i < sizeof runs / sizeof *runs; i += 1)
		if (key == runs[i].key && state != NONE) {
			if (state == STOPPED) start_run(runs[i].how), core_changed = 1;   /* while it runs, the keys wait for a stop (Visual Studio greys them) */
			return 1;
		}
	return 0;
}

static int same(const char *a, const Buf *b) { return a && b->path && !strcmp(a, b->path); }

int debug_sign(const Buf *b, size_t l)
{
	if (at.path && at.line == l && same(at.path, b)) return 2;
	for (int i = 0; i < nbp; i += 1) if (bp[i].line == l && same(bp[i].path, b)) return 1;
	return 0;
}

/* O(1): at most BREAKPOINTS to look at */
int debug_signs(const Buf *b)
{
	int any = same(at.path, b);
	for (int i = 0; i < nbp && !any; i += 1) any = same(bp[i].path, b);
	return any;
}
