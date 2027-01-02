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
#include "grid.h"
#include "keys.h"
#include "loop.h"
#include "str.h"
#include "tools.h"
#include "engine/ask.h"
#include "engine/session.h"
#include <Zydis/Zydis.h>
#include <ctype.h>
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

enum { BREAKPOINTS = 64, CURSOR = BREAKPOINTS, GOTO, TIP, STACK, LOCALS, WATCH, MEMORY, CODE };   /* an ask's tag: a breakpoint's number, the cursor's line, the move there, K's value, the stack of a stop, a table's rows */
enum { NONE, BUSY, STOPPED, ENDING };   /* no session; a command is out and its event not in; the program stands still; Shift+F5 sent */
enum { WATCHES = 32 };

static Session s;
static int state, wakefd = -1, loader, asks;
static uint32_t thread, how, ahead;   /* the thread that stopped (a halt names none: it stays); the run the asks are for; how many of
                                        its addresses are the cursor's line's, first (Run To Cursor's, for this run only) */
/* DebugPlace.tla: the run sent and its stop not in; the halt wanted while it runs (1 for F9, which runs on at its stop
   with the breakpoints then; 2 for Ctrl-C, which shows it), and that halt sent, once a run */
static int sent, want, halted;
static int placing;   /* the cursor's line asked for, its answer not in: 1 to run to it, 2 to move there (DebugLook.tla, Cursor) */
/* K's ask out (DebugLook.tla, Tip); where it was typed, and at which of the stops' frames: its answer shows only there */
static struct Tip { int out, nr; size_t line, col; uint32_t frames, cur; } tip;
static uint32_t frames_in;
/* cond: where it counts a hit (NULL: always); rule, every: at which hits it stops (session.h); say: its message, and it does
   not stop (NULL: none); id: which it is while it moves in bp[]; at: where the program stands (path NULL: no line); m: the
   line, which follows the text (core_marks); line: the one the program
   has, taken at each start, as edits made without a build do not move the program's code (SIZE_MAX: set in a file
   changed since the start, it waits for the next, as Visual Studio's when the source differs) (DebugLine.tla) */
static struct { char *path, *cond, *say; Mark m; size_t line; uint32_t hits, rule, every, id; } bp[BREAKPOINTS], at;
/* each file's text at the start, by its path (a buffer deleted and opened again keeps its number, and a reload starts its
   undo again): its length and hash; and when it started */
static struct { char *path; size_t len; uint32_t hash; } *starts;
static int nstarts;
static time_t started;
static int nbp;
static uint32_t ids;
static char said[64];   /* why it stopped, said once the frame is in */
/* the run being made: its head, then the addresses the answers bring, then each one's breakpoint and the breakpoints
   (session.h); of: the breakpoint each address is of (the cursor's line's: none); used: the bytes all that takes.
   It leaves room in the queue for two halts, a late one and its own, and the quit (DebugPlace.tla, Bounded) */
static union { uint64_t align[QUEUE_BYTES / 8]; struct { SessionCommand c; uint64_t at[(QUEUE_BYTES - 4 - 3 * (4 + sizeof(SessionCommand)) - sizeof(SessionCommand)) / 8]; } m; } run;
enum { PLACES = QUEUE_BYTES / 16 };   /* the most places a line's answer brings: 9 bytes each fit in a run, 8 in an ask */
static uint8_t of[sizeof run.m.at / 9];
static int out;   /* the Output buffer (Visual Studio's Output window): the breakpoints' messages */
static ToolPane panes[2] = {{.how = 'j'}, {.how = 'j'}};   /* the windows' size and Output's */
static size_t used;
/* the run's breakpoints, which each is, by id: their hits come back in this order (F9 while it runs changes bp[]) */
static uint32_t took[BREAKPOINTS];
static int ntook;
static union { uint64_t align[QUEUE_BYTES / 8]; SessionEvent ev; } in;   /* the event last taken, with its answer */
/* The windows (Visual Studio's debugging layout has them below the code): one buffer, numbered pane, 0 before the first
   stop.  The stop's frames and the one looked at (Call Stack's Switch To Frame; a stop looks at the innermost again); for
   Locals (table 0) and Watch 1 (table 1) the rows last answered, of all there are, the rows open (kept by name, so they stay
   open as the program runs on, as Visual Studio keeps them) and the buffer line of the first row; what is watched */
static AskFrame frames[ASK_MOST];
static uint32_t nframes, cur;
static struct { View open; AskRow rows[ASK_MOST]; uint32_t n; uint64_t all; size_t line; } table[2];
static char *watches[WATCHES];
/* Memory 1 (Visual Studio's Memory window): the expression whose bytes it shows (NULL: none), and the bytes last answered
   from address at (ok 0: none, as for an expression with no value), as many as could be read.  Disassembly (Visual
   Studio's window, dis set): the bytes around the frame's instruction, CODE_BEFORE of them before it */
enum { MEMORY_BYTES = 256, MEMORY_ROW = 16, CODE_BEFORE = 128 };
static char *memx;
typedef struct { uint64_t at; uint8_t b[MEMORY_BYTES]; uint32_t n; int ok; } Bytes;
static Bytes mem, code;
static int nwatch, pane, looking, again, dis;   /* looking: the tables' answers still out; again: a look asked meanwhile */

/* Visual Studio's word for each stop (its Output window's), and what is said for an end */
static const char *const why[] = {[TARGET_RUNNING] = "the thread is gone", [TARGET_TRAP] = "breakpoint", [TARGET_BREAK] = "the program's own breakpoint",
                                  [TARGET_STEP] = "", [TARGET_HALT] = "halted", [TARGET_EXCEPTION] = "exception"};

