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

   First slice: launch, F5 to breakpoints, F10, F11, Shift+F11, Shift+F5, Ctrl-C, the Call Stack, the
   threads, Locals and Watch; Set Next Statement, Run To Cursor, conditions, Memory and the
   Disassembly are not here yet (an ask of them has an empty answer). */
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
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
#include "uni.h"

typedef int32_t HR;
typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } Guid;
typedef struct Obj { void **v; } Obj;
/* method i of a COM object's table (the order of cordebug.h's and cor.h's Vtbl structs) */
#define CALL(o, i, T, ...) ((T)((Obj *)(o))->v[i])((Obj *)(o), __VA_ARGS__)
#define CALL0(o, i) ((uint32_t (*)(Obj *))((Obj *)(o))->v[i])((Obj *)(o))
#define RELEASE(o) ((o) ? (void)CALL0(o, 2) : (void)0)
#define QI(o, iid, out) CALL(o, 0, HR (*)(Obj *, const Guid *, void **), iid, (void **)(out))   /* QueryInterface */
static const Guid IUNKNOWN = {0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}},
	CALLBACK1 = {0x3d6f5f60, 0x7538, 0x11d3, {0x8d, 0x5b, 0x00, 0x10, 0x4b, 0x35, 0xe7, 0xef}},
	CALLBACK2 = {0x250e5eea, 0xdb5c, 0x4c76, {0xb6, 0xf3, 0x8c, 0x46, 0xf1, 0x2e, 0x32, 0x03}},
	ICORDEBUG = {0x3d6f5f61, 0x7538, 0x11d3, {0x8d, 0x5b, 0x00, 0x10, 0x4b, 0x35, 0xe7, 0xef}},
	ILFRAME = {0x03e26311, 0x4f76, 0x11d3, {0x88, 0xc6, 0x00, 0x60, 0x97, 0x94, 0x54, 0x18}},
	METADATA = {0x7dac8207, 0xd3ae, 0x4c75, {0x9b, 0x67, 0x92, 0x80, 0x1a, 0x49, 0x7d, 0x44}},
	GENERIC = {0xcc7bcaf8, 0x8a68, 0x11d2, {0x98, 0x3c, 0x00, 0x00, 0xf8, 0x08, 0x34, 0x2d}},
	REFERENCE = {0xcc7bcaf9, 0x8a68, 0x11d2, {0x98, 0x3c, 0x00, 0x00, 0xf8, 0x08, 0x34, 0x2d}},
	STRING = {0xcc7bcafd, 0x8a68, 0x11d2, {0x98, 0x3c, 0x00, 0x00, 0xf8, 0x08, 0x34, 0x2d}},
	ARRAY = {0x0405b0df, 0xa660, 0x11d2, {0xbd, 0x02, 0x00, 0x00, 0xf8, 0x08, 0x49, 0xbd}},
	OBJECT = {0x18ad3d6e, 0xb7d2, 0x11d2, {0xbd, 0x04, 0x00, 0x00, 0xf8, 0x08, 0x49, 0xbd}},
	STEPPER2 = {0xc5b6e9c3, 0xe7d1, 0x4a8e, {0x87, 0x3b, 0x7f, 0x04, 0x7f, 0x07, 0x06, 0xf7}},
	MODULE2 = {0x7fcc5fb5, 0x49c0, 0x41de, {0x99, 0x38, 0x3b, 0x88, 0xb5, 0xb9, 0xad, 0xd7}},
	VALUE2 = {0x5e0b54e7, 0xd88a, 0x4626, {0x94, 0x20, 0xa6, 0x91, 0xe0, 0xa7, 0x8b, 0x49}};
enum { BREAKPOINT = 0, STEP_COMPLETE = 1, EXCEPTION = 3, EXIT_PROCESS = 7, LOAD_MODULE = 10, CALLBACK_2 = 100 };
enum { STEP_RETURN = 1, STEP_CALL = 2 };   /* CorDebugStepReason */

/* The callbacks' events, noted (ClrStop.tla, Callback): the main thread takes them in turn */
enum { NOTED = 256 };
typedef struct { int kind; Obj *a, *b; int why; } Noted;   /* why: a step's reason, an exception's unhandledness */
static Noted noted[NOTED];
static unsigned head, tail;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int bell[2];   /* a byte written: an event is noted, or the runtime started */

static void note(int kind, Obj *a, Obj *b, int why)
{
	/* the objects the main thread looks at stay alive until it has: a thread, a module */
	if (kind == BREAKPOINT || kind == STEP_COMPLETE || kind == EXCEPTION || kind == LOAD_MODULE) CALL0(a, 1);
	pthread_mutex_lock(&lock);
	if (tail - head == NOTED) abort();   /* one callback at a time until a Continue: never more than a few */
	noted[tail++ % NOTED] = (Noted){kind, a, b, why};
	pthread_mutex_unlock(&lock);
	if (write(bell[1], "", 1) < 0) abort();
}

/* ICorDebugManagedCallback's methods take the app domain (or the process) first; the ones looked at have the thread or the
   module next and the breakpoint, the stepper or the exception's unhandledness (a BOOL: its 32 bits alone) after it, and a step's reason last */
