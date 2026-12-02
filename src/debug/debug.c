/* Package 23, the editor's side of the debugger (debug.h): the keys, the
   breakpoints, the signs, and Visual Studio's Call Stack, Locals and Watch 1
   windows.  It reaches the engine thread only through the two
   queues (engine/session.h, engine/ask.h; DESIGN.md "The one exception",
   rule 4) and never waits: it pushes a command and takes the events when the
   thread wakes its loop.  The engine keeps nothing between commands, so the
   breakpoints, the thread looked at and where it stands are kept here, and a
   run carries the breakpoints' addresses, asked of the engine just before it
   (knowledge base 09, "What the editor asks"); so are the frame looked at, the
   rows open and what is watched, sent with each ask for rows (ask.h). */
#include "debug.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "str.h"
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

enum { BREAKPOINTS = 64, STACK = BREAKPOINTS, LOCALS, WATCH };   /* an ask's tag: a breakpoint's number, the stack of a stop, a table's rows */
enum { NONE, BUSY, STOPPED };   /* no session; a command is out and its event not in; the program stands still */
enum { WATCHES = 32 };

static Session s;
static int state, wakefd = -1, loader, asks;
static uint32_t thread, how;   /* the thread that stopped (a halt names none: it stays); the run the asks are for */
static struct { char *path; size_t line; } bp[BREAKPOINTS], at;   /* at: where the program stands (path NULL: no line) */
static int nbp;
static char said[64];   /* why it stopped, said once the frame is in */
/* the run being made: its head, then the addresses the answers bring */
static union { uint64_t align[QUEUE_BYTES / 8]; struct { SessionCommand c; uint64_t at[(QUEUE_BYTES - 4 - sizeof(SessionCommand)) / 8]; } m; } run;
static union { uint64_t align[QUEUE_BYTES / 8]; SessionEvent ev; } in;   /* the event last taken, with its answer */
/* The windows (Visual Studio's debugging layout has them below the code): one buffer, numbered pane, 0 before the first
   stop.  The stop's frames and the one looked at (Call Stack's Switch To Frame; a stop looks at the innermost again); for
   Locals (table 0) and Watch 1 (table 1) the rows last answered, of all there are, the rows open (kept by name, so they stay
   open as the program runs on, as Visual Studio keeps them) and the buffer line of the first row; what is watched */
static AskFrame frames[ASK_MOST];
static uint32_t nframes, cur;
static struct { View open; AskRow rows[ASK_MOST]; uint32_t n; uint64_t all; size_t line; } table[2];
static char *watches[WATCHES];
static int nwatch, pane, looking, again;   /* looking: the tables' answers still out; again: a look asked meanwhile */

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