#define NO_START "debug: the program does not start"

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

/* A .NET program's engine is a program of its own, homeros-clr (clr/clr.c), on this process's pipes: the same messages, each
   after its 4-byte length; clr is its process while a session of it is open, clr_in its output not yet a whole message */
static int clr = -1;
static Str clr_in;

/* One command; the editor sends only a few at a time and each is small, so there is room (else the queues' contract is broken) */
static void push(const void *m, size_t n)
{
	uint32_t k = (uint32_t)n;
	if (clr >= 0) (void)(proc_write(clr, &k, 4) || proc_write(clr, m, n));   /* a program gone says so by its end (heard) */
	else if (!queue_push(&s.commands, m, (uint32_t)n, false)) abort();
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

/* Where a line's code is, asked: a file under the current directory by its path from there, else by its whole path: the
   engine matches the end of the debug information's path part by part, so Other/Tour.c is not Proj/Tour.c, and a tree
   built elsewhere is found */
static void ask_line(const char *path, size_t line, uint32_t tag)
{
	char cwd[1024], place[1100];
	size_t n = strlen(path);
	const char *f = getcwd(cwd, sizeof cwd) ? path_rel(cwd, strlen(cwd), path, &n) : path;
	size_t k = (size_t)snprintf(place, sizeof place, "%.*s:%zu", (int)n, f, line + 1) + 1;
	ask((Ask){.kind = ASK_PLACES, .tag = tag}, place, k < sizeof place ? k : sizeof place);
}

static const char *z(const char *s) { return s ? s : ""; }

/* A text with its 0 at t; where it ends */
static char *put_text(char *t, const char *s) { size_t n = strlen(s) + 1; return (char *)memcpy(t, s, n) + n; }

/* A halt wanted while it runs, Ctrl-C's over F9's; sent once a run, and only once the run is: the engine drops one that
   comes while nothing runs (DebugPlace.tla) */
static void wish(int w)
{
	want = want == 2 ? 2 : w;
	if (sent && !halted) push(&(SessionCommand){.kind = SESSION_HALT}, sizeof(SessionCommand)), halted = 1;
}

/* The breakpoints changed: drawn again, and in force at once while the program runs (Visual Studio's; DebugPlace.tla) */
static void changed(void)
{
	core_changed = 1;
	if (state == BUSY && (asks || how == ENGINE_RUN)) wish(1);   /* a step goes on with the ones it took */
}

/* The run, once all its addresses are in: each one's breakpoint after them, then the breakpoints */
static void send_run(void)
{
	char *t = (char *)memcpy(run.m.at + run.m.c.count, of, run.m.c.count) + run.m.c.count;
	for (int i = 0; i < nbp; i += 1) t = put_text(put_text((char *)memcpy(t, &(SessionBreak){bp[i].hits, bp[i].rule, bp[i].every}, sizeof(SessionBreak)) + sizeof(SessionBreak), z(bp[i].cond)), z(bp[i].say));
	push(&run.m, (size_t)(t - (char *)&run.m));
	sent = 1;
	if (want) wish(want);   /* wanted while the places came: right behind the run, which takes it (DebugPlace.tla, "early") */
}

/* str_hash of t, chunk by chunk (a hypothesis that two texts of one length differ in it: 32 bits) */
static uint32_t hash(const Text *t)
{
	uint32_t h = STR_HASH0;
	for (size_t p = 0, n; p < text_len(t); p += n) {
		const char *c = text_chunk(t, p, &n);
		h = str_hash(h, c, n);
	}
	return h;
}

static int same(const char *a, const Buf *b) { return a && b->path && !strcmp(a, b->path); }

/* From the i-th on, the next of b's breakpoints, then the arrow (core_marks) */
static Mark *marks(const Buf *b, size_t *i)
{
	for (size_t k; (k = (*i)++) <= (size_t)nbp;)
		if (same(k < (size_t)nbp ? bp[k].path : at.path, b)) return k < (size_t)nbp ? &bp[k].m : &at.m;
	return NULL;
}

/* bp[i] gone with its strings, the last in its place */
static void drop(int i) { free(bp[i].path), free(bp[i].cond), free(bp[i].say), bp[i] = bp[--nbp]; }

/* Of two on one line, which deleted lines between them make (core_marks), the later goes; not while a program runs,
   whose lines for them still differ (DebugLine.tla, Armed), nor while the places come, which go by number */
static void tidy(const Editor *e)
{
	for (const Buf *b = e->bufs; b; b = b->next)   /* past the last line (its line deleted): on it, as Neovim's extmark */
		for (int i = 0; i < nbp; i += 1)
			if (same(bp[i].path, b) && bp[i].m.line >= text_lines(b->text)) bp[i].m.line = text_lines(b->text) - 1;
	for (int i = state != NONE ? 0 : nbp; i--;)
		for (int j = 0; j < i; j += 1)
			if (bp[j].m.line == bp[i].m.line && !strcmp(bp[j].path, bp[i].path)) { drop(i); break; }
}

/* A run of kind h (engine.h): first the addresses of the breakpoints, one ask each, then the run with them (go) */
static void go(void)
{
	if (want == 1) want = 0;   /* it takes the breakpoints as they are now */
	used = 0, ntook = nbp;
	for (int i = 0; i < nbp; i += 1) took[i] = bp[i].id, used += sizeof(SessionBreak) + strlen(z(bp[i].cond)) + strlen(z(bp[i].say)) + 2;
	/* the breakpoints take at most half the run (BREAKPOINTS of 2 * VIEW_TEXT bytes and more), Run To Cursor's places what fits after */
	ahead = ahead < (sizeof run.m.at - used) / 9 ? ahead : (uint32_t)((sizeof run.m.at - used) / 9);
	run.m.c = (SessionCommand){.kind = SESSION_RUN, .how = how, .thread = thread, .count = ahead};
	used += 9 * (size_t)ahead, memset(of, SESSION_NONE, ahead);
	asks = 0;
	for (int i = 0; i < nbp; i += 1) if (bp[i].line != SIZE_MAX) asks += 1, ask_line(bp[i].path, bp[i].line, (uint32_t)i);
	if (!asks) send_run();
	forget(&at.path);
}

static void start_run(Editor *e, uint32_t h) { core_float(e, NULL, 0, 0, NULL), how = h, state = BUSY, go(); }   /* what K showed goes (DebugLook.tla, TipNow) */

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
		free(at.path), at.path = strdup(e->buf->path), at.m = (Mark){f->line - 1, 0, 1}, core_marks = marks;   /* a move (Set Next Statement) asks for the frames again, with no run between */
		if (*said) core_msg(e, "debug: %s", said);
		else e->msg[0] = 0;   /* a step: the last stop's word goes */
	} else if (f)
		core_msg(e, "debug: %s%sat 0x%llx%s%s, no source", said, *said ? " " : "", (unsigned long long)f->addr, f->name[0] || f->module[0] ? " in " : "", f->name[0] ? f->name : f->module);
	else core_msg(e, "debug: %s%sno frame", said, *said ? ", " : "");
	core_changed = 1;
}

