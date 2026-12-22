/* homeros-clr: the C# debugger's engine, a program of its own (DESIGN.md, New approaches: Davy's
   choice 2026-11-21) on the .NET runtime's debugging API, ICorDebug, reached through dbgshim.  It
   speaks the engine thread's messages (../engine/session.h, ask.h) on its standard input and
   output, each a 4-byte length and the message, so the editor's side of the debugger is the same
   for C as for C#.

   Threads: the runtime calls the callbacks below on a thread of its own; each only notes its event
   and wakes the main thread, which decides and calls Continue once for it, never after ExitProcess
   (design/specs/ClrStop.tla).  Everything else, every call of ICorDebug included, is the main
   thread's.

   A place (an "address" in the messages) is a method of the program's own assembly and an IL
   offset in it: its MethodDef row times 2^32 plus the offset.  Lines and names come from the
   assembly's Portable PDB (../engine/ppdb.c) beside it; methods of other assemblies have none.

   First slice: launch, F5 to breakpoints, F10, F11, Shift+F11, halt, the Call Stack and the
   threads; Locals, Watch, Set Next Statement and conditions are not here yet (an ask of them has
   an empty answer). */
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <uchar.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../engine/ask.h"
#include "../engine/engine.h"
#include "../engine/ppdb.h"
#include "../engine/session.h"

typedef int32_t HR;
typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } Guid;
typedef struct Obj { void **v; } Obj;
/* method i of a COM object's table (the order of cordebug.h's and cor.h's Vtbl structs) */
#define CALL(o, i, T, ...) ((T)((Obj *)(o))->v[i])((Obj *)(o), __VA_ARGS__)
#define CALL0(o, i) ((uint32_t (*)(Obj *))((Obj *)(o))->v[i])((Obj *)(o))
#define RELEASE(o) ((o) ? (void)CALL0(o, 2) : (void)0)
static const Guid IUNKNOWN = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}},
	CALLBACK1 = {0x3d6f5f60, 0x7538, 0x11d3, {0x8d, 0x5b, 0x00, 0x10, 0x4b, 0x35, 0xe7, 0xef}},
	CALLBACK2 = {0x250e5eea, 0xdb5c, 0x4c76, {0xb6, 0xf3, 0x8c, 0x46, 0xf1, 0x2e, 0x32, 0x03}},
	ICORDEBUG = {0x3d6f5f61, 0x7538, 0x11d3, {0x8d, 0x5b, 0x00, 0x10, 0x4b, 0x35, 0xe7, 0xef}},
	ILFRAME = {0x03e26311, 0x4f76, 0x11d3, {0x88, 0xc6, 0x00, 0x60, 0x97, 0x94, 0x54, 0x18}},
	METADATA = {0x7dac8207, 0xd3ae, 0x4c75, {0x9b, 0x67, 0x92, 0x80, 0x1a, 0x49, 0x7d, 0x44}};
enum { BREAKPOINT = 0, STEP_COMPLETE = 1, EXCEPTION = 3, EXIT_PROCESS = 7, LOAD_MODULE = 10, CALLBACK_2 = 100 };

/* The callbacks' events, noted (ClrStop.tla, Callback): the main thread takes them in turn */
enum { NOTED = 256 };
typedef struct { int kind; Obj *a, *b; } Noted;
static Noted noted[NOTED];
static unsigned head, tail;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int bell[2];   /* a byte written: an event is noted, or the runtime started */

static void note(int kind, Obj *a, Obj *b)
{
	/* the objects the main thread looks at stay alive until it has: a thread, a module */
	if (kind == BREAKPOINT || kind == STEP_COMPLETE || kind == EXCEPTION || kind == LOAD_MODULE) CALL0(a, 1);
	pthread_mutex_lock(&lock);
	if (tail - head == NOTED) abort();   /* one callback at a time until a Continue: never more than a few */
	noted[tail++ % NOTED] = (Noted){kind, a, b};
	pthread_mutex_unlock(&lock);
	if (write(bell[1], "", 1) < 0) abort();
}