#define CB(n) static HR cb##n(Obj *s, Obj *d, Obj *a, Obj *b, int r) { (void)s, (void)d; note(n, n == EXIT_PROCESS ? d : a, b, n == STEP_COMPLETE ? r : n == EXCEPTION ? (int)(uint32_t)(uintptr_t)b : 0); return 0; }
#define CB2(n) static HR cbb##n(Obj *s, Obj *d, Obj *a) { (void)s, (void)d, (void)a; note(CALLBACK_2 + n, NULL, NULL, 0); return 0; }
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
	if (!hr) hr = QI(unk, &ICORDEBUG, &cordb);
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

/* The sequence point that holds IL offset il of method m: the last at or before it, hidden ones too unless seen (a frame's line:
   a halt in a loop's test, a hidden point, is on the line before it, as netcoredbg's); NULL: none */
static PpdbPoint *point_at(uint32_t m, uint32_t il, PpdbPoint *v, size_t cap, int seen)
{
	long k = points(m, v, cap);
	PpdbPoint *p = NULL;
	for (long i = 0; i < k; i += 1) if (v[i].il <= il && (!p || v[i].il >= p->il) && !(seen && v[i].line == PPDB_HIDDEN)) p = &v[i];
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

/* UTF-16 as the runtime gives names and strings, as UTF-8, cut at a whole character; a lone surrogate is U+FFFD */
static char *utf8(const char16_t *w, uint32_t n, char *out, size_t cap)
{
	size_t k = 0;
	unsigned char b[4];
	for (uint32_t i = 0; i < n && w[i]; i += 1) {
		unsigned c = w[i];
		if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && w[i + 1] >= 0xDC00 && w[i + 1] < 0xE000) c = 0x10000 + (c - 0xD800) * 0x400 + (w[++i] - 0xDC00);
		else if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
		size_t l = (size_t)uni_put(b, c);
		if (k + l >= cap) break;
		memcpy(out + k, b, l), k += l;
	}
	out[k] = 0;
	return out;
}

/* A frame's method row and IL offset, and its module (the caller's to release) */
static uint64_t at_frame(Obj *fr, Obj *il, Obj **m)
{
	Obj *fn = NULL;
	uint32_t tok = 0, off = 0;
	int map = 0;
	*m = NULL;
	CALL(il, 11, HR (*)(Obj *, uint32_t *, int *), &off, &map), CALL(fr, 6, HR (*)(Obj *, uint32_t *), &tok);   /* GetIP, GetFunctionToken */
	if (!CALL(fr, 5, HR (*)(Obj *, Obj **), &fn)) CALL(fn, 3, HR (*)(Obj *, Obj **), m);   /* GetFunction, GetModule */
	RELEASE(fn);
	return (uint64_t)(tok & 0xffffff) << 32 | off;
}

/* The innermost frame of thread t: its method row and IL offset as a place; 0: no IL frame */
static uint64_t where(Obj *t, Obj **module)
{
	Obj *fr = NULL, *il = NULL;
	uint64_t at = 0;
	if (!CALL(t, 15, HR (*)(Obj *, Obj **), &fr) && fr && !QI(fr, &ILFRAME, &il)) at = at_frame(fr, il, module);   /* GetActiveFrame */
	RELEASE(il), RELEASE(fr);
	return at;
}

/* the stepper of the step under way, its thread and kind (engine.h) */
static Obj *stepper;
static int step_how, over;   /* over: stepping out of code stepped into that Visual Studio steps over */
static void unstep(void) { if (stepper) CALL0(stepper, 4), RELEASE(stepper), stepper = NULL; }   /* Deactivate: a step a stop cut short ends, as netcoredbg's */

/* A step of thread t from where it stands: over or into the line's IL range, or out of its frame (ICorDebugStepper's StepRange and StepOut,
   with its ranges in IL; no stop in code without a mapping, nor in the runtime's interceptors); a Just My Code stepper, as Visual Studio's
   and netcoredbg's: it stops only in the program's module, the one marked so (a step into the framework's code goes on past it) */