/* An ask and the n bytes it brings (a place's text; the open rows and what is watched: at most 13 kB) */
static void ask(Ask a, const void *more, size_t n)
{
	static union { uint64_t align[QUEUE_BYTES / 8]; struct { SessionCommand c; Ask a; char more[QUEUE_BYTES / 2]; } m; } q;
	q.m.c = (SessionCommand){.kind = SESSION_ASK}, q.m.a = a;
	memcpy(q.m.more, more, n);
	push(&q.m, sizeof q.m - sizeof q.m.more + n);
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
		size_t k = (size_t)snprintf(place, sizeof place, "%.*s:%zu", (int)n, f, bp[i].line + 1) + 1;
		ask((Ask){.kind = ASK_PLACES, .tag = (uint32_t)i}, place, k < sizeof place ? k : sizeof place);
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
	/* from the windows the code opens where it was, as the quickfix window opens an error (tools/make.c jump()) */
	if (pane && e->buf->nr == pane) core_win_goto(e, 'p', 1);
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

/* Where row r is in the rows open, v->count when it is not (view.c's opened(): debug.c may not call the engine's
   side, rule 4, and the rows open are the editor's to keep, ask.h) */
static uint32_t opened(const View *v, const ViewRow *r)
{
	uint32_t i = 0;
	while (i < v->count && (v->open[i].parent != r->parent || v->open[i].child != r->child)) i += 1;
	return i;
}

/* Whether a row has parts to open into: a record, an array, an address (what view_rows opens; hypothesis: a value of
   view_value's never starts with { or [ otherwise, and only an address's type has a *) */
static int opens(const AskRow *r) { return (r->value[0] && strchr("{[", r->value[0])) || strchr(r->type, '*'); }

/* The tables at the frame looked at: the variables in its scopes (Locals) and what is watched (Watch 1), each with its
   open rows; their answers come in that order, after any asked before.  One look at a time: keys faster than the
   engine answers would fill the commands' queue, which push() does not survive; the last one asked meanwhile goes
   when the answers are in */
static void look(void)
{
	static char m[sizeof(View) + WATCHES * VIEW_TEXT];
	if (looking) { again = 1; return; }
	again = 0, looking = 2;
	for (uint32_t t = 0; t < 2; t += 1) {
		size_t n = sizeof(View);
		memcpy(m, &table[t].open, n);
		for (int i = 0; t && i < nwatch; i += 1) n += (size_t)sprintf(m + n, "%s", watches[i]) + 1;
		ask((Ask){.kind = ASK_ROWS, .thread = thread, .frame = cur, .roots = t ? ASK_TEXTS : ASK_LOCALS, .most = ASK_MOST, .tag = LOCALS + t}, m, n);
	}
}

/* The windows' buffer in a window below the code unless one shows it, the cursor staying (as :make's, tools/make.c
   show()); NULL when no window can be made (msg set) */
static Buf *show(Editor *e)
{
	Buf *b = pane ? core_buf_find(e, pane) : NULL;
	if (b && core_buf_shown(e, pane)) return b;
	if (core_split(e, 0, 0)) return NULL;
	if (b ? core_buf_goto(e, pane) : core_edit_file(e, "", 0)) { core_close(e, 1); return NULL; }
	b = e->buf, pane = b->nr;
	b->nonumber = b->nomodifiable = 1;
	core_win_goto(e, 'p', 1);
	return b;
}

/* The windows as text, into their buffer when it is there (not named draw: test_debug_front builds core/draw.c with
   this file).  Call Stack's frames as Visual Studio writes them (module!function() Line n), the one looked at with the
   arrow the sign column has for a stop; Locals' and Watch 1's rows each as Name, Value and Type in columns, a row's
   parts below it indented and named by what they add (a member, [index]), with ▸ on a row that opens (▾ while open)
   and the count of the rows past the last that fits an answer */
static void fill(Editor *e)
{
	static const char *const title[] = {"Locals", "Watch 1"};
	Buf *b = pane ? core_buf_find(e, pane) : NULL;
	Str s = {0};
	int wide = 4, value = 5;
	size_t line = nframes + 1;
	if (!b) return;
	for (int t = 0; t < 2; t += 1)
		for (uint32_t i = 0; i < table[t].n; i += 1) {
			const AskRow *r = &table[t].rows[i];
			int k = 2 * (int)r->row.depth + (int)strlen(r->row.text + r->row.label), v = (int)strlen(r->value);
			wide = k > wide ? k : wide, value = v > value ? v : value;
		}
	wide = wide < 40 ? wide : 40, value = value < 60 ? value : 60;   /* a longer one pushes its type on */
	str_addz(&s, "Call Stack\n");
	for (uint32_t i = 0; i < nframes; i += 1) {
		const AskFrame *f = &frames[i];
		const char *m = f->module;   /* its name without the directory, as Visual Studio's */
		for (const char *c = m; *c; c += 1) if (*c == '/' || *c == '\\') m = c + 1;
		str_addf(&s, "%s %s%s", i == cur ? "\xe2\x86\x92" : " ", m, *m ? "!" : "");
		if (*f->name) str_addf(&s, "%s()", f->name); else str_addf(&s, "0x%llx", (unsigned long long)f->addr);
		if (f->line) str_addf(&s, " Line %u", f->line);
		str_addz(&s, "\n");
	}
	for (int t = 0; t < 2; t += 1) {
		str_addf(&s, "%s\n", title[t]);
		table[t].line = ++line;
		for (uint32_t i = 0; i < table[t].n; i += 1) {
			const AskRow *r = &table[t].rows[i];
			const char *name = r->row.text + r->row.label;
			name += *name == '.';
			str_addf(&s, "%*s%s %-*s  %-*s  %s\n", 2 * (int)r->row.depth, "", !opens(r) ? " " : opened(&table[t].open, &r->row) < table[t].open.count ? "\xe2\x96\xbe" : "\xe2\x96\xb8",
			         wide - 2 * (int)r->row.depth, name, value, r->value, r->type);
		}
		line += table[t].n;
		if (table[t].all > table[t].n) str_addf(&s, "  ... %llu more\n", (unsigned long long)(table[t].all - table[t].n)), line += 1;
	}
	if (s.s) core_buf_fill(e, b, s.s, s.n, SIZE_MAX);
	str_free(&s);
	core_changed = 1;
}

/* A stop's frames: the code at the innermost, the windows shown, their tables asked for (none without a frame) */
static void framed(Editor *e, const void *answer, uint32_t n)
{
	nframes = n / sizeof *frames < ASK_MOST ? n / (uint32_t)sizeof *frames : ASK_MOST, cur = 0;
	memcpy(frames, answer, nframes * sizeof *frames);
	stood(e, nframes ? frames : NULL);
	show(e);
	if (nframes) look();
	else table[0].n = table[1].n = 0, fill(e);
}

/* A table's answer: the count of all its rows, then the rows that fit */
static void tabled(Editor *e, int t, const char *answer, uint32_t n)
{
	table[t].n = 0, table[t].all = 0;
	if (n >= 8) {
		memcpy(&table[t].all, answer, 8);
		table[t].n = (n - 8) / (uint32_t)sizeof(AskRow) < ASK_MOST ? (n - 8) / (uint32_t)sizeof(AskRow) : ASK_MOST;
		memcpy(table[t].rows, answer + 8, table[t].n * sizeof(AskRow));
	}
	fill(e);
}

/* Visual Studio's keys in the windows, on the cursor's line: Enter on a frame looks at it (Switch To Frame: the code at its
   line, Locals of its scopes); on a row of Locals or Watch 1 opens it or closes it (its ▸); Delete on a watched expression
   takes it away.  1 taken. */
static int pane_key(Editor *e, int key)
{
	size_t l = e->win->line;
	if (l >= 1 && l <= nframes) {
		if (key != KEY_ENTER) return 0;
		cur = (uint32_t)l - 1, *said = 0;
		forget(&at.path);
		stood(e, &frames[cur]);
		look();
		return 1;
	}
	for (int t = 0; t < 2; t += 1) {
		if (l < table[t].line || l >= table[t].line + table[t].n) continue;
		View *v = &table[t].open;
		const AskRow *a = &table[t].rows[l - table[t].line];
		const ViewRow *r = &a->row;
		uint32_t i = opened(v, r);
		int w = 0;
		if (key == KEY_ENTER && !opens(a)) return 1;
		if (key == KEY_ENTER && i < v->count) v->open[i] = v->open[--v->count];
		else if (key == KEY_ENTER && v->count < VIEW_OPEN) v->open[v->count].parent = r->parent, v->open[v->count++].child = r->child;
		else if (key == KEY_DEL) {   /* a watch's own row: the parts below it are not watches */
			while (w < nwatch && (r->depth || !t || strcmp(watches[w], r->text))) w += 1;
			if (w == nwatch) return 1;
			free(watches[w]), memmove(watches + w, watches + w + 1, (size_t)(--nwatch - w) * sizeof *watches);
		} else return key == KEY_ENTER;
		look();
		return 1;
	}
	return 0;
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
	ask((Ask){.kind = ASK_STACK, .thread = thread, .most = ASK_MOST, .tag = STACK}, "", 0);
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
			nframes = table[0].n = table[1].n = 0, table[0].all = table[1].all = 0, fill(e);   /* no program, nothing to show (Visual Studio empties them) */
			looking = again = 0;
			return;
		}
		if (!ev->asked) stopped(e, &ev->stop);
		else if (ev->tag == STACK) { if (state == STOPPED) framed(e, ev + 1, ev->answer); }   /* a key may have run it on meanwhile */
		else if (ev->tag >= LOCALS) {   /* a table's rows, unless it runs (what they show has gone) */
			looking -= looking > 0;
			if (state == STOPPED && !ev->stale) tabled(e, (int)(ev->tag - LOCALS), (const char *)(ev + 1), ev->answer);
			if (!looking && again && state == STOPPED) look();
		} else {   /* a breakpoint's addresses: the run goes once all are in */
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
	if ((key == KEY_ENTER || key == KEY_DEL) && state == STOPPED && pane && e->buf->nr == pane && e->mode == MODE_NORMAL && !e->ks.visual) return pane_key(e, key);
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

int debug_watch(Editor *e, const char *expression)
{
	if (strlen(expression) >= VIEW_TEXT) { core_msg(e, "debug: the expression is too long"); return -1; }
	if (*expression && nwatch == WATCHES) { core_msg(e, "debug: %d watches are the most", WATCHES); return -1; }
	if (*expression && !(watches[nwatch] = strdup(expression))) { core_msg(e, "debug: out of memory"); return -1; }
	nwatch += *expression != 0;
	if (!show(e)) return -1;
	if (state == STOPPED && nframes) look();
	else fill(e);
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