/* ICorDebugManagedCallback's methods take the app domain (or the process) first; the ones looked at have the thread or the
   module next and the breakpoint, the stepper or the exception's unhandledness after it */
#define CB(n) static HR cb##n(Obj *s, Obj *d, Obj *a, Obj *b) { (void)s, (void)d; note(n, n == EXIT_PROCESS ? d : a, b); return 0; }
#define CB2(n) static HR cbb##n(Obj *s, Obj *d, Obj *a) { (void)s, (void)d, (void)a; note(CALLBACK_2 + n, NULL, NULL); return 0; }
CB(0) CB(1) CB(2) CB(3) CB(4) CB(5) CB(6) CB(7) CB(8) CB(9) CB(10) CB(11) CB(12) CB(13) CB(14) CB(15) CB(16) CB(17) CB(18) CB(19) CB(20) CB(21) CB(22) CB(23) CB(24) CB(25)
CB2(0) CB2(1) CB2(2) CB2(3) CB2(4) CB2(5) CB2(6) CB2(7)
static Obj handler, handler2;
static HR qi(Obj *s, const Guid *g, void **out)
{
	(void)s;
	*out = !memcmp(g, &IUNKNOWN, 16) || !memcmp(g, &CALLBACK1, 16) ? &handler : !memcmp(g, &CALLBACK2, 16) ? &handler2 : NULL;
	return *out ? 0 : (HR)0x80004002;   /* E_NOINTERFACE */
}
static uint32_t ref(Obj *s) { (void)s; return 1; }
static void *table1[] = {qi, ref, ref, cb0, cb1, cb2, cb3, cb4, cb5, cb6, cb7, cb8, cb9, cb10, cb11, cb12, cb13, cb14, cb15, cb16, cb17, cb18, cb19, cb20, cb21, cb22, cb23, cb24, cb25};
static void *table2[] = {qi, ref, ref, cbb0, cbb1, cbb2, cbb3, cbb4, cbb5, cbb6, cbb7};

static Obj *cordb, *process, *app;   /* the program's own module, once loaded */
static uint32_t pid;
static int reaped, status;   /* the program's exit status, once a waitpid has taken it */

/* The runtime's debugging code (dbgshim's) waits for the program itself and so takes its exit status: this program's waitpid,
   which the link exports to it, keeps the status (netcoredbg does the same, its waitpid.cpp) */
pid_t waitpid(pid_t p, int *st, int options)
{
	int got;
	pid_t r = (pid_t)syscall(SYS_wait4, p, &got, options, NULL);
	if (r > 0 && st) *st = got;
	pthread_mutex_lock(&lock);
	if (r > 0 && (uint32_t)r == pid && (WIFEXITED(got) || WIFSIGNALED(got))) reaped = 1, status = got;
	pthread_mutex_unlock(&lock);
	return r;
}
static HR started = 1;
static void startup(Obj *unk, void *arg, HR hr)
{
	(void)arg;
	if (!hr) hr = CALL(unk, 0, HR (*)(Obj *, const Guid *, void **), &ICORDEBUG, (void **)&cordb);
	started = hr;
	if (write(bell[1], "", 1) < 0) abort();
}

/* the program's assembly and its PDB */
static char dll[4096];
static unsigned char *pdb_bytes;
static Ppdb pdb;
static int have_pdb;

/* A breakpoint of a place, made once the module is loaded, active while a run names it */
static struct { uint64_t at; Obj *bp; } *bps;
static uint32_t nbps;
static uint64_t run_at[ASK_MOST * 64];
static uint32_t run_count;

/* Method row m's sequence points into v (cap of them): how many, 0 for none */
static long points(uint32_t m, PpdbPoint *v, size_t cap) { long k = have_pdb ? ppdb_points(&pdb, m, v, cap) : -1; return k < 0 ? 0 : k; }

/* The sequence point that holds IL offset il of method m: the last at or before it, hidden ones too; NULL: none */
static PpdbPoint *point_at(uint32_t m, uint32_t il, PpdbPoint *v, size_t cap)
{
	long k = points(m, v, cap);
	PpdbPoint *p = NULL;
	for (long i = 0; i < k; i += 1) if (v[i].il <= il && (!p || v[i].il >= p->il)) p = &v[i];
	return p;
}