/* The tables at the frame looked at: the variables in its scopes (Locals) and what is watched (Watch 1), each with its
   open rows; their answers come in that order, after any asked before.  One look at a time: keys faster than the
   engine answers would fill the commands' queue, which push() does not survive; the last one asked meanwhile goes
   when the answers are in */
static void look(void)
{
	static char m[sizeof(View) + WATCHES * VIEW_TEXT];
	if (looking) { again = 1; return; }
	again = 0, looking = 2 + (memx != NULL) + dis;
	for (uint32_t t = 0; t < 2; t += 1) {
		size_t n = sizeof(View);
		memcpy(m, &table[t].open, n);
		for (int i = 0; t && i < nwatch; i += 1) n += (size_t)sprintf(m + n, "%s", watches[i]) + 1;
		ask((Ask){.kind = ASK_ROWS, .thread = thread, .frame = cur, .roots = t ? ASK_TEXTS : ASK_LOCALS, .most = ASK_MOST, .tag = LOCALS + t}, m, n);
	}
	if (memx) ask((Ask){.kind = ASK_MEMORY, .thread = thread, .frame = cur, .most = MEMORY_BYTES, .tag = MEMORY}, memx, strlen(memx) + 1);
	if (dis) {   /* the frame's own address, not "rip", which a variable of that name would hide */
		sprintf(m, "0x%llx", (unsigned long long)frames[cur].addr);
		ask((Ask){.kind = ASK_MEMORY, .thread = thread, .frame = cur, .most = MEMORY_BYTES, .tag = CODE, .first = -(uint64_t)CODE_BEFORE}, m, strlen(m) + 1);
	}
}

/* Disassembly as Visual Studio's: up to 8 instructions before the frame's and 16 from it, each as its address and its
   text in MASM's syntax (Zydis's), the frame's with the arrow the sign column has for a stop.  Code before an
   instruction cannot be read backwards for sure: the first of the bytes before it whose instructions run into it
   exactly starts them; of the last 8 of those, 0.9999 or more were the real ones (measured: 20000 places each in the
   .text of python3.12, gdb and libc.so.6, against objdump's, for 6 to 12 instructions back); in the Wine editor step's
   tour.exe all 24 shown were llvm-objdump's (measured, 1 run) */
static void disassembly(Str *s)
{
	ZydisDecoder d;
	ZydisFormatter f;
	ZydisDecodedInstruction in;
	ZydisDecodedOperand op[ZYDIS_MAX_OPERAND_COUNT];
	char text[256];
	uint32_t from = CODE_BEFORE, shown = 0, a, n = 0;
	str_addz(s, "Disassembly\n");
	if (!code.ok || code.at + CODE_BEFORE != frames[cur].addr || code.n <= CODE_BEFORE) { str_addz(s, "  no code\n"); return; }
	ZydisDecoderInit(&d, ZYDIS_MACHINE_MODE_LONG_64, ZYDIS_STACK_WIDTH_64);
	/* Visual Studio's: MASM's numbers (1Ch) and sizes (dword ptr), but a branch by its address (MASM's formatter
	   writes $+5 whatever its settings say) */
	ZydisFormatterInit(&f, ZYDIS_FORMATTER_STYLE_INTEL);
	ZydisFormatterSetProperty(&f, ZYDIS_FORMATTER_PROP_HEX_PREFIX, 0);
	ZydisFormatterSetProperty(&f, ZYDIS_FORMATTER_PROP_HEX_SUFFIX, (ZyanUPointer)"h");
	ZydisFormatterSetProperty(&f, ZYDIS_FORMATTER_PROP_FORCE_SIZE, ZYAN_TRUE);
	for (uint32_t s0 = 0; s0 < CODE_BEFORE && from == CODE_BEFORE; s0 += 1) {
		for (a = s0, n = 0; a < CODE_BEFORE && ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&d, NULL, code.b + a, code.n - a, &in)); a += in.length) n += 1;
		if (a == CODE_BEFORE) from = s0;
	}
	n = from < CODE_BEFORE ? n : 0;
	for (a = from; n > 8 && ZYAN_SUCCESS(ZydisDecoderDecodeInstruction(&d, NULL, code.b + a, code.n - a, &in)); a += in.length) n -= 1;
	for (; shown < n + 16 && ZYAN_SUCCESS(ZydisDecoderDecodeFull(&d, code.b + a, code.n - a, &in, op)); a += in.length, shown += 1) {
		ZydisFormatterFormatInstruction(&f, &in, op, in.operand_count_visible, text, sizeof text, code.at + a, NULL);
		str_addf(s, "%s %016llX  %s\n", a == CODE_BEFORE ? "\xe2\x86\x92" : " ", (unsigned long long)(code.at + a), text);
	}
}