static int step(Obj *t, int how)
{
	PpdbPoint v[1024], *p;
	Obj *m = NULL;
	uint64_t at = where(t, &m);
	struct { uint32_t a, z; } range = {0, 0};
	if (how != ENGINE_STEP_OUT && m == app && (p = point_at((uint32_t)(at >> 32), (uint32_t)at, v, 1024, 0))) {
		range.a = p->il, range.z = UINT32_MAX;
		long k = points((uint32_t)(at >> 32), v, 1024);
		for (long i = 0; i < k; i += 1) if (v[i].il > p->il && v[i].il < range.z) range.z = v[i].il;   /* to the next point */
	}
	RELEASE(m);
	unstep();
	Obj *jmc = NULL;
	if (CALL(t, 12, HR (*)(Obj *, Obj **), &stepper)) return -1;   /* CreateStepper */
	CALL(stepper, 5, HR (*)(Obj *, int), 0), CALL(stepper, 6, HR (*)(Obj *, int), 0), CALL(stepper, 10, HR (*)(Obj *, int), 1);   /* intercept none, stop unmapped none, ranges in IL */
	if (!QI(stepper, &STEPPER2, &jmc)) CALL(jmc, 3, HR (*)(Obj *, int), 1), RELEASE(jmc);   /* SetJMC: after the mask, which it refuses beside a stop in unmapped code */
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

/* The thread's IL frames from number first on, at most most, each given to f in turn: how many */
typedef void Each(Obj *fr, Obj *il, uint32_t n, void *ctx);
static uint32_t frames(uint32_t thread, uint64_t first, uint32_t most, Each *f, void *ctx)
{
	Obj *t = NULL, *chains = NULL, *chain = NULL;
	uint32_t n = 0, got;
	uint64_t k = 0;
	if (!process || CALL(process, 15, HR (*)(Obj *, uint32_t, Obj **), thread, &t) || CALL(t, 13, HR (*)(Obj *, Obj **), &chains)) { RELEASE(t); return 0; }   /* GetThread, EnumerateChains */
	while (n < most && !CALL(chains, 7, HR (*)(Obj *, uint32_t, Obj **, uint32_t *), 1, &chain, &got) && got) {   /* Next */
		Obj *all = NULL, *fr = NULL, *il = NULL;
		int managed = 0;
		CALL(chain, 10, HR (*)(Obj *, int *), &managed);   /* IsManaged */
		if (managed && !CALL(chain, 11, HR (*)(Obj *, Obj **), &all))   /* EnumerateFrames */
			while (n < most && !CALL(all, 7, HR (*)(Obj *, uint32_t, Obj **, uint32_t *), 1, &fr, &got) && got) {
				if (!QI(fr, &ILFRAME, &il) && k++ >= first) f(fr, il, n++, ctx);
				RELEASE(il), RELEASE(fr), il = NULL;
			}
		RELEASE(all), RELEASE(chain);
	}
	RELEASE(chains), RELEASE(t);
	return n;
}

/* A type's name as its metadata has it (namespace and name) */
static void type_name(Obj *m, uint32_t tok, char *out, size_t cap)
{
	Obj *md = NULL;
	char16_t w[256];
	uint32_t len = 0;
	*out = 0;
	if (m && !CALL(m, 14, HR (*)(Obj *, const Guid *, Obj **), &METADATA, &md)   /* GetMetaDataInterface */
	    && !CALL(md, 12, HR (*)(Obj *, uint32_t, char16_t *, uint32_t, uint32_t *, void *, void *), tok, w, 256, &len, 0, 0))   /* GetTypeDefProps */
		utf8(w, len, out, cap);
	RELEASE(md);
}

/* ASK_STACK: Call Stack's frames as Visual Studio writes them, module!Type.Method() Line n */
/* A method's metadata importer (released by the caller), name, class and attributes, by its MethodDef row: 0 if unknown */
static int method(Obj *m, uint32_t row, Obj **md, char *name, size_t cap, uint32_t *cls, uint32_t *attr)
{
	char16_t w[256];
	uint32_t len = 0;
	if (CALL(m, 14, HR (*)(Obj *, const Guid *, Obj **), &METADATA, md)   /* GetMetaDataInterface, GetMethodProps */
	    || CALL(*md, 30, HR (*)(Obj *, uint32_t, uint32_t *, char16_t *, uint32_t, uint32_t *, uint32_t *, void *, void *, void *, void *), row | 0x06000000, cls, w, 256, &len, attr, 0, 0, 0, 0))
		return 0;
	utf8(w, len, name, cap);
	return 1;
}

/* Visual Studio steps over properties and operators: a method of the program's that the compiler marks special and names get_, set_
   or op_ (netcoredbg's step filtering looks the same up, the properties' accessors and the operators' names) */
static int skipped(uint32_t row)
{
	Obj *md = NULL;
	char name[8];
	uint32_t cls, attr = 0;
	int k = method(app, row, &md, name, sizeof name, &cls, &attr) && attr & 0x800 && (!strncmp(name, "get_", 4) || !strncmp(name, "set_", 4) || !strncmp(name, "op_", 3));   /* mdSpecialName */
	RELEASE(md);
	return k;
}

/* The program's module is the user's code, as Just My Code steps it (ICorDebugModule2's SetJMCStatus, as netcoredbg sets it) */
static void jmc(Obj *m)
{
	Obj *m2 = NULL;
	if (!QI(m, &MODULE2, &m2)) CALL(m2, 3, HR (*)(Obj *, int, uint32_t, void *), 1, 0, NULL), RELEASE(m2);
}

static void framed(Obj *fr, Obj *il, uint32_t n, void *ctx)
{
	AskFrame *x = (AskFrame *)ctx + n;
	Obj *m = NULL, *md = NULL;
	uint32_t cls = 0, attr, len = 0;
	char16_t w[512];
	char path[4096], name[256] = "?", type[256] = "";
	memset(x, 0, sizeof *x);
	x->addr = at_frame(fr, il, &m);
	if (!m) return;
	if (!CALL(m, 6, HR (*)(Obj *, uint32_t, uint32_t *, char16_t *), 512, &len, w))   /* GetName: its full path; the module is its file's name */
		utf8(w, len, path, sizeof path), snprintf(x->module, sizeof x->module, "%.31s", strrchr(path, '/') ? strrchr(path, '/') + 1 : path);
	if (method(m, (uint32_t)(x->addr >> 32), &md, name, sizeof name, &cls, &attr) && cls) type_name(m, cls, type, sizeof type);
	snprintf(x->name, sizeof x->name, "%.40s%s%.50s", type, *type ? "." : "", name);   /* cut to fit (ask.h) */
	PpdbPoint v[1024], *p;
	if (m == app && (p = point_at((uint32_t)(x->addr >> 32), (uint32_t)x->addr, v, 1024, 1)) && ppdb_doc(&pdb, p->doc, x->file, sizeof x->file) > 0) x->line = p->line;
	RELEASE(md), RELEASE(m);
}

/* A value as Visual Studio's Locals writes it, with its type as C# names it: a number, true, 97 'a', "text", null, {Type},
   {string[3]} */
static const char *const keyword[] = {[2] = "bool", "char", "sbyte", "byte", "short", "ushort", "int", "uint", "long", "ulong", "float", "double",
                                      "string", [0x18] = "nint", "nuint", [0x1c] = "object"};   /* by CorElementType */

/* An ICorDebugType's name without its type arguments: C#'s keyword, else its class's (generic's `n cut) */
static void base_name(Obj *t, char *out, size_t cap)
{
	uint32_t et = 0, tok = 0;
	Obj *c = NULL, *m = NULL;
	CALL(t, 3, HR (*)(Obj *, uint32_t *), &et);   /* GetType */
	if (et < sizeof keyword / sizeof *keyword && keyword[et]) snprintf(out, cap, "%s", keyword[et]);
	else if (!CALL(t, 4, HR (*)(Obj *, Obj **), &c) && c && !CALL(c, 4, HR (*)(Obj *, uint32_t *), &tok) && !CALL(c, 3, HR (*)(Obj *, Obj **), &m))   /* GetClass, GetToken, GetModule */
		type_name(m, tok, out, cap), out[strcspn(out, "`")] = 0;
	else snprintf(out, cap, "?");
	RELEASE(m), RELEASE(c);
}

/* A value's type as C# writes it: int, string, System.Collections.Generic.List<int>, string[]; arrays its brackets in *dims */
static void type_of(Obj *v, char *out, size_t cap, int *dims)
{
	Obj *v2 = NULL, *t = NULL, *e = NULL, *ps = NULL, *p = NULL;
	uint32_t et = 0, got = 0;
	*out = 0, *dims = 0;
	if (QI(v, &VALUE2, &v2) || CALL(v2, 3, HR (*)(Obj *, Obj **), &t)) { RELEASE(v2); return; }   /* GetExactType */
	while (!CALL(t, 3, HR (*)(Obj *, uint32_t *), &et) && (et == 0x1d || et == 0x14) && !CALL(t, 6, HR (*)(Obj *, Obj **), &e) && e)   /* an array: its element's */
		RELEASE(t), t = e, e = NULL, *dims += 1;
	base_name(t, out, cap);
	size_t n = strlen(out);
	int k = 0;
	if ((et == 0x12 || et == 0x11 || et == 0x15) && !CALL(t, 5, HR (*)(Obj *, Obj **), &ps))   /* EnumerateTypeParameters: <T, U> */
		for (; n + 4 < cap && !CALL(ps, 7, HR (*)(Obj *, uint32_t, Obj **, uint32_t *), 1, &p, &got) && got; k += 1)
			n += (size_t)snprintf(out + n, cap - n, k ? ", " : "<"), base_name(p, out + n, cap - n - 1), n += strlen(out + n), RELEASE(p);
	if (k) n += (size_t)snprintf(out + n, cap - n, ">");
	for (int i = 0; i < *dims && n + 3 < cap; i += 1) memcpy(out + n, "[]", 3), n += 2;
	RELEASE(ps), RELEASE(t), RELEASE(v2);
}

/* What a row is about: the value itself, or the object a reference points at; NULL for a null reference (*null set) */
static Obj *target(Obj *v, int *null)
{
	Obj *x = NULL, *o = NULL;
	*null = 0;
	if (QI(v, &REFERENCE, &x)) return CALL0(v, 1), v;   /* AddRef */
	if (!CALL(x, 7, HR (*)(Obj *, int *), null) && !*null) CALL(x, 10, HR (*)(Obj *, Obj **), &o);   /* IsNull, Dereference */
	RELEASE(x);
	return o;
}

/* What a row opens into, as Visual Studio's Locals: an array's elements, [0] on; an object's instance fields, its class's
   and its bases', by name (an auto-property's by the property's: Visual Studio shows the property, whose getter gives
   the field), as Visual Studio orders members */
typedef struct { Obj *cls; uint32_t tok; char name[52]; } Field;
typedef struct { Obj *o, *arr, *obj, *cls[16]; uint32_t ncls, n; Field f[64]; } Parts;
static int by_name(const void *a, const void *b) { return strcmp(((const Field *)a)->name, ((const Field *)b)->name); }
static uint64_t parts_of(Obj *v, Parts *p)
{
	int null;
	uint32_t n = 0, et = 0, tok, got, attr, len, toks[64];
	Obj *v2 = NULL, *t = NULL, *b, *m, *md;
	char16_t w[64];
	p->arr = p->obj = NULL, p->ncls = p->n = 0;
	if (!(p->o = target(v, &null)) || CALL(p->o, 3, HR (*)(Obj *, uint32_t *), &et) || et == 0x0e) return 0;   /* a string opens into nothing */
	if (!QI(p->o, &ARRAY, &p->arr)) return CALL(p->arr, 11, HR (*)(Obj *, uint32_t *), &n), n;   /* GetCount */
	if (QI(p->o, &OBJECT, &p->obj) || QI(p->o, &VALUE2, &v2) || CALL(v2, 3, HR (*)(Obj *, Obj **), &t)) t = NULL;   /* GetExactType */
	for (; t && p->ncls < 16 && !CALL(t, 4, HR (*)(Obj *, Obj **), &p->cls[p->ncls]) && p->cls[p->ncls]; RELEASE(t), t = b) {   /* GetClass */
		Obj *c = p->cls[p->ncls++];
		void *en = NULL;
		m = md = b = NULL;
		if (!CALL(c, 3, HR (*)(Obj *, Obj **), &m) && !CALL(c, 4, HR (*)(Obj *, uint32_t *), &tok) && !CALL(m, 14, HR (*)(Obj *, const Guid *, Obj **), &METADATA, &md)) {   /* GetModule, GetToken */
			while (p->n < 64 && !CALL(md, 20, HR (*)(Obj *, void **, uint32_t, uint32_t *, uint32_t, uint32_t *), &en, tok, toks, 64 - p->n, &got) && got)   /* EnumFields */
				for (uint32_t i = 0; i < got; i += 1)
					if (!CALL(md, 57, HR (*)(Obj *, uint32_t, void *, char16_t *, uint32_t, uint32_t *, uint32_t *, void *, void *, void *, void *, void *), toks[i], 0, w, 64, &len, &attr, 0, 0, 0, 0, 0) && !(attr & 0x10)) {   /* GetFieldProps; fdStatic */
						Field *f = &p->f[p->n++];
						char *end;
						f->cls = c, f->tok = toks[i], utf8(w, len, f->name, sizeof f->name);
						if (*f->name == '<' && (end = strstr(f->name, ">k__BackingField"))) *end = 0, memmove(f->name, f->name + 1, strlen(f->name));
					}
			CALL(md, 3, void (*)(Obj *, void *), en);   /* CloseEnum */
		}
		RELEASE(md), RELEASE(m);
		CALL(t, 7, HR (*)(Obj *, Obj **), &b);   /* GetBase */
	}
	RELEASE(t), RELEASE(v2);
	qsort(p->f, p->n, sizeof *p->f, by_name);
	return p->n;
}
/* Part i: its value, and its name into text */
static Obj *part(Parts *p, uint64_t i, char *text, size_t cap)
{
	Obj *v = NULL;
	if (p->arr) snprintf(text, cap, "[%llu]", (unsigned long long)i), CALL(p->arr, 16, HR (*)(Obj *, uint32_t, Obj **), (uint32_t)i, &v);   /* GetElementAtPosition */
	else snprintf(text, cap, "%s", p->f[i].name), CALL(p->obj, 8, HR (*)(Obj *, Obj *, uint32_t, Obj **), p->f[i].cls, p->f[i].tok, &v);   /* GetFieldValue */
	return v;
}
static void parts_end(Parts *p)
{
	RELEASE(p->o), RELEASE(p->arr), RELEASE(p->obj);
	for (uint32_t i = 0; i < p->ncls; i += 1) RELEASE(p->cls[i]);
}

static void shown(Obj *v, AskRow *r)
{
	uint32_t et = 0, n = 0;
	int null = 0, dims;
	Obj *x = NULL, *o = NULL;
	CALL(v, 3, HR (*)(Obj *, uint32_t *), &et);   /* GetType: its CorElementType */
	type_of(v, r->type, sizeof r->type, &dims);
	if (et >= 2 && et <= 0x0d) {   /* a primitive: its bytes */
		union { uint8_t b[8]; int8_t i8; int16_t i16; int32_t i32; int64_t i64; uint16_t u16; uint32_t u32; uint64_t u64; float f; double d; } u = {0};
		if (QI(v, &GENERIC, &x) || CALL(x, 7, HR (*)(Obj *, void *), &u)) strcpy(r->value, "?");
		else if (et == 2) strcpy(r->value, u.b[0] ? "true" : "false");
		else if (et == 3) snprintf(r->value, sizeof r->value, u.u16 >= 0x20 && u.u16 < 0x7f ? "%u '%c'" : "%u", u.u16, u.u16);
		else if (et == 4 || et == 6 || et == 8 || et == 0x0a) snprintf(r->value, sizeof r->value, "%lld", et == 4 ? (long long)u.i8 : et == 6 ? (long long)u.i16 : et == 8 ? (long long)u.i32 : (long long)u.i64);
		else if (et <= 0x0b) snprintf(r->value, sizeof r->value, "%llu", et == 5 ? (unsigned long long)u.b[0] : et == 7 ? (unsigned long long)u.u16 : et == 9 ? (unsigned long long)u.u32 : (unsigned long long)u.u64);
		else snprintf(r->value, sizeof r->value, "%.9g", et == 0x0c ? (double)u.f : u.d);
		RELEASE(x);
		return;
	}
	if (!(o = target(v, &null))) { strcpy(r->value, null ? "null" : "?"); return; }
	v = o;
	char16_t w[65];   /* 64 units shown, and room for the runtime's 0 after them */
	if (et == 0x0e && !QI(v, &STRING, &x) && !CALL(x, 10, HR (*)(Obj *, uint32_t, uint32_t *, char16_t *), 65, &n, w)) {   /* GetString: n is the string's whole length */
		char t[sizeof r->value - 8];
		snprintf(r->value, sizeof r->value, "\"%s%s", utf8(w, n < 64 ? n : 64, t, sizeof t), n > 64 ? "..." : "\"");
	} else if (dims && !QI(v, &ARRAY, &x) && !CALL(x, 11, HR (*)(Obj *, uint32_t *), &n))   /* GetCount */
		snprintf(r->value, sizeof r->value, "{%.*s[%u]%s}", (int)strlen(r->type) - 2 * dims, r->type, n, r->type + strlen(r->type) - 2 * (dims - 1));   /* {string[3]} */
	else snprintf(r->value, sizeof r->value, "{%s}", *r->type ? r->type : "?");
	RELEASE(x), RELEASE(o);
}

/* ASK_ROWS of ASK_LOCALS: the frame's variables as Visual Studio's Locals lists them, `this`, the arguments, then the local
   variables in scope as the PDB names them (not the compiler's hidden ones), each with its value; rows from `first`, at most
   `most` */
typedef struct { const Ask *a; const View *view; char *out; uint32_t cap, n; uint64_t all; const char *want; Obj *found; } Rows;   /* want: the variable looked for, not rows */
static int in_window(const Rows *q) { return q->all >= q->a->first && q->n < q->a->most && 8 + (q->n + 1) * sizeof(AskRow) <= q->cap; }
/* The row, where the window is, and the rows below it while it is open (view.c's walk: rows outside the window and
   not open are counted, not looked at) */
static void row(Rows *q, const ViewRow *at, Obj *v)
{
	AskRow *r = in_window(q) ? (AskRow *)(q->out + 8) + q->n++ : NULL;
	int open = view_opened(q->view, at->parent, at->child) < q->view->count;
	Parts p;
	q->all += 1;
	if (r) memset(r, 0, sizeof *r), r->row = *at, strcpy(r->value, "?");
	if (v && (r || open)) {
		uint64_t n = parts_of(v, &p);
		if (r) shown(v, r), r->parts = n;
		for (uint64_t i = 0; open && i < n; i += 1) {
			ViewRow c = {view_key(at->parent, at->child), i, at->depth + 1, 0, {0}};
			row(q, &c, in_window(q) || view_opened(q->view, c.parent, i) < q->view->count ? part(&p, i, c.text, sizeof c.text) : NULL);
		}
		parts_end(&p);
	}
	RELEASE(v);
}
static void root(Rows *q, const char *name, Obj *v)
{
	ViewRow r = {0, view_root(name), 0, 0, {0}};
	snprintf(r.text, sizeof r.text, "%s", name);
	row(q, &r, v);
}
/* A variable in scope: a row of Locals, or the one looked for */
static void var(Rows *q, const char *name, Obj *v)
{
	if (!q->want) root(q, name, v);
	else if (!q->found && !strcmp(name, q->want)) q->found = v;
	else RELEASE(v);
}
static void locals(Obj *fr, Obj *il, uint32_t k, void *ctx)
{
	Rows *q = ctx;
	Obj *m = NULL, *md = NULL, *v;
	uint64_t place = at_frame(fr, il, &m);
	uint32_t tok = (uint32_t)(place >> 32) | 0x06000000, attr = 0, cls, len, pd;
	char16_t w[256];
	char name[256];
	(void)k;
	/* from its metadata: an instance method's `this` is argument 0, its parameters by their sequence numbers from 1 */
	if (m && method(m, (uint32_t)(place >> 32), &md, name, sizeof name, &cls, &attr)) {
		uint32_t self = !(attr & 0x10);   /* mdStatic */
		if (self) v = NULL, CALL(il, 16, HR (*)(Obj *, uint32_t, Obj **), 0, &v), var(q, "this", v);   /* GetArgument */
		for (uint32_t i = 1; i < 256 && !CALL(md, 52, HR (*)(Obj *, uint32_t, uint32_t, uint32_t *), tok, i, &pd)   /* GetParamForMethodIndex, GetParamProps */
		     && !CALL(md, 59, HR (*)(Obj *, uint32_t, void *, void *, char16_t *, uint32_t, uint32_t *, void *, void *, void *, void *), pd, 0, 0, w, 256, &len, 0, 0, 0, 0); i += 1)
			v = NULL, CALL(il, 16, HR (*)(Obj *, uint32_t, Obj **), i - 1 + self, &v), var(q, utf8(w, len, name, sizeof name), v);
	}
	PpdbLocal l[256];
	long n = m == app && have_pdb ? ppdb_locals(&pdb, (uint32_t)(place >> 32), (uint32_t)place, l, 256) : 0;
	for (long i = 0; i < n; i += 1)
		if (!(l[i].attrs & 1)) v = NULL, CALL(il, 14, HR (*)(Obj *, uint32_t, Obj **), l[i].slot, &v), var(q, l[i].name, v);   /* GetLocalVariable */
	RELEASE(md), RELEASE(m);
}

static void none(Obj *fr, Obj *il, uint32_t n, void *ctx) { (void)fr, (void)il, (void)n, (void)ctx; }

static uint32_t threads(uint32_t *ids, uint32_t cap)
{
	Obj *e = NULL, *t = NULL;
	uint32_t n = 0, got;
	if (!process || CALL(process, 7, HR (*)(Obj *, Obj **), &e)) return 0;   /* EnumerateThreads */
	while (n < cap && !CALL(e, 7, HR (*)(Obj *, uint32_t, Obj **, uint32_t *), 1, &t, &got) && got) CALL(t, 4, HR (*)(Obj *, uint32_t *), &ids[n++]), RELEASE(t);
	RELEASE(e);
	return n;
}

/* The part of v named want (a member's name, or [index]); v released */
static Obj *member(Obj *v, const char *want)
{
	Parts p;
	char t[VIEW_TEXT];
	unsigned long long i = 0;
	int end = 0;
	uint64_t n = parts_of(v, &p), k = 0;
	Obj *r = NULL;
	if (p.arr) k = sscanf(want, "[%llu]%n", &i, &end) == 1 && !want[end] ? i : n;
	else while (k < n && strcmp(p.f[k].name, want)) k += 1;
	if (k < n) r = part(&p, k, t, sizeof t);
	parts_end(&p), RELEASE(v);
	return r;
}
/* Watch 1's expression, as C# finds a name: a variable in scope, else a member of `this`; then .member and [index] steps */
static Obj *watched(const Ask *a, const char *s)
{
	static const char ident[] = "_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
	char name[64];
	size_t n = strspn(s, ident);
	Rows w = {.a = a, .want = name};
	if (!n || n >= sizeof name) return NULL;
	memcpy(name, s, n), name[n] = 0, s += n;
	frames(a->thread, a->frame, 1, locals, &w);
	if (!w.found && (w.want = "this", frames(a->thread, a->frame, 1, locals, &w), w.found)) w.found = member(w.found, name);
	while (w.found && *s) {
		if (*s == '.' && (n = strspn(s + 1, ident)) && n < sizeof name) memcpy(name, s + 1, n), name[n] = 0, s += n + 1;
		else if (*s == '[' && (n = strcspn(s, "]")) + 1 < sizeof name && s[n]) memcpy(name, s, n + 1), name[n + 1] = 0, s += n + 1;
		else { RELEASE(w.found); return NULL; }
		w.found = member(w.found, name);
	}
	return w.found;
}

/* An exception no handler took: its line in Output as Visual Studio's dialog says it (Exception Unhandled: its type: 'its
   message'), and its HRESULT, the stop's code as an SEH exception's is the C engine's */
static uint64_t unhandled(Obj *thread)
{
	Obj *x = NULL, *v, *g = NULL;
	AskRow t = {0}, m = {0};
	uint32_t hr = 0;
	if (CALL(thread, 10, HR (*)(Obj *, Obj **), &x) || !x) return 0;   /* GetCurrentException */
	shown(x, &t);
	if (CALL0(x, 1), (v = member(x, "_message"))) shown(v, &m), RELEASE(v);   /* AddRef: member releases what it is given */
	if (CALL0(x, 1), (v = member(x, "_HResult")) && !QI(v, &GENERIC, &g)) CALL(g, 7, HR (*)(Obj *, void *), &hr);   /* GetValue */
	size_t k = strlen(m.value);
	char line[2 * sizeof t.type + sizeof m.value + 64];
	int n = *m.value == '"' ? snprintf(line, sizeof line, "Exception Unhandled: %s: '%.*s'", t.type, (int)k - 1 - (k > 1 && m.value[k - 1] == '"'), m.value + 1)
	                        : snprintf(line, sizeof line, "Exception Unhandled: %s: 'Exception of type '%s' was thrown.'", t.type, t.type);   /* no message: the one System.Exception makes */
	memcpy(&out.ev + 1, line, (size_t)n);
	tell((SessionEvent){.said = true, .answer = (uint32_t)n});
	RELEASE(g), RELEASE(v), RELEASE(x);
	return hr;
}

static void answer(uint32_t n, int stopped)
{
	const Ask *a = (const Ask *)(&cmd.c + 1);
	SessionEvent ev = {.asked = true, .stale = !stopped};
	void *to = &out.ev + 1;
	if (n < sizeof(SessionCommand) + sizeof *a) return tell(ev);
	ev.tag = a->tag;
	if (stopped && a->kind == ASK_STACK) ev.answer = (uint32_t)sizeof(AskFrame) * frames(a->thread, a->first, a->most < ROOM / sizeof(AskFrame) ? a->most : ROOM / sizeof(AskFrame), framed, to);
	if (stopped && a->kind == ASK_ROWS && a->roots != ASK_REGISTERS) {
		View view;
		if (n < sizeof(SessionCommand) + sizeof *a + sizeof view) return tell(ev);
		memcpy(&view, a + 1, sizeof view);
		Rows q = {a, &view, to, ROOM, 0, 0, NULL, NULL};
		if (view.count > VIEW_OPEN) return tell(ev);
		if (a->roots == ASK_LOCALS) frames(a->thread, a->frame, 1, locals, &q);
		for (const char *t = (const char *)(a + 1) + sizeof view, *end = (const char *)&cmd + n; a->roots == ASK_TEXTS && t < end && memchr(t, 0, (size_t)(end - t)); t += strlen(t) + 1)
			root(&q, t, watched(a, t));
		memcpy(to, &q.all, 8), ev.answer = 8 + q.n * (uint32_t)sizeof(AskRow);
	}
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
	const char *shim = getenv("HOMEROS_DBGSHIM");
	void *h = dlopen(shim ? shim : "libdbgshim.so", RTLD_NOW);   /* a name alone: beside this program first (its RUNPATH $ORIGIN, build.mk) */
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
	size_t len = strlen(line);
	for (size_t j = 0; j < len && i + 3 < 4096; j += uni_len((const unsigned char *)line, len, j))   /* UTF-8 as UTF-16 */
		i += (uint32_t)uni_put16((unsigned short *)wl + i, uni_cp((const unsigned char *)line, len, j));
	wl[i] = 0;
	if (launch(wl, 1, NULL, NULL, &pid, &rh) || reg(pid, startup, NULL, &token)) return -1;
	resume(rh);
	/* the runtime's start, or the program's end before it (a runtime that is not installed: dotnet's 150, its words in Output) */
	struct pollfd fds[2] = {{bell[0], POLLIN, 0}, {(int)syscall(SYS_pidfd_open, pid, 0), POLLIN, 0}};
	char c;
	while (started == 1 && poll(fds, 2, -1) >= 0 && !fds[1].revents) if (fds[0].revents && read(bell[0], &c, 1) != 1) break;
	if (fds[1].fd >= 0) close(fds[1].fd);
	if (started == 1) return -1;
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
				CALL0(e.a, 1), app = e.a, arm(), jmc(app);
			if (e.kind == BREAKPOINT || e.kind == STEP_COMPLETE || e.kind == EXCEPTION) {
				CALL(e.a, 4, HR (*)(Obj *, uint32_t *), &stop.thread);   /* GetID */
				stop.addr = where(e.a, &m);
				int mine = 0;
				for (uint32_t i = 0; e.kind == BREAKPOINT && i < run_count && !mine; i += 1) mine = run_at[i] == stop.addr;
				PpdbPoint v[1024], *p = m == app ? point_at((uint32_t)(stop.addr >> 32), (uint32_t)stop.addr, v, 1024, 0) : NULL;
				int out = e.kind == STEP_COMPLETE && m == app && e.why == STEP_CALL && step_how == ENGINE_STEP_INTO_LINE && skipped((uint32_t)(stop.addr >> 32)),
				    back = e.kind == STEP_COMPLETE && e.why == STEP_RETURN && over;
				over = e.kind == STEP_COMPLETE ? out : over;
				if (e.kind == BREAKPOINT && mine) stop.kind = TARGET_TRAP;
				else if (out || back) step(e.a, out ? ENGINE_STEP_OUT : step_how);   /* stepped into a property or an operator: out of it, then on with the line, as netcoredbg */
				else if (e.kind == STEP_COMPLETE && m == app && p && p->line != PPDB_HIDDEN) stop.kind = TARGET_STEP;
				else if (e.kind == STEP_COMPLETE) step(e.a, step_how);   /* compiler code (a hidden line), or none of the program's: on */
				else if (e.kind == EXCEPTION && e.why) stop.kind = TARGET_EXCEPTION, stop.unhandled = 1, stop.code = quit ? 0 : unhandled(e.a);   /* the first chance passes, the unhandled stops */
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
			if (stop.kind == TARGET_RUNNING || (quit && stop.kind != TARGET_EXIT)) { CALL(process, 4, HR (*)(Obj *, int), 0); continue; }   /* Continue: no stop after Terminate */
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
			if (cmd.c.how != ENGINE_RUN && (CALL(process, 15, HR (*)(Obj *, uint32_t, Obj **), cmd.c.thread, &t) || (over = 0, step(t, step_how = (int)cmd.c.how)))) {
				RELEASE(t);
				tell((SessionEvent){.stop = {.kind = TARGET_STEP, .thread = cmd.c.thread}});   /* no step from here: it stays */
				continue;
			}
			RELEASE(t);
			if (cmd.c.how == ENGINE_RUN) unstep();   /* F5 after a breakpoint that cut a step short runs on (Visual Studio) */
			state = RUNNING;
			if (owed) owed = 0, CALL(process, 4, HR (*)(Obj *, int), 0);   /* Continue */
		} else if (cmd.c.kind == SESSION_ASK) answer(n, state == HELD);
		else if (cmd.c.kind == SESSION_HALT && state == RUNNING && !quit && !CALL(process, 3, HR (*)(Obj *, uint32_t), 0xffffffff)) {
			/* Ctrl-C (Break All), or F9 while it runs: Stop, which owes a Continue as a stop does (ClrStop.tla, Halt); a step
			   it cuts short ends at the next run, as after a breakpoint.  The stop is the first thread's with a frame of IL (the
			   runtime's own threads have none; before a first stop the editor has no thread).  One that comes while nothing runs is dropped, as the engine thread's (DebugPlace.tla) */
			uint32_t t[64], k = threads(t, 64), i = 0;
			state = HELD, owed = 1;
			while (i < k && !frames(t[i], 0, 1, none, NULL)) i += 1;
			tell((SessionEvent){.stop = {.kind = TARGET_HALT, .thread = i < k ? t[i] : 0}});
		}
		else if (cmd.c.kind == SESSION_QUIT) {
			/* Terminate, which the runtime takes only from a stopped process (0x80131302 from a running one, measured): one that runs
			   is stopped first, which owes a Continue as a stop does; its ExitProcess comes (DONE), the events before it continued
			   (ClrStop.tla, Quit; netcoredbg's Stop, then Terminate).  The Continue after it is the documentation's (Terminate:
			   "the process should be continued ... so that the debugger receives confirmation of the termination through
			   ExitProcess"); a hypothesis about the runtime, since without it the program also ended (measured, PR 348, 3 runs
			   here and the reviewer's), so no run can tell the two apart */
			quit = 1;
			if (state == RUNNING && !CALL(process, 3, HR (*)(Obj *, uint32_t), 0xffffffff)) state = HELD, owed = 1;   /* Stop */
			HR hr = state == HELD ? CALL(process, 10, HR (*)(Obj *, uint32_t), 0) : 0;   /* Terminate */
			if (hr) fprintf(stderr, "homeros-clr: Terminate failed (0x%x)\n", (unsigned)hr), kill((pid_t)pid, SIGKILL);
			if (state == HELD) state = RUNNING;
			if (owed) owed = 0, CALL(process, 4, HR (*)(Obj *, int), 0);   /* its ExitProcess comes to a process that runs */
		}
	}
	if (cordb) CALL0(cordb, 4);   /* Terminate */
	return 0;   /* the editor takes this program's end as the session's (debug.c, heard) */
}