static void make(uint64_t at)
{
	Obj *fn = NULL, *code = NULL, *bp = NULL;
	for (uint32_t i = 0; i < nbps; i += 1) if (bps[i].at == at) return;
	if (!app || CALL(app, 9, HR (*)(Obj *, uint32_t, Obj **), 0x06000000u | (uint32_t)(at >> 32), &fn)) return;   /* GetFunctionFromToken */
	if (!CALL(fn, 6, HR (*)(Obj *, Obj **), &code) && !CALL(code, 7, HR (*)(Obj *, uint32_t, Obj **), (uint32_t)at, &bp)) {   /* GetILCode, CreateBreakpoint */
		void *n = realloc(bps, (nbps + 1) * sizeof *bps);
		if (n) bps = n, bps[nbps].at = at, bps[nbps++].bp = bp;
		else RELEASE(bp);
	}
	RELEASE(code), RELEASE(fn);
}

/* The run's breakpoints made where the module is loaded, active, the others not */
static void arm(void)
{
	for (uint32_t i = 0; i < run_count; i += 1) make(run_at[i]);
	for (uint32_t i = 0; i < nbps; i += 1) {
		int on = 0;
		for (uint32_t k = 0; k < run_count && !on; k += 1) on = run_at[k] == bps[i].at;
		CALL(bps[i].bp, 3, HR (*)(Obj *, int), on);   /* Activate */
	}
}

static char *utf8(const char16_t *w, uint32_t n, char *out, size_t cap)
{
	size_t k = 0;
	for (uint32_t i = 0; i < n && w[i] && k + 1 < cap; i += 1) out[k++] = w[i] < 0x80 ? (char)w[i] : '?';
	out[k] = 0;
	return out;
}

/* The innermost frame of thread t: its method row and IL offset as a place; 0: no IL frame (or not of the program's module) */
static uint64_t where(Obj *t, Obj **module)
{
	Obj *fr = NULL, *il = NULL, *fn = NULL;
	uint32_t tok = 0, off = 0;
	int map = 0;
	uint64_t at = 0;
	if (CALL(t, 15, HR (*)(Obj *, Obj **), &fr) || !fr) return 0;   /* GetActiveFrame */
	if (!CALL(fr, 0, HR (*)(Obj *, const Guid *, void **), &ILFRAME, (void **)&il) && !CALL(il, 11, HR (*)(Obj *, uint32_t *, int *), &off, &map)
	    && !CALL(fr, 6, HR (*)(Obj *, uint32_t *), &tok) && !CALL(fr, 5, HR (*)(Obj *, Obj **), &fn)) {   /* GetIP, GetFunctionToken, GetFunction */
		CALL(fn, 3, HR (*)(Obj *, Obj **), module);   /* GetModule */
		at = (uint64_t)(tok & 0xffffff) << 32 | off;
	}
	RELEASE(fn), RELEASE(il), RELEASE(fr);
	return at;
}

/* the stepper of the step under way, its thread and kind (engine.h) */
static Obj *stepper;
static uint32_t step_thread;
static int step_how;

/* A step of thread t from where it stands: over or into the line's IL range, or out of its frame (ICorDebugStepper's StepRange and StepOut,
   with its ranges in IL; no stop in code without a mapping, nor in the runtime's interceptors) */