/* Buffer *nr (the windows', Output) in a window below the code unless one shows it, the cursor staying (as :make's); 0 ok, -1 msg set */
static int show(Editor *e, int *nr, ToolPane *p)
{
	if (core_pane(e, nr, p, 0)) return -1;
	Buf *b = core_buf_find(e, *nr);
	b->nonumber = b->nomodifiable = 1;
	return 0;
}

/* A row's name: the part it adds to its parent's, a member's without its dot; its cells (a name or a string may not be ASCII) */
static const char *named(const AskRow *r) { const char *n = r->row.text + r->row.label; return n + (*n == '.'); }
static int cells(const char *s) { return grid_width(s, strlen(s)); }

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
	int wide = 0, value = 0;
	size_t line = nframes + 1;
	if (!b) return;
	for (int t = 0; t < 2; t += 1)
		for (uint32_t i = 0; i < table[t].n; i += 1) {
			const AskRow *r = &table[t].rows[i];
			int k = 2 * (int)r->row.depth + cells(named(r)), v = cells(r->value);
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
			const char *name = named(r);
			int k = wide - 2 * (int)r->row.depth - cells(name), v = value - cells(r->value);
			str_addf(&s, "%*s%s %s%*s  %s%*s  %s\n", 2 * (int)r->row.depth, "", !r->parts ? " " : view_opened(&table[t].open, r->row.parent, r->row.child) < table[t].open.count ? "\xe2\x96\xbe" : "\xe2\x96\xb8",
			         name, k > 0 ? k : 0, "", r->value, v > 0 ? v : 0, "", r->type);
		}
		line += table[t].n;
		if (table[t].all > table[t].n) str_addf(&s, "  ... %llu more\n", (unsigned long long)(table[t].all - table[t].n)), line += 1;
	}
	/* Memory 1 as Visual Studio's: an address, 16 bytes in hex, the same as text; a byte that cannot be read ?? */
	if (memx) str_addf(&s, "Memory 1  %s\n", memx);
	if (memx && !mem.ok) str_addz(&s, "  no value\n");
	for (uint32_t r = 0; memx && mem.ok && r < MEMORY_BYTES; r += MEMORY_ROW) {
		str_addf(&s, "0x%016llx ", (unsigned long long)(mem.at + r));
		for (uint32_t i = r; i < r + MEMORY_ROW; i += 1) str_addf(&s, i < mem.n ? " %02x" : " ??", mem.b[i]);
		str_addz(&s, "  ");
		for (uint32_t i = r; i < r + MEMORY_ROW; i += 1) str_add(&s, i >= mem.n ? "?" : mem.b[i] >= 32 && mem.b[i] < 127 ? (const char *)&mem.b[i] : ".", 1);
		str_addz(&s, "\n");
	}
	if (dis && nframes) disassembly(&s);
	if (s.s) core_buf_fill(e, b, s.s, s.n, nframes ? SIZE_MAX : 0);   /* with no program, from the top: the next run's Call Stack is in view */
	str_free(&s);
	core_changed = 1;
}

/* No rows in either table (open ones stay open) */
static void empty(Editor *e)
{
	table[0].n = table[1].n = 0, table[0].all = table[1].all = 0;
	mem.ok = 0;
	fill(e);
}

/* A stop's frames: the code at the innermost, the windows shown, their tables asked for (none without a frame) */
static void framed(Editor *e, const void *answer, uint32_t n)
{
	nframes = n / sizeof *frames < ASK_MOST ? n / (uint32_t)sizeof *frames : ASK_MOST, cur = 0;
	frames_in += 1, core_float(e, NULL, 0, 0, NULL);
	memcpy(frames, answer, nframes * sizeof *frames);
	stood(e, nframes ? frames : NULL);
	show(e, &pane, &panes[0]);
	if (nframes) look();
	else empty(e);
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
		if (key == KEY_ENTER) {
			if (!a->parts || !view_toggle(v, r)) return 1;   /* nothing below it, or VIEW_OPEN rows open already */
		} else {   /* Delete on a watch's own row: the parts below it are not watches */
			int w = 0;
			while (w < nwatch && (r->depth || !t || strcmp(watches[w], r->text))) w += 1;
			if (w == nwatch) return 1;
			free(watches[w]), memmove(watches + w, watches + w + 1, (size_t)(--nwatch - w) * sizeof *watches);
		}
		look();
		return 1;
	}
	return 0;
}