static int step(Obj *t, int how)
{
	PpdbPoint v[1024], *p;
	Obj *m = NULL;
	uint64_t at = where(t, &m);
	struct { uint32_t a, z; } range = {0, 0};
	if (how != ENGINE_STEP_OUT && m == app && (p = point_at((uint32_t)(at >> 32), (uint32_t)at, v, 1024))) {
		range.a = p->il, range.z = UINT32_MAX;
		long k = points((uint32_t)(at >> 32), v, 1024);
		for (long i = 0; i < k; i += 1) if (v[i].il > p->il && v[i].il < range.z) range.z = v[i].il;   /* to the next point */
	}
	RELEASE(m);
	RELEASE(stepper), stepper = NULL;
	if (CALL(t, 12, HR (*)(Obj *, Obj **), &stepper)) return -1;   /* CreateStepper */
	CALL(stepper, 5, HR (*)(Obj *, int), 0), CALL(stepper, 6, HR (*)(Obj *, int), 0), CALL(stepper, 10, HR (*)(Obj *, int), 1);   /* intercept none, stop unmapped none, ranges in IL */
	return how == ENGINE_STEP_OUT || !range.z ? (HR)CALL0(stepper, 9) : CALL(stepper, 8, HR (*)(Obj *, int, const void *, uint32_t), how == ENGINE_STEP_INTO_LINE, &range, 1);
}

/* The editor's messages: a 4-byte length, then the message */
static union { uint64_t align[QUEUE_BYTES / 8]; SessionCommand c; } cmd;
static union { uint64_t align[QUEUE_BYTES / 8]; SessionEvent ev; } out;
enum { ROOM = QUEUE_BYTES - 8 - sizeof(SessionEvent) };

static int in = 0, out_fd = 1;   /* the editor's messages; the program's output comes on fds 1 and 2 */

static int whole(int fd, void *b, size_t n, int w)
{
	for (size_t k = 0; k < n;) {
		ssize_t r = w ? write(fd, (char *)b + k, n - k) : read(fd, (char *)b + k, n - k);
		if (r <= 0) return -1;
		k += (size_t)r;
	}
	return 0;
}

static void tell(SessionEvent ev)
{
	uint32_t n = (uint32_t)sizeof ev + ev.answer;
	out.ev = ev;
	if (whole(out_fd, &n, 4, 1) || whole(out_fd, &out, n, 1)) exit(1);   /* the editor is gone */
}

static uint32_t command(void)
{
	uint32_t n;
	if (whole(in, &n, 4, 0) || n < sizeof(SessionCommand) || n > sizeof cmd || whole(in, &cmd, n, 0)) return 0;
	return n;
}

/* ASK_PLACES: file:line, the file matched by the end of a document's path part by part */
static uint32_t places(const char *text, uint64_t *v, uint32_t cap)
{
	const char *colon = strrchr(text, ':');
	char doc[4096];
	PpdbPoint p[1024];
	uint32_t n = 0, line = colon ? (uint32_t)atoi(colon + 1) : 0;
	size_t fl = colon ? (size_t)(colon - text) : 0;
	for (uint32_t m = 1; have_pdb && line && m <= ppdb_methods(&pdb); m += 1) {
		long k = points(m, p, 1024);
		const PpdbPoint *best = NULL;
		for (long i = 0; i < k; i += 1)
			if (p[i].line == line && (!best || p[i].il < best->il)) best = &p[i];
		long dl = best ? ppdb_doc(&pdb, best->doc, doc, sizeof doc) : -1;
		if (dl < (long)fl || strncmp(doc + dl - fl, text, fl) || (dl > (long)fl && doc[dl - fl - 1] != '/' && doc[dl - fl - 1] != '\\')) continue;
		if (n < cap) v[n++] = (uint64_t)m << 32 | best->il;
	}
	return n;
}

/* ASK_STACK: the thread's managed frames, from `first`, at most `most` */
static uint32_t stack(const Ask *a, AskFrame *f, uint32_t cap)
{
	Obj *t = NULL, *chains = NULL, *chain = NULL;
	uint32_t n = 0, got, k = 0;
	if (!process || CALL(process, 15, HR (*)(Obj *, uint32_t, Obj **), a->thread, &t) || CALL(t, 13, HR (*)(Obj *, Obj **), &chains)) { RELEASE(t); return 0; }   /* GetThread, EnumerateChains */
	while (n < cap && n < a->most && !CALL(chains, 7, HR (*)(Obj *, uint32_t, Obj **, uint32_t *), 1, &chain, &got) && got) {   /* Next */
		Obj *frames = NULL, *fr = NULL;
		int managed = 0;
		CALL(chain, 10, HR (*)(Obj *, int *), &managed);   /* IsManaged */
		if (managed && !CALL(chain, 11, HR (*)(Obj *, Obj **), &frames))   /* EnumerateFrames */
			while (n < cap && n < a->most && !CALL(frames, 7, HR (*)(Obj *, uint32_t, Obj **, uint32_t *), 1, &fr, &got) && got) {
				Obj *il = NULL, *fn = NULL, *m = NULL, *md = NULL;
				uint32_t tok = 0, off = 0, cls = 0, len = 0;
				int map = 0;
				char16_t w[512];
				AskFrame *x = &f[n];
				if (!CALL(fr, 0, HR (*)(Obj *, const Guid *, void **), &ILFRAME, (void **)&il) && k++ >= a->first) {
					memset(x, 0, sizeof *x);
					CALL(il, 11, HR (*)(Obj *, uint32_t *, int *), &off, &map), CALL(fr, 6, HR (*)(Obj *, uint32_t *), &tok);
					x->addr = (uint64_t)(tok & 0xffffff) << 32 | off;
					if (!CALL(fr, 5, HR (*)(Obj *, Obj **), &fn) && !CALL(fn, 3, HR (*)(Obj *, Obj **), &m)) {
						char path[4096];   /* GetName: its full path; Call Stack's module is its file's name */
						if (!CALL(m, 6, HR (*)(Obj *, uint32_t, uint32_t *, char16_t *), 512, &len, w)) utf8(w, len, path, sizeof path), snprintf(x->module, sizeof x->module, "%.31s", strrchr(path, '/') ? strrchr(path, '/') + 1 : path);
						if (!CALL(m, 14, HR (*)(Obj *, const Guid *, Obj **), &METADATA, &md)) {   /* GetMetaDataInterface */
							char name[256], type[256] = "";
							if (!CALL(md, 30, HR (*)(Obj *, uint32_t, uint32_t *, char16_t *, uint32_t, uint32_t *, void *, void *, void *, void *, void *), tok, &cls, w, 256, &len, 0, 0, 0, 0, 0))   /* GetMethodProps */
								utf8(w, len, name, sizeof name);
							else strcpy(name, "?");
							if (cls && !CALL(md, 12, HR (*)(Obj *, uint32_t, char16_t *, uint32_t, uint32_t *, void *, void *), cls, w, 256, &len, 0, 0))   /* GetTypeDefProps */
								utf8(w, len, type, sizeof type);
							snprintf(x->name, sizeof x->name, "%.40s%s%.50s", type, *type ? "." : "", name);   /* cut to fit (ask.h) */
						}
						PpdbPoint v[1024], *p;
						if (m == app && (p = point_at(tok & 0xffffff, off, v, 1024)) && p->line != PPDB_HIDDEN && ppdb_doc(&pdb, p->doc, x->file, sizeof x->file) > 0) x->line = p->line;
					}
					n += 1;
				}
				RELEASE(md), RELEASE(m), RELEASE(fn), RELEASE(il), RELEASE(fr);
			}
		RELEASE(frames), RELEASE(chain);
	}
	RELEASE(chains), RELEASE(t);
	return n;
}

static uint32_t threads(uint32_t *ids, uint32_t cap)
{
	Obj *e = NULL, *t = NULL;
	uint32_t n = 0, got;
	if (!process || CALL(process, 7, HR (*)(Obj *, Obj **), &e)) return 0;   /* EnumerateThreads */
	while (n < cap && !CALL(e, 7, HR (*)(Obj *, uint32_t, Obj **, uint32_t *), 1, &t, &got) && got) CALL(t, 4, HR (*)(Obj *, uint32_t *), &ids[n++]), RELEASE(t);
	RELEASE(e);
	return n;
}