static void stopped(Editor *e, const TargetEvent *t)
{
	if (state == ENDING) return;   /* sent before the quit was taken: no stop counts now (DebugLook.tla, "stopafterquit") */
	if (t->kind == TARGET_EXIT) {
		core_msg(e, loader > 1 ? (clr >= 0 ? "debug: the program does not start (Output says why)" : NO_START) : "debug: the program ended with code %llu", (unsigned long long)t->code);
		push(&(SessionCommand){.kind = SESSION_QUIT}, sizeof(SessionCommand));
		return;
	}
	sent = halted = 0;
	if (t->thread) thread = t->thread;
	/* the loader's breakpoint is the program's own, first (knowledge base 02): Visual Studio runs on past it, and from the start */
	if (t->kind == TARGET_MODULE || (t->kind == TARGET_BREAK && loader == 1)) {
		loader -= 1;
		start_run(e, ENGINE_RUN);
		return;
	}
	if (t->kind == TARGET_HALT && want == 1) {   /* F9's: on at once, with the breakpoints as they are now, Run To Cursor's places kept */
		start_run(e, how);
		return;
	}
	want = 0, state = STOPPED;   /* stopped before the loader's breakpoint: it is still to come, and run past */
	/* the cursor's line reached, and no breakpoint there: no word, as a step (Visual Studio says none) */
	int cursor = 0, other = 0;
	for (uint32_t i = 0; t->kind == TARGET_TRAP && i < run.m.c.count; i += 1)
		if (run.m.at[i] == t->addr) *(i < ahead ? &cursor : &other) = 1;
	ahead = 0;
	if (cursor && !other) said[0] = 0;
	else if (how == ENGINE_STEP_OUT && t->kind == TARGET_STEP && nframes && t->addr == frames[0].addr) snprintf(said, sizeof said, "no frame above this one to step out to");
	else snprintf(said, sizeof said, t->kind == TARGET_EXCEPTION ? "%s 0x%llx%s" : "%s", why[t->kind] ? why[t->kind] : "stopped", (unsigned long long)t->code, t->unhandled ? ", which no handler took" : "");
	ask((Ask){.kind = ASK_STACK, .thread = thread, .most = ASK_MOST, .tag = STACK}, "", 0);
}

/* The event in `in`: 1 when it is the engine's last */
static int take(Editor *e)
{
	const SessionEvent *ev = &in.ev;
	if (ev->gone) {
		if (clr < 0) pthread_join(s.thread, NULL), loop_unwatch(wakefd), shut();
		clr = -1, clr_in.n = 0;   /* homeros-clr ends by itself after its last word */
		state = NONE, ahead = 0, placing = 0, core_changed = 1;   /* a run to the cursor that ended without a stop ends here */
		forget(&at.path);
		nframes = 0, empty(e);   /* no program, nothing to show (Visual Studio empties them) */
		return 1;   /* every ask was answered before it (session.c, in order): no look is out (DebugLook.tla, EndsClean) */
	}
	if (ev->said) {   /* a breakpoint's message, the program running on: a line of Output */
		Buf *b = show(e, &out, &panes[1]) ? NULL : core_buf_find(e, out);
		char *t = (char *)(&in.ev + 1);
		t[ev->answer] = '\n';   /* the answer has room for it (session.c, ROOM) */
		if (b && text_len(b->text) == 1) core_buf_fill(e, b, t, ev->answer + 1, SIZE_MAX);   /* an empty buffer's one line is the first */
		else if (b) core_buf_append(e, b, t, ev->answer + 1);
	} else if (!ev->asked) {   /* a run's end: its breakpoints' hits, which go on from there */
		for (uint32_t k = 0; k < ev->answer / 4 && k < (uint32_t)ntook; k += 1)
			for (int i = 0; i < nbp; i += 1) if (bp[i].id == took[k]) memcpy(&bp[i].hits, (const char *)(ev + 1) + 4 * k, 4);
		stopped(e, &ev->stop);
	}
	else if (ev->tag == STACK) { if (state == STOPPED) framed(e, ev + 1, ev->answer); }   /* a key may have run it on meanwhile */
	else if (ev->tag >= LOCALS) {   /* a table's rows, unless it runs (what they show has gone; the engine answers stale only then) */
		looking -= looking > 0;
		if (state == STOPPED && ev->tag >= MEMORY) {   /* Memory 1's or Disassembly's: the address, then the bytes that could be read */
			Bytes *to = ev->tag == MEMORY ? &mem : &code;
			to->ok = ev->answer >= 8, to->n = to->ok ? ev->answer - 8 : 0;
			memcpy(&to->at, ev + 1, to->ok ? 8 : 0), memcpy(to->b, (const char *)(ev + 1) + 8, to->n);
			fill(e);
		} else if (state == STOPPED) tabled(e, (int)(ev->tag - LOCALS), (const char *)(ev + 1), ev->answer);
		if (!looking && again && state == STOPPED) look();
	} else if (ev->tag == CURSOR) {   /* the cursor's line's addresses: run to them, or move to the one in the thread's function; only while it still stands still */
		uint32_t k = ev->answer / 8 < PLACES ? ev->answer / 8 : PLACES, p = (uint32_t)placing;
		placing = 0;
		if (state != STOPPED) return 0;
		if (!k) core_msg(e, "debug: no code at this line");
		else if (p == 1) memcpy(run.m.at, ev + 1, 8 * (size_t)k), ahead = k, start_run(e, ENGINE_RUN);
		else ask((Ask){.kind = ASK_GOTO, .thread = thread, .tag = GOTO}, ev + 1, 8 * k);
	} else if (ev->tag == TIP) {   /* K's value: shown, unless it runs, or the cursor or the frames moved meanwhile (DebugLook.tla, TipNow) */
		AskRow r;
		char t[sizeof r.row.text + sizeof r.value + 4];
		tip.out = 0;
		if (state != STOPPED || ev->answer < 8 + sizeof r || e->buf->nr != tip.nr || e->win->line != tip.line || e->win->col != tip.col || frames_in != tip.frames || cur != tip.cur) return 0;
		memcpy(&r, (const char *)(ev + 1) + 8, sizeof r);
		core_float(e, t, (size_t)snprintf(t, sizeof t, "%s = %s", r.row.text, r.value), 0, NULL);
	} else if (ev->tag == GOTO) {   /* moved: the frames again, as at a step's stop */
		if (state != STOPPED) return 0;
		if (!ev->answer) core_msg(e, "debug: the next statement can only be set within the current function");
		else said[0] = 0, ask((Ask){.kind = ASK_STACK, .thread = thread, .most = ASK_MOST, .tag = STACK}, "", 0);
	} else {   /* a breakpoint's addresses, as many as fit: the run goes once all are in */
		size_t room = (sizeof run.m.at - used) / 9;
		uint32_t k = ev->answer / 8 < room ? ev->answer / 8 : (uint32_t)room;
		memcpy(run.m.at + run.m.c.count, ev + 1, 8 * (size_t)k), memset(of + run.m.c.count, (int)ev->tag, k);
		run.m.c.count += k, used += 9 * (size_t)k;
		if (--asks || state != BUSY) return 0;   /* Shift+F5 meanwhile: no run */
		/* wanted meanwhile, while the program stood still: F9's asks again with the breakpoints now, Ctrl-C's
		   stops there with no run (DebugPlace.tla, Send) */
		if (want == 1) go();
		else if (want == 2) stopped(e, &(TargetEvent){.kind = TARGET_HALT});
		else send_run();
	}
	return 0;
}

/* The engine thread's events, taken when it woke the loop: cleared first, then all taken, so none is left behind a wake (DebugQueue.tla) */
static void woke(void *ctx, int fd)
{
#ifndef _WIN32
	uint64_t n;
	if (read(fd, &n, 8) < 0) return;
#endif
	(void)fd;
	while (queue_pop(&s.events, &in, sizeof in, false) && !take(ctx)) {}
}

/* homeros-clr's output: each whole message taken; its end without its last word (it failed) taken as that word */
static void heard(void *ctx, int stream, const char *b, size_t n)
{
	uint32_t k;
	size_t at = 0;
	if (stream == 1 && b && str_add(&clr_in, b, n)) abort();
	while (clr >= 0 && clr_in.n - at >= 4 && (memcpy(&k, clr_in.s + at, 4), k < sizeof in && clr_in.n - at - 4 >= k)) {
		memcpy(&in, clr_in.s + at + 4, k), at += 4 + k;
		if (take(ctx)) return;
	}
	if (at) clr_in.n -= at, memmove(clr_in.s, clr_in.s + at, clr_in.n);
	if (!stream && clr >= 0) in.ev = (SessionEvent){.gone = true}, take(ctx);
}

int debug_start(Editor *e, const char *cmdline)
{
	if (state != NONE) { core_msg(e, "debug: a program is being debugged (Shift+F5 ends it)"); return -1; }
	if (!*cmdline) { core_msg(e, "E471: Argument required"); return -1; }
	struct { SessionCommand c; char text[1024]; } m = {.c.kind = SESSION_OPEN};
	size_t n = strlen(cmdline) + 1;
	if (n > sizeof m.text) { core_msg(e, "debug: the command line is too long"); return -1; }
	/* a .NET program (dotnet and its assembly, as SPC m d starts it): homeros-clr beside the editor's binary, else on PATH */
	size_t w = strcspn(cmdline, " ");
	if (w >= 6 && !strncmp(cmdline + w - 6, "dotnet", 6) && (w == 6 || cmdline[w - 7] == '/' || cmdline[w - 7] == '\\')) {
		char exe[4096];
		proc_beside(exe, sizeof exe, "homeros-clr");
		char *argv[] = { exe, NULL };
		if ((clr = proc_spawn(argv, NULL, heard, e)) < 0) { core_msg(e, "debug: %s does not start", exe); return -1; }
	}
#ifdef _WIN32
	HANDLE h = clr >= 0 ? NULL : CreateEventA(NULL, FALSE, FALSE, NULL);   /* auto-reset: the loop's wait clears it (rule 3) */
	wakefd = h ? (int)(intptr_t)h : -1;
#else
	wakefd = clr >= 0 ? -1 : eventfd(0, EFD_CLOEXEC);
#endif
	if (clr < 0 && (wakefd < 0 || loop_watch(wakefd, woke, e))) {
		if (wakefd >= 0) shut();
		core_msg(e, "debug: cannot watch the engine thread");
		return -1;
	}
	memcpy(m.text, cmdline, n);
	core_unzoom(e);
	tidy(e);   /* before it runs: two that met are one */
	state = BUSY, loader = 2, sent = want = halted = 0;
	for (int i = 0; i < nbp; i += 1) bp[i].hits = 0, bp[i].line = bp[i].m.line;   /* each session counts from 0, as Visual Studio's */
	while (nstarts) free(starts[--nstarts].path);
	for (const Buf *b = e->bufs; b; b = b->next) nstarts += 1;
	free(starts), starts = malloc((size_t)nstarts * sizeof *starts), nstarts *= starts != NULL, started = time(NULL);
	int k = 0;
	for (const Buf *b = e->bufs; b && k < nstarts; b = b->next)
		if (b->path && (starts[k].path = strdup(b->path))) starts[k].len = text_len(b->text), starts[k++].hash = hash(b->text);
	nstarts = k;
	if (out && core_buf_find(e, out)) core_buf_fill(e, core_buf_find(e, out), "\n", 1, SIZE_MAX);
	if (clr < 0) session_start(&s, wake, NULL);
	push(&m, sizeof m.c + n);
	core_msg(e, "debug: starting %s", cmdline);   /* said now: the first stop comes on a later turn of the loop */
	return 0;
}

/* F9: a breakpoint on the cursor's line, or none again (Visual Studio's Toggle Breakpoint); it goes with the next run */
/* What K shows at a stop, into x: the Visual area, or the C name under the cursor with what it is a member of (at c in
   a->b[i].c: a->b[i].c; at b: a->b), as Visual Studio's DataTip takes it; its length (0: none; VIEW_TEXT or more: too
   long, x not written) */