static void answer(uint32_t n, int stopped)
{
	const Ask *a = (const Ask *)(&cmd.c + 1);
	SessionEvent ev = {.asked = true, .stale = !stopped};
	void *to = &out.ev + 1;
	if (n < sizeof(SessionCommand) + sizeof *a) return tell(ev);
	ev.tag = a->tag;
	if (stopped && a->kind == ASK_STACK) ev.answer = (uint32_t)sizeof(AskFrame) * stack(a, to, ROOM / sizeof(AskFrame));
	if (stopped && a->kind == ASK_THREADS) ev.answer = 4 * threads(to, ROOM / 4);
	if (a->kind == ASK_PLACES) {   /* from the PDB alone: asked before the program has started too */
		((char *)&cmd)[n - 1] = 0;
		ev.answer = 8 * places((const char *)(a + 1), to, ROOM / 8), ev.stale = 0;
	}
	tell(ev);
}

static int ends(const char *s, const char *x) { size_t a = strlen(s), b = strlen(x); return a >= b && !strcmp(s + a - b, x); }

/* OPEN: the program (a command line whose first .dll word is its assembly) started under dbgshim, its PDB read */
static int open_program(const char *line)
{
	void *h = NULL;
	const char *shim = getenv("HOMEROS_DBGSHIM");
	char path[4096];
	ssize_t k = readlink("/proc/self/exe", path, sizeof path - 32);
	if (shim) h = dlopen(shim, RTLD_NOW);
	if (!h && k > 0) path[k] = 0, strcpy(strrchr(path, '/') + 1, "libdbgshim.so"), h = dlopen(path, RTLD_NOW);   /* beside this program */
	if (!h) h = dlopen("libdbgshim.so", RTLD_NOW);
	HR (*launch)(char16_t *, int, void *, const char16_t *, uint32_t *, void **) = h ? (HR (*)(char16_t *, int, void *, const char16_t *, uint32_t *, void **))dlsym(h, "CreateProcessForLaunch") : NULL;
	HR (*reg)(uint32_t, void (*)(Obj *, void *, HR), void *, void **) = h ? (HR (*)(uint32_t, void (*)(Obj *, void *, HR), void *, void **))dlsym(h, "RegisterForRuntimeStartup") : NULL;
	HR (*resume)(void *) = h ? (HR (*)(void *))dlsym(h, "ResumeProcess") : NULL;
	if (!launch || !reg || !resume) return fprintf(stderr, "homeros-clr: no dbgshim (HOMEROS_DBGSHIM, or libdbgshim.so beside homeros-clr)\n"), -1;
	/* the assembly: the first word ending in .dll, quoted or not (as dbgshim splits the line); its PDB beside it */
	const char *w = line;
	for (const char *e; *w; w = e + (*e == '"'), w += strspn(w, " ")) {
		int q = *w == '"';
		w += q, e = w + strcspn(w, q ? "\"" : " ");
		snprintf(dll, sizeof dll, "%.*s", (int)(e - w), w);
		if (ends(dll, ".dll")) break;
		*dll = 0;
	}
	if (*dll) {
		char p[4100];
		snprintf(p, sizeof p, "%.*s.pdb", (int)strlen(dll) - 4, dll);
		FILE *f = fopen(p, "rb");
		long n = f && !fseek(f, 0, SEEK_END) ? ftell(f) : -1;
		if (n > 0 && (pdb_bytes = malloc((size_t)n)) && !fseek(f, 0, SEEK_SET) && fread(pdb_bytes, 1, (size_t)n, f) == (size_t)n) have_pdb = !ppdb_open(&pdb, pdb_bytes, (size_t)n);
		if (f) fclose(f);
	}
	char16_t wl[4096];
	uint32_t i = 0;
	void *rh, *token;
	for (; line[i] && i + 1 < 4096; i += 1) wl[i] = (unsigned char)line[i];
	wl[i] = 0;
	if (launch(wl, 1, NULL, NULL, &pid, &rh) || reg(pid, startup, NULL, &token)) return -1;
	resume(rh);
	char c;
	while (started == 1 && read(bell[0], &c, 1) == 1) {}
	if (started) return fprintf(stderr, "homeros-clr: the runtime did not start for debugging (0x%x)\n", (unsigned)started), -1;
	handler.v = table1, handler2.v = table2;
	if (CALL0(cordb, 3) || CALL(cordb, 5, HR (*)(Obj *, Obj *), &handler) || CALL(cordb, 8, HR (*)(Obj *, uint32_t, int, Obj **), pid, 0, &process)) return -1;   /* Initialize, SetManagedHandler, DebugActiveProcess */
	return 0;
}