static size_t under(Editor *e, char *x)
{
	size_t len, a, z, c = e->win->col;
	if (e->ks.visual) {
		core_visual(e, &a, &z);
		return z - a < VIEW_TEXT ? (x[text_read(e->buf->text, a, x, z - a)] = 0, z - a) : z - a;
	}
	const unsigned char *t = core_line(e, e->win->line, &len);
#define NAMED(k) (isalnum(t[k]) || t[k] == '_')
	if (c >= len || !NAMED(c)) return 0;
	for (z = c; z < len && NAMED(z); z += 1) {}
	for (a = c; a && NAMED(a - 1); a -= 1) {}
	for (size_t q;; a = q) {   /* . or -> with the name before it, and that name's [...]s */
		if (a && t[a - 1] == '.') q = a - 1;
		else if (a > 1 && t[a - 2] == '-' && t[a - 1] == '>') q = a - 2;
		else break;
		while (q && t[q - 1] == ']') {   /* back to its [ (none: q comes to 0) */
			int d = 0;
			do d += (t[q - 1] == ']') - (t[q - 1] == '['), q -= 1; while (q && d);
		}
		if (!q || !NAMED(q - 1)) break;
		while (q && NAMED(q - 1)) q -= 1;
	}
#undef NAMED
	return z - a < VIEW_TEXT ? (memcpy(x, t + a, z - a), x[z - a] = 0, z - a) : z - a;
}

/* The cursor's line's breakpoint; nbp: none */
static int find(const Editor *e)
{
	int i = 0;
	tidy(e);
	while (i < nbp && (bp[i].m.line != e->win->line || !same(bp[i].path, e->buf))) i += 1;
	return i;
}

/* b's text not as when the program started (an edit undone again is as it was): its lines may no longer be the
   program's.  One not open then was as on disk, unless it was written or edited since */
static int changed_since(const Buf *b)
{
	struct stat st;
	if (state == NONE) return 0;
	for (int k = 0; k < nstarts; k += 1)
		if (!strcmp(starts[k].path, b->path)) return starts[k].len != text_len(b->text) || starts[k].hash != hash(b->text);
	return core_modified(b) || (!stat(b->path, &st) && st.st_mtime >= started);
}

static void toggle(Editor *e)
{
	const char *path = e->buf->path;
	int i = find(e);
	if (!path) { core_msg(e, "debug: a breakpoint needs a file"); return; }
	if (i < nbp) for (; i < nbp; i = find(e)) drop(i);   /* two that met while it runs too */
	else if (nbp == BREAKPOINTS) { core_msg(e, "debug: %d breakpoints are the most", BREAKPOINTS); return; }
	else bp[nbp].path = strdup(path), bp[nbp].m = (Mark){e->win->line, 0, 1}, bp[nbp].line = changed_since(e->buf) ? SIZE_MAX : e->win->line, bp[nbp].id = ++ids, bp[nbp].cond = bp[nbp].say = NULL, bp[nbp].hits = bp[nbp].rule = bp[nbp].every = 0, nbp += 1, core_marks = marks;
	changed();
	if (i == nbp - 1 && bp[i].line == SIZE_MAX) core_msg(e, "debug: the file changed since the program started: the breakpoint is in from the next start");
}