int main(void)
{
	/* HELD: no event of the callbacks is taken; owed: a Continue is, for the stop the editor was told of (an event taken, or a Stop) */
	enum { NONE, HELD, RUNNING, DONE } state = NONE;
	int owed = 0, quit = 0, output[2], null = open("/dev/null", O_RDONLY);
	char line[ROOM];
	size_t had = 0;
	/* the program gets no input and writes to a pipe of this program's, whose lines go to the editor's Output as messages (Visual
	   Studio's console window); the messages move to fds of their own, which it does not inherit */
	in = fcntl(0, F_DUPFD_CLOEXEC, 3), out_fd = fcntl(1, F_DUPFD_CLOEXEC, 3);
	if (in < 0 || out_fd < 0 || null < 0 || pipe2(bell, O_CLOEXEC) || pipe2(output, O_CLOEXEC) || dup2(null, 0) < 0 || dup2(output[1], 1) < 0 || dup2(output[1], 2) < 0) return 1;
	close(output[1]), close(null);
	while (!quit || state == RUNNING) {
		struct pollfd fds[3] = {{in, POLLIN, 0}, {output[0], POLLIN, 0}, {bell[0], POLLIN, 0}};
		if (poll(fds, state == RUNNING ? 3 : 2, -1) < 0) continue;
		if (fds[1].revents) {   /* the program's output: each whole line a message (a line longer than one is cut into several) */
			ssize_t r = read(output[0], line + had, sizeof line - had);
			if (r <= 0) continue;   /* (this program holds its write end: it never ends) */
			had += (size_t)r;
			for (char *nl; (nl = memchr(line, '\n', had)) || had == sizeof line;) {
				size_t k = nl ? (size_t)(nl - line) : had;
				memcpy(&out.ev + 1, line, k);
				if (!quit) tell((SessionEvent){.said = true, .answer = (uint32_t)k});
				had -= k + !!nl, memmove(line, line + k + !!nl, had);
			}
			continue;
		}
		if (state == RUNNING && fds[2].revents) {   /* an event of the callbacks: continued at once unless it is a stop */
			char c;
			if (read(bell[0], &c, 1) != 1) return 1;
			pthread_mutex_lock(&lock);
			int have = head != tail;
			Noted e = have ? noted[head++ % NOTED] : (Noted){0};
			pthread_mutex_unlock(&lock);
			if (!have) continue;
			TargetEvent stop = {.kind = TARGET_RUNNING};
			Obj *m = NULL;
			char16_t w[1024];
			uint32_t n = 0;
			char name[4096];
			if (e.kind == LOAD_MODULE && !app && !CALL(e.a, 6, HR (*)(Obj *, uint32_t, uint32_t *, char16_t *), 1024, &n, w) && ends(utf8(w, n, name, sizeof name), strrchr(dll, '/') ? strrchr(dll, '/') : dll))   /* the runtime names it by its full path */
				CALL0(e.a, 1), app = e.a, arm();
			if (e.kind == BREAKPOINT || e.kind == STEP_COMPLETE || e.kind == EXCEPTION) {
				CALL(e.a, 4, HR (*)(Obj *, uint32_t *), &stop.thread);   /* GetID */
				stop.addr = where(e.a, &m);
				int mine = 0;
				for (uint32_t i = 0; e.kind == BREAKPOINT && i < run_count && !mine; i += 1) mine = run_at[i] == stop.addr;
				PpdbPoint v[1024], *p = m == app ? point_at((uint32_t)(stop.addr >> 32), (uint32_t)stop.addr, v, 1024) : NULL;
				if (e.kind == BREAKPOINT && mine) stop.kind = TARGET_TRAP;
				else if (e.kind == STEP_COMPLETE && m == app && p && p->line != PPDB_HIDDEN) stop.kind = TARGET_STEP;
				else if (e.kind == STEP_COMPLETE) step(e.a, m == app ? step_how : ENGINE_STEP_OUT);   /* compiler code (a hidden line) or none of the program's: on, as Visual Studio's Just My Code */
				else if (e.kind == EXCEPTION && e.b) stop.kind = TARGET_EXCEPTION, stop.unhandled = 1;   /* the first chance passes, the unhandled stops */
			}
			int st;
			if (e.kind == EXIT_PROCESS) {   /* dbgshim's launch made it this program's child, which the runtime's debugging code reaps itself */
				waitpid((pid_t)pid, &st, 0);   /* noted by waitpid, unless the runtime's took it before */
				pthread_mutex_lock(&lock);
				stop.kind = TARGET_EXIT, stop.code = reaped && WIFEXITED(status) ? (uint64_t)WEXITSTATUS(status) : 0;
				pthread_mutex_unlock(&lock);
			}
			RELEASE(m);
			if (e.kind == BREAKPOINT || e.kind == STEP_COMPLETE || e.kind == EXCEPTION || e.kind == LOAD_MODULE) RELEASE(e.a);
			if (stop.kind == TARGET_RUNNING) { CALL(process, 4, HR (*)(Obj *, int), 0); continue; }   /* Continue */
			state = stop.kind == TARGET_EXIT ? DONE : HELD, owed = state == HELD;
			if (!quit) tell((SessionEvent){.stop = stop});
			continue;
		}
		if (!fds[0].revents) continue;
		uint32_t n = command();
		if (!n) cmd.c.kind = SESSION_QUIT, in = -1;   /* the editor is gone: not polled again */
		if (cmd.c.kind == SESSION_OPEN && state == NONE) {
			((char *)&cmd)[n - 1] = 0;
			int ok = n > sizeof cmd.c && !open_program((const char *)(&cmd.c + 1));
			state = ok ? HELD : DONE;   /* held at its start: its first events wait for the first run */
			tell((SessionEvent){.stop = {.kind = ok ? TARGET_MODULE : TARGET_EXIT}});
		} else if (cmd.c.kind == SESSION_RUN && state == HELD) {
			run_count = cmd.c.count < sizeof run_at / 8 ? cmd.c.count : (uint32_t)(sizeof run_at / 8);
			memcpy(run_at, &cmd.c + 1, 8 * (size_t)run_count);
			arm();
			Obj *t = NULL;
			if (cmd.c.how != ENGINE_RUN && (CALL(process, 15, HR (*)(Obj *, uint32_t, Obj **), cmd.c.thread, &t) || step(t, step_how = (int)cmd.c.how))) {
				RELEASE(t);
				tell((SessionEvent){.stop = {.kind = TARGET_STEP, .thread = cmd.c.thread}});   /* no step from here: it stays */
				continue;
			}
			RELEASE(t);
			step_thread = cmd.c.thread, state = RUNNING;
			if (owed) owed = 0, CALL(process, 4, HR (*)(Obj *, int), 0);   /* Continue */
		} else if (cmd.c.kind == SESSION_HALT && state == RUNNING) {
			if (!CALL(process, 3, HR (*)(Obj *, uint32_t), 0xffffffff)) state = HELD, owed = 1, tell((SessionEvent){.stop = {.kind = TARGET_HALT, .thread = step_thread}});
		} else if (cmd.c.kind == SESSION_ASK) answer(n, state == HELD);
		else if (cmd.c.kind == SESSION_QUIT) {
			quit = 1;   /* Terminate, from any state the process is in: its ExitProcess comes (DONE), the events before it continued */
			if (state == HELD || state == RUNNING) CALL(process, 10, HR (*)(Obj *, uint32_t), 0), state = RUNNING, owed = 0;
		}
	}
	if (cordb) CALL0(cordb, 4);   /* Terminate */
	tell((SessionEvent){.gone = true});
	return 0;
}