int debug_key(Editor *e, int key)
{
	static const struct { int key; uint32_t how; } runs[] = {{KEY_F5, ENGINE_RUN}, {KEY_F10, ENGINE_STEP_OVER_LINE}, {KEY_F11, ENGINE_STEP_INTO_LINE}, {KEY_S_F11, ENGINE_STEP_OUT}};
	if (key == KEY_F9) return toggle(e), 1;
	if (key == KEY_CS_F9) {   /* all of them (Visual Studio's Delete All Breakpoints, without its question) */
		core_msg(e, nbp ? "debug: all breakpoints deleted" : "debug: no breakpoints");
		if (nbp) changed();
		while (nbp) drop(0);
		return 1;
	}
	if (key == KEY_CTRL_C && state == BUSY) return wish(2), 1;   /* Visual Studio's Break All (Ctrl+Alt+Break): it stops where it is */
	/* K at a stop, in a file: the value of what is under the cursor, in a float there (Visual Studio's DataTip), at the frame
	   looked at; one ask out (a K meanwhile does nothing).  Elsewhere K is the language server's (hover) */
	static char x[sizeof(View) + VIEW_TEXT];
	size_t n;
	if (key == 'K' && state == STOPPED && e->mode == MODE_NORMAL && e->buf->path && (n = under(e, x + sizeof(View)))) {
		if (n >= VIEW_TEXT) core_msg(e, "debug: the expression is too long");   /* as :Watch says */
		else if (!tip.out) {
			tip = (struct Tip){1, e->buf->nr, e->win->line, e->win->col, frames_in, cur};
			ask((Ask){.kind = ASK_ROWS, .thread = thread, .frame = cur, .roots = ASK_TEXTS, .most = 1, .tag = TIP}, x, sizeof(View) + strlen(x + sizeof(View)) + 1);
		}
		return 1;
	}
	/* Ctrl+F10 Run To Cursor, Ctrl+Shift+F10 Set Next Statement: the cursor's line's code asked for first */
	if ((key == KEY_C_F10 || key == KEY_CS_F10) && state != NONE) {
		if (state == STOPPED && e->buf->path && !placing) placing = key == KEY_C_F10 ? 1 : 2, ask_line(e->buf->path, e->win->line, CURSOR);
		return 1;
	}
	if ((key == KEY_ENTER || key == KEY_DEL) && state == STOPPED && pane && e->buf->nr == pane && e->mode == MODE_NORMAL && !e->ks.visual) return pane_key(e, key);
	if (key == KEY_S_F5 && state != NONE) {
		push(&(SessionCommand){.kind = SESSION_QUIT}, sizeof(SessionCommand));
		state = ENDING;
		core_msg(e, "debug: ended");
		core_float(e, NULL, 0, 0, NULL);
		return 1;
	}
	for (size_t i = 0; i < sizeof runs / sizeof *runs; i += 1)
		if (key == runs[i].key && state != NONE) {
			if (state == STOPPED) start_run(e, runs[i].how), core_changed = 1;   /* while it runs, the keys wait for a stop (Visual Studio greys them) */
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
	core_unzoom(e);
	if (show(e, &pane, &panes[0])) return -1;
	if (state == STOPPED && nframes) look();
	else fill(e);
	return 0;
}

int debug_memory(Editor *e, const char *expression)
{
	if (strlen(expression) >= VIEW_TEXT) return debug_watch(e, expression);   /* which says it is too long, and adds none */
	free(memx), memx = *expression ? strdup(expression) : NULL, mem.ok = 0;
	return debug_watch(e, "");   /* the windows shown, looked at again */
}

int debug_disassembly(Editor *e)
{
	dis = !dis;
	return debug_watch(e, "");
}

int debug_sign(const Buf *b, size_t l)
{
	if (at.path && at.m.line == l && same(at.path, b)) return 2;
	for (int i = 0; i < nbp; i += 1) if ((bp[i].m.line == l || (bp[i].m.line > l && l + 1 == text_lines(b->text))) && same(bp[i].path, b)) return state != NONE && bp[i].line == SIZE_MAX ? 5 : bp[i].say ? 4 : bp[i].cond || bp[i].rule ? 3 : 1;
	return 0;
}

/* :Break if {expression}, hits [>= | %] {count}, log {message}: Visual Studio's Breakpoint Settings, Conditions (Conditional
   Expression, Hit Count) and Actions (a message, Continue code execution): the engine looks at them where the thread comes
   to the breakpoint (session.c, pass); with none after the word, that one is gone again */
static const char *const rules[] = {"", "=", ">=", "%"};   /* :Break hits's, by SessionBreak's rule */

/* :Break alone: the breakpoints as the quickfix list, in the order they were set, each with what :Break gave it and its
   hits so far (Visual Studio's Breakpoints window) */
static void list(Editor *e)
{
	LspLoc v[BREAKPOINTS];
	Str t = {0};
	tidy(e);
	for (uint32_t k = 0, last = 0; k < (uint32_t)nbp; k += 1) {
		int m = 0;
		for (int i = 0; i < nbp; i += 1) if (bp[i].id > last && (bp[m].id <= last || bp[i].id < bp[m].id)) m = i;
		size_t a = t.n;
		last = bp[m].id;
		if (bp[m].cond) str_addf(&t, ", if %s", bp[m].cond);
		if (bp[m].rule) str_addf(&t, ", hits %s %u", rules[bp[m].rule], bp[m].every);
		if (bp[m].say) str_addf(&t, ", log %s", bp[m].say);
		if (bp[m].hits) str_addf(&t, ", hit %u times", bp[m].hits);
		str_addz(&t, t.n == a ? ", breakpoint" : ""), str_add(&t, "", 1);
		v[k] = (LspLoc){.path = bp[m].path, .line = bp[m].m.line, .a = a + 2};
	}
	for (int k = 0; k < nbp; k += 1) v[k].text = t.s + v[k].a;
	if (nbp && t.s) tools_locs(e, v, nbp, 1);
	else core_msg(e, "debug: no breakpoints");
	str_free(&t);
}

int debug_break(Editor *e, const char *args)
{
	static const char *const word[] = {"if", "hits", "log"};
	size_t w = 0, n = 0;
	if (!*args) return list(e), 0;
	while (w < 3 && (n = strlen(word[w]), strncmp(args, word[w], n) || (args[n] && args[n] != ' ' && args[n] != '\t'))) w += 1;
	const char *x = w < 3 ? args + n + strspn(args + n, " \t") : NULL;
	uint32_t rule = 0;
	unsigned long long every = 1;   /* long has 32 bits on Windows */
	char *end = NULL;
	if (w == 1 && *x) {   /* = alone is the rule Visual Studio's dialog starts with */
		rule = SESSION_MULTIPLE;
		while (rule > SESSION_EQUAL && strncmp(x, rules[rule], strlen(rules[rule]))) rule -= 1;
		x += strncmp(x, rules[rule], 1) ? 0 : strlen(rules[rule]), x += strspn(x, " \t");
		every = *x >= '0' && *x <= '9' ? strtoull(x, &end, 10) : 0;
		if (end) end += strspn(end, " \t");
	}
	if (!x || (end && *end) || !every || every > UINT32_MAX) { core_msg(e, "debug: :Break if {expression}, :Break hits [= | >= | %%] {count}, :Break log {message}"); return -1; }
	if (strlen(x) >= VIEW_TEXT) { core_msg(e, "debug: the %s is too long", w ? "message" : "condition"); return -1; }
	int i = find(e);
	if (i == nbp) toggle(e);
	if (i == nbp) return -1;   /* none could be set: said */
	if (w == 1) bp[i].rule = rule, bp[i].every = (uint32_t)every;
	else free(w ? bp[i].say : bp[i].cond), *(w ? &bp[i].say : &bp[i].cond) = *x ? strdup(x) : NULL;
	changed();
	return 0;
}

/* O(1): at most BREAKPOINTS to look at */
int debug_signs(const Buf *b)
{
	int any = same(at.path, b);
	for (int i = 0; i < nbp && !any; i += 1) any = same(bp[i].path, b);
	return any;
}
