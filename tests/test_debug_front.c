/* requirements (design/FEATURES.md): F4.9 F4.15 */
/* The editor's side of the debugger (src/debug/debug.c) against the protocol
   of its two queues, which is rule 4's own wall: this test plays the engine
   thread, so no program and no target are needed.  debug.c is compiled a
   second time under other names (tests/test_text_rope.c's way), with its
   one call that starts the engine thread made the test's; the core's
   drawing too, so the sign column asks this copy for its signs.
   1. F9 sets and clears a breakpoint; :Debug sends the command line; the
      engine's first stop and the loader's breakpoint are run on, each run
      carrying the addresses the breakpoints' asks brought.
   2. A stop asks for the frame and the cursor goes to its line; "→" there,
      over a breakpoint; "●" on a breakpoint over a git change.
   3. F10, F11 and Shift+F11 step that thread; keys while it runs send nothing.
   4. The program's end and a program that does not start say so and end the
      session; Shift+F5 ends it, and a stop sent before the engine took it
      does not count (design/specs/DebugLook.tla).
   5. The edges: a buffer without a file, the 65th breakpoint, a command line
      too long or none, a breakpoint's file outside the current directory, a
      second buffer's signs, a stop in Visual or insert mode, a frame with no
      line, no file on disk or no frame at all, a halt's thread, a frame's
      answer while it runs, the wake cleared and closed, a redraw for each.
   6. Visual Studio's Call Stack, Locals and Watch 1 windows below the code: a
      stop's frames and tables in columns; Enter opens and closes a row and
      switches to a frame (the code at its line, its tables asked); :Watch adds
      an expression, Delete takes it away; a table's answer after a key ran the
      program on shows nothing; the end and a stop without a frame empty them.
      Their edges: ASK_MOST frames and rows of a longer answer, 32 watches,
      VIEW_OPEN open rows, a row that opens by the engine's count of its parts
      (a char [8] does, a void * does not), Delete on a watch's part, a frame
      without a name or a line, a module's directory, the 40 and 60 column
      caps, the keys in Visual and insert mode, a read-only buffer.
   8. (before 4) :Break if: a condition sent with its breakpoint's addresses.
   9. (before 4) :Break hits and log; :Break alone lists the breakpoints as the quickfix list.
  11. (in 6) :Memory: Memory 1 below the tables (Visual Studio's Memory window).
  12. (in 6) :Disassembly: the code around the frame (Visual Studio's Disassembly window).
  10. (before 4) K at a stop: the value under the cursor in a float (Visual Studio's DataTip).
   7. Ctrl+F10 Run To Cursor and Ctrl+Shift+F10 Set Next Statement: what is
      asked and run, and their answers taken only while the program still
      stands still (design/specs/DebugLook.tla, Cursor).
      The whole test has 300 s (a lost wake hangs it). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "git.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#define debug_start t_debug_start
#define debug_key t_debug_key
#define debug_sign t_debug_sign
#define debug_signs t_debug_signs
#define debug_watch t_debug_watch
#define debug_memory t_debug_memory
#define debug_disassembly t_debug_disassembly
#define debug_break t_debug_break
#define session_start play_start
#include "../src/debug/debug.c"
#define core_draw t_core_draw
#define core_pum t_core_pum
#define pum_side t_pum_side
#define core_title t_core_title
#include "../src/core/draw.c"

static void *nothing(void *arg) { return arg; }
/* the engine thread's start, played: the queues as session_start makes them, and a thread that ends at once, for the join */
void play_start(Session *t, void (*w)(void *), void *arg)
{
	queue_init(&t->commands, 0, 0), queue_init(&t->events, w, arg);
	CHECK(!pthread_create(&t->thread, 0, nothing, 0));
}

static union { uint64_t align[QUEUE_BYTES / 8]; SessionCommand c; } got;
static uint32_t got_n;
static const void *more(void) { return &got.c + 1; }
/* the editor's next command (none: kind -1) */
static uint32_t command(void)
{
	return (got_n = queue_pop(&s.commands, &got, sizeof got, false)) ? got.c.kind : (uint32_t)-1;
}
/* an event with its answer, as the engine thread pushes it; then the editor's loop takes it */
static void event(SessionEvent ev, const void *answer, uint32_t n)
{
	static union { uint64_t align[QUEUE_BYTES / 8]; SessionEvent ev; } m;
	ev.answer = n, m.ev = ev;
	memcpy(&m.ev + 1, answer, n);
	CHECK(queue_push(&s.events, &m, (uint32_t)(sizeof ev + n), false));
	CHECK(loop_once(1000) == 0);
}
static void stop(int kind, uint64_t code) { event((SessionEvent){.stop = {.kind = kind, .thread = 7, .code = code}}, "", 0); }
/* the editor asks where the breakpoint of line l (from 1) is; the answer: two places, so a run carries both */
static void places(const char *file, size_t l, uint64_t a)
{
	char want[64];
	snprintf(want, sizeof want, "%s:%zu", file, l);
	CHECK(command() == SESSION_ASK);
	const Ask *q = more();
	CHECK(q->kind == ASK_PLACES && !strcmp((const char *)(q + 1), want));
	event((SessionEvent){.asked = true, .tag = q->tag}, (uint64_t[]){a, a + 0x40}, 16);
}
/* the run that follows: of kind h, by thread 7 for a step, with the n addresses from a on, each of a breakpoint (or the
   cursor's line's), the breakpoints with no hits, no condition, no message */
static void ran(uint32_t h, uint32_t n, uint64_t a)
{
	const unsigned char *b = (const unsigned char *)more() + 8 * n;
	CHECK(command() == SESSION_RUN && got.c.how == h && got.c.count == n && got_n == sizeof got.c + 9 * n + (sizeof(SessionBreak) + 2) * (uint32_t)nbp);
	for (uint32_t i = 0; i < n; i++) CHECK(b[i] < nbp || b[i] == SESSION_NONE);
	for (uint32_t i = 0; i < (sizeof(SessionBreak) + 2) * (uint32_t)nbp; i++) CHECK(!b[n + i]);
	CHECK(h == ENGINE_RUN || got.c.thread == 7);
	for (uint32_t i = 0; i < n; i++) CHECK(((const uint64_t *)more())[i] == a + 0x40 * i);
	CHECK(command() == (uint32_t)-1);
}
/* a stop: the editor asks for the stack, whose n frames are v */
static void stack(const AskFrame *v, uint32_t n)
{
	CHECK(command() == SESSION_ASK);
	const Ask *q = more();
	CHECK(q->kind == ASK_STACK && q->thread == 7 && q->first == 0 && q->most == ASK_MOST && q->tag == STACK);
	event((SessionEvent){.asked = true, .tag = STACK}, v, n * (uint32_t)sizeof *v);
}
/* then a table's rows at frame f (tag LOCALS or WATCH), with so many rows open (-1: any) and, for Watch 1, the first
   expression watched (NULL: none); the answer: all of its rows, and the n rows r */
static void rows(uint32_t f, uint32_t tag, uint32_t open, const char *watched, const AskRow *r, uint32_t n, uint64_t all)
{
	static union { uint64_t align[QUEUE_BYTES / 8]; char b[QUEUE_BYTES / 2]; } m;
	CHECK(command() == SESSION_ASK);
	const Ask *q = more();
	const View *v = (const View *)(q + 1);
	CHECK(q->kind == ASK_ROWS && q->thread == 7 && q->frame == f && q->tag == tag && q->roots == (tag == LOCALS ? ASK_LOCALS : ASK_TEXTS) && q->most == ASK_MOST);
	CHECK(open == (uint32_t)-1 || v->count == open);
	CHECK(watched ? got_n > sizeof got.c + sizeof *q + sizeof *v && !strcmp((const char *)(v + 1), watched) : got_n == sizeof got.c + sizeof *q + sizeof *v);
	memcpy(m.b, &all, 8); if (n) memcpy(m.b + 8, r, n * sizeof *r);
	event((SessionEvent){.asked = true, .tag = tag}, m.b, 8 + n * (uint32_t)sizeof *r);
}
/* then Memory 1's ask at frame f for x; the answer: the address a, then n bytes from 60 on (value 0: none at all) */
static void memory(uint32_t f, const char *x, uint64_t a, uint32_t n, int value)
{
	static union { uint64_t align[1 + MEMORY_BYTES / 8]; unsigned char b[8 + MEMORY_BYTES]; } m;
	CHECK(command() == SESSION_ASK);
	const Ask *q = more();
	CHECK(q->kind == ASK_MEMORY && q->thread == 7 && q->frame == f && q->most == MEMORY_BYTES && q->tag == MEMORY && q->first == 0);
	CHECK(!strcmp((const char *)(q + 1), x) && got_n == sizeof got.c + sizeof *q + strlen(x) + 1);
	memcpy(m.b, &a, 8);
	for (uint32_t i = 0; i < n; i++) m.b[8 + i] = (unsigned char)(i + 60);
	event((SessionEvent){.asked = true, .tag = MEMORY}, m.b, value ? 8 + n : 0);
}
/* then Disassembly's ask at frame f, whose address is pc; the answer: from CODE_BEFORE bytes before pc (moved by off), the
   n bytes b */
static void code_of(uint32_t f, uint64_t pc, uint64_t off, const unsigned char *b, uint32_t n)
{
	static union { uint64_t align[1 + MEMORY_BYTES / 8]; unsigned char b[8 + MEMORY_BYTES]; } m;
	char x[32];
	uint64_t a = pc - CODE_BEFORE + off;
	snprintf(x, sizeof x, "0x%llx", (unsigned long long)pc);
	CHECK(command() == SESSION_ASK);
	const Ask *q = more();
	CHECK(q->kind == ASK_MEMORY && q->thread == 7 && q->frame == f && q->most == MEMORY_BYTES && q->tag == CODE && q->first == -(uint64_t)CODE_BEFORE);
	CHECK(!strcmp((const char *)(q + 1), x) && got_n == sizeof got.c + sizeof *q + strlen(x) + 1);
	memcpy(m.b, &a, 8), memcpy(m.b + 8, b, n);
	event((SessionEvent){.asked = true, .tag = CODE}, m.b, 8 + n);
}
/* keys typed, as keys_feed takes them */
static void typed(Editor *e, const char *k)
{
	while (*k) keys_feed(e, (unsigned char)*k++, 0);
}
/* a stop at line l (from 1) of path, in a function with no variables */
static void frame(const char *path, uint32_t l)
{
	AskFrame f = {.addr = 0x1000, .line = l};
	snprintf(f.file, sizeof f.file, "%s", path);
	stack(&f, 1);
	rows(0, LOCALS, (uint32_t)-1, NULL, NULL, 0, 0), rows(0, WATCH, (uint32_t)-1, NULL, NULL, 0, 0);
}
/* K's ask: the expression x at the frame looked at, alone, no row open (part 10) */
static void tip_asked(const char *x)
{
	CHECK(command() == SESSION_ASK);
	const Ask *q = more();
	const View *v = (const View *)(q + 1);
	CHECK(q->kind == ASK_ROWS && q->thread == 7 && q->frame == cur && q->roots == ASK_TEXTS && q->most == 1 && q->tag == TIP && !v->count);
	CHECK(!strcmp((const char *)(v + 1), x) && got_n == sizeof got.c + sizeof *q + sizeof *v + strlen(x) + 1);
}
/* its answer: one row of all one, x with the value */
static void tip_answer(const char *x, const char *value)
{
	static union { uint64_t align[1 + sizeof(AskRow) / 8]; char b[8 + sizeof(AskRow)]; } m;
	AskRow r = {.parts = 1};
	snprintf(r.row.text, sizeof r.row.text, "%s", x), snprintf(r.value, sizeof r.value, "%s", value);
	memcpy(m.b, &(uint64_t){1}, 8), memcpy(m.b + 8, &r, sizeof r);
	event((SessionEvent){.asked = true, .tag = TIP}, m.b, sizeof m.b);
}
/* the float at the cursor holds want (NULL: there is none) */
static int floats(const Editor *e, const char *want)
{
	char b[512];
	if (!e->pop || !want) return !e->pop == !want;
	b[text_read(e->pop->buf->text, 0, b, sizeof b - 1)] = 0;
	if (strncmp(b, want, strlen(want))) printf("the float holds:\n%s\n", b);
	return !strncmp(b, want, strlen(want));
}
/* buffer nr (the windows', Output) holds `want` whole (exact) or as a part */
static int holds(Editor *e, int nr, const char *want, int exact)
{
	static char b[16384];
	const Buf *p = nr ? core_buf_find(e, nr) : NULL;
	size_t n = p ? text_read(p->text, 0, b, sizeof b - 1) : 0;
	b[n] = 0;
	int ok = p && (exact ? !strcmp(b, want) : strstr(b, want) != NULL);
	if (!ok) printf("the buffer holds:\n%s", b);
	return ok;
}
/* run from a zoomed window, x ends the zoom: what it shows is seen */
#define SEEN(x) do { int h = e.win->h; core_zoom(&e); CHECK(e.win->h > h && (x) && e.win->h == h); } while (0)
static int shows(Editor *e, const char *want, int exact) { return holds(e, pane, want, exact); }
static void gone(void)
{
	CHECK(command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(state == NONE && wakefd == -1);
}
/* the wake was taken: nothing left to read on it */
static int cleared(void) { return poll(&(struct pollfd){.fd = wakefd, .events = POLLIN}, 1, 0) == 0; }
/* a key or an answer asked for a redraw */
static int redrawn(void) { int c = core_changed; core_changed = 0; return c; }
static const Cell *sign(const Grid *g, const Editor *e, size_t l) { return &g->c[(e->win->y + (int)l) * g->cols + e->win->x]; }

int main(void)
{
	static Editor e;
	static Grid g;
	char dir[] = "/tmp/debug_frontXXXXXX", cmd[300], path[300];
	alarm(300);
	CHECK(mkdtemp(dir) && !chdir(dir));
	CHECK(!system("git init -q && git config user.email t@t && git config user.name t && printf 'a\\nb\\nc\\nd\\ne\\n' > f.c && git add f.c && git commit -qm f"
	              " && printf 'a\\nB\\nc\\nD\\ne\\n' > f.c && mkdir sub && seq 70 > sub/g.c"));
	/* 30 rows: with the windows below it, the code's window still shows its first lines with scrolloff 6 */
	CHECK(!core_open(&e, "f.c") && !grid_resize(&g, 30, 40));
	git_attach(e.buf);
	for (int i = 0; i < 400 && git_sign(e.buf, 1) != '~'; i++) CHECK(loop_once(20) == 0);
	snprintf(path, sizeof path, "%s/f.c", dir);

	/* 1 */
	core_goto(&e, 3, 0);
	CHECK(t_debug_key(&e, KEY_F9) && t_debug_sign(e.buf, 3) == 1 && t_debug_signs(e.buf));
	CHECK(t_debug_key(&e, KEY_F9) && !t_debug_sign(e.buf, 3) && !t_debug_signs(e.buf));
	CHECK(t_debug_key(&e, KEY_F9));
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_F9) && t_debug_sign(e.buf, 1) == 1 && t_debug_sign(e.buf, 3) == 1 && !t_debug_sign(e.buf, 2));
	typed(&e, "ggOx\x1b");   /* they follow the text from the first (part 13) */
	CHECK(t_debug_sign(e.buf, 2) == 1 && t_debug_sign(e.buf, 4) == 1 && !t_debug_sign(e.buf, 1));
	typed(&e, "u");
	CHECK(t_debug_sign(e.buf, 1) == 1 && t_debug_sign(e.buf, 3) == 1 && !t_debug_sign(e.buf, 2) && !core_modified(e.buf));
	CHECK(!t_debug_key(&e, KEY_F5) && !t_debug_key(&e, KEY_F10) && !t_debug_key(&e, KEY_C_F10) && !t_debug_key(&e, KEY_CS_F10));   /* no session: not the debugger's (F5 stays SQL's elsewhere) */
	CHECK(t_debug_start(&e, "") == -1 && !strcmp(e.msg, "E471: Argument required") && state == NONE);
	char huge[1100];
	memset(huge, 'x', sizeof huge - 1), huge[sizeof huge - 1] = 0;
	CHECK(t_debug_start(&e, huge) == -1 && strstr(e.msg, "too long") && state == NONE && command() == (uint32_t)-1);
	CHECK(t_debug_start(&e, "prog.exe --flag") == 0 && command() == SESSION_OPEN && !strcmp(more(), "prog.exe --flag"));
	CHECK(t_debug_start(&e, "other.exe") == -1);
	stop(TARGET_MODULE, 0);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x2000);
	CHECK(command() == SESSION_RUN && got.c.how == ENGINE_RUN && got.c.count == 4);
	stop(TARGET_BREAK, 0);   /* the loader's */
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);

	/* 2 */
	core_goto(&e, 0, 0);
	keys_feed(&e, 'V', 0);   /* Visual mode when the stop comes: it ends */
	redrawn();
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	CHECK(redrawn() && !e.ks.visual && e.mode == MODE_NORMAL);
	CHECK(e.win->line == 3 && t_debug_sign(e.buf, 3) == 2 && t_debug_sign(e.buf, 1) == 1 && strstr(e.msg, "breakpoint"));
	t_core_draw(&e, NULL, &g);
	CHECK(sign(&g, &e, 3)->len == 3 && !memcmp(grid_text(sign(&g, &e, 3)), "\xe2\x86\x92", 3) && sign(&g, &e, 3)->face == FACE_DEBUG_STOPPED);
	CHECK(git_sign(e.buf, 1) == '~' && sign(&g, &e, 1)->len == 3 && !memcmp(grid_text(sign(&g, &e, 1)), "\xe2\x97\x8f", 3) && sign(&g, &e, 1)->face == FACE_DEBUG_BREAKPOINT);
	CHECK(sign(&g, &e, 0)->ch[0] == ' ');
	CHECK(cleared());
	CHECK(!core_edit_file(&e, "sub/g.c", 0) && !t_debug_sign(e.buf, 3) && !t_debug_signs(e.buf) && !core_edit_file(&e, "f.c", 0) && e.win->line == 3);   /* another buffer has neither sign */

	/* 3 */
	static const struct { int key; uint32_t how, line; } steps[] = {{KEY_F10, ENGINE_STEP_OVER_LINE, 5}, {KEY_F11, ENGINE_STEP_INTO_LINE, 3}, {KEY_S_F11, ENGINE_STEP_OUT, 2}};
	for (int i = 0; i < 3; i++) {
		CHECK(t_debug_key(&e, steps[i].key));
		places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
		ran(steps[i].how, 4, 0x1000);
		CHECK(!t_debug_sign(e.buf, 3) || t_debug_sign(e.buf, 3) == 1);
		CHECK(t_debug_key(&e, KEY_F10) && t_debug_key(&e, KEY_F5) && command() == (uint32_t)-1);   /* it runs: the keys wait */
		stop(TARGET_STEP, 0);
		frame(path, steps[i].line);
		CHECK(e.win->line == steps[i].line - 1 && t_debug_sign(e.buf, steps[i].line - 1) == 2);
	}
	CHECK(!e.msg[0]);   /* a step says nothing: the breakpoint's word is gone */
	/* Step Out that stays where it stood (no frame above it: Linux has no unwinding yet) says so */
	CHECK(t_debug_key(&e, KEY_S_F11));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OUT, 4, 0x1000);
	event((SessionEvent){.stop = {.kind = TARGET_STEP, .thread = 7, .addr = 0x1000}}, "", 0);
	frame(path, 2);
	CHECK(strstr(e.msg, "no frame above this one to step out to"));
	/* a halt names no thread: the next step is still thread 7's */
	CHECK(t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	event((SessionEvent){.stop = {.kind = TARGET_HALT}}, "", 0);
	frame(path, 5);
	CHECK(strstr(e.msg, "halted") && t_debug_key(&e, KEY_F10));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OVER_LINE, 4, 0x1000);
	/* a frame's answer while it runs (a key ran it on before the answer came) moves nothing */
	AskFrame late = {.addr = 0x1000, .line = 1};
	memcpy(late.file, path, strlen(path) + 1);
	event((SessionEvent){.asked = true, .tag = STACK}, &late, sizeof late);
	CHECK(e.win->line == 4 && t_debug_sign(e.buf, 4) == 0);
	/* in insert mode, a stop in a file not on disk: back to Normal mode, no source, the buffer kept */
	keys_feed(&e, 'i', 0);
	stop(TARGET_STEP, 0);
	frame("/nowhere/lost.c", 9);
	CHECK(e.mode == MODE_NORMAL && strstr(e.msg, "no source") && e.buf->path && !strcmp(e.buf->path, "f.c") && !at.path);
	CHECK(t_debug_key(&e, KEY_F10));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OVER_LINE, 4, 0x1000);
	stop(TARGET_STEP, 0);
	frame(path, 0);   /* no line */
	CHECK(strstr(e.msg, "no source") && e.win->line == 4);
	CHECK(t_debug_key(&e, KEY_F10));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OVER_LINE, 4, 0x1000);
	stop(TARGET_STEP, 0);
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = STACK}, "", 0);   /* no frame: no tables asked, the windows empty */
	CHECK(strstr(e.msg, "no frame") && shows(&e, "Call Stack\nLocals\nWatch 1\n", 1));

	/* 7: Ctrl+F10 Run To Cursor: the cursor's line's places first in that run, one ask out at a time; its stop says
	   nothing, as a step; with no breakpoint the run carries the cursor's places alone */
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, KEY_C_F10) && t_debug_key(&e, KEY_C_F10));
	places("f.c", 3, 0xF80);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 6, 0xF80);
	event((SessionEvent){.stop = {.kind = TARGET_TRAP, .thread = 7, .addr = 0xFC0}}, "", 0);
	frame(path, 3);
	CHECK(!e.msg[0] && e.win->line == 2 && t_debug_sign(e.buf, 2) == 2);
	core_goto(&e, 1, 0), t_debug_key(&e, KEY_F9), core_goto(&e, 3, 0), t_debug_key(&e, KEY_F9);
	core_goto(&e, 4, 0);
	CHECK(t_debug_key(&e, KEY_C_F10));
	places("f.c", 5, 0x5000);
	ran(ENGINE_RUN, 2, 0x5000);
	event((SessionEvent){.stop = {.kind = TARGET_TRAP, .thread = 7, .addr = 0x5000}}, "", 0);
	frame(path, 5);
	CHECK(!e.msg[0] && e.win->line == 4);
	/* Ctrl+Shift+F10 Set Next Statement: all of the line's places go (a template's line is in each instance; the
	   engine takes the one in the thread's function), then the stack again; refused, it says so and asks nothing */
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_CS_F10));
	places("f.c", 2, 0x2000);
	CHECK(command() == SESSION_ASK);
	const Ask *to = more();
	CHECK(to->kind == ASK_GOTO && to->thread == 7 && got_n == sizeof got.c + sizeof *to + 16 && ((const uint64_t *)(to + 1))[0] == 0x2000 && ((const uint64_t *)(to + 1))[1] == 0x2040);
	event((SessionEvent){.asked = true, .tag = to->tag}, "\1", 1);
	frame(path, 2);
	CHECK(!e.msg[0] && e.win->line == 1 && t_debug_sign(e.buf, 1) == 2);
	core_goto(&e, 3, 0);
	CHECK(t_debug_key(&e, KEY_CS_F10));
	places("f.c", 4, 0x2000);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->kind == ASK_GOTO);
	event((SessionEvent){.asked = true, .tag = ((const Ask *)more())->tag}, "", 0);
	CHECK(strstr(e.msg, "within the current function") && state == STOPPED && command() == (uint32_t)-1);
	/* F10 before the move's answer: the answer then asks for nothing (the step's stop will) */
	CHECK(t_debug_key(&e, KEY_CS_F10));
	places("f.c", 4, 0x2000);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->kind == ASK_GOTO && t_debug_key(&e, KEY_F10));
	ran(ENGINE_STEP_OVER_LINE, 0, 0);
	event((SessionEvent){.asked = true, .tag = GOTO}, "\1", 1);
	CHECK(state == BUSY && command() == (uint32_t)-1);
	event((SessionEvent){.stop = {.kind = TARGET_STEP, .thread = 7}}, "", 0);
	frame(path, 4);
	/* typed before a stop's frame is in, and before its tables are: both still count (DebugLook.tla, Cursor) */
	AskFrame f3 = {.addr = 0x1000, .line = 3};
	memcpy(f3.file, path, strlen(path) + 1);
	CHECK(t_debug_key(&e, KEY_F10));
	ran(ENGINE_STEP_OVER_LINE, 0, 0);
	event((SessionEvent){.stop = {.kind = TARGET_STEP, .thread = 7}}, "", 0);
	core_goto(&e, 0, 0);
	CHECK(t_debug_key(&e, KEY_CS_F10));
	stack(&f3, 1);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == CURSOR);
	event((SessionEvent){.asked = true, .tag = CURSOR}, "", 0);
	rows(0, LOCALS, (uint32_t)-1, NULL, NULL, 0, 0), rows(0, WATCH, (uint32_t)-1, NULL, NULL, 0, 0);
	CHECK(strstr(e.msg, "no code") && e.win->line == 2 && t_debug_sign(e.buf, 2) == 2 && state == STOPPED);
	CHECK(t_debug_key(&e, KEY_F10));
	ran(ENGINE_STEP_OVER_LINE, 0, 0);
	event((SessionEvent){.stop = {.kind = TARGET_STEP, .thread = 7}}, "", 0);
	stack(&f3, 1);
	CHECK(t_debug_key(&e, KEY_C_F10));
	AskRow v = {.row = {.child = 21, .text = "v"}, .value = "5", .type = "int"};
	rows(0, LOCALS, (uint32_t)-1, NULL, &v, 1, 1), rows(0, WATCH, (uint32_t)-1, NULL, NULL, 0, 0);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == CURSOR);
	event((SessionEvent){.asked = true, .tag = CURSOR}, "", 0);
	CHECK(strstr(e.msg, "no code") && table[0].n == 1 && state == STOPPED);
	/* F10 before the cursor's answer: the answer is dropped, and at the next stop the keys ask again (PR 234's review, S4) */
	CHECK(t_debug_key(&e, KEY_C_F10) && command() == SESSION_ASK && ((const Ask *)more())->tag == CURSOR && t_debug_key(&e, KEY_F10));
	ran(ENGINE_STEP_OVER_LINE, 0, 0);
	event((SessionEvent){.asked = true, .tag = CURSOR}, (uint64_t[]){0x5000}, 8);
	CHECK(state == BUSY && command() == (uint32_t)-1);
	event((SessionEvent){.stop = {.kind = TARGET_STEP, .thread = 7}}, "", 0);
	frame(path, 3);
	CHECK(t_debug_key(&e, KEY_C_F10) && command() == SESSION_ASK && ((const Ask *)more())->tag == CURSOR);
	event((SessionEvent){.asked = true, .tag = CURSOR}, "", 0);
	CHECK(strstr(e.msg, "no code"));
	/* a line in more places than an ask holds: the move takes the first PLACES of them */
	static uint64_t places_many[PLACES + 900];
	for (size_t i = 0; i < sizeof places_many / 8; i++) places_many[i] = 0x10000 + 8 * i;
	CHECK(t_debug_key(&e, KEY_CS_F10) && command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = CURSOR}, places_many, sizeof places_many);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->kind == ASK_GOTO && got_n == sizeof got.c + sizeof(Ask) + QUEUE_BYTES / 2);   /* ask()'s room */
	CHECK(!memcmp((const Ask *)more() + 1, places_many, 8 * PLACES));
	event((SessionEvent){.asked = true, .tag = GOTO}, "", 0);
	CHECK(strstr(e.msg, "within the current function"));
	/* a run to the cursor that ends without reaching it: the next session's runs do not carry its places */
	core_goto(&e, 3, 0), t_debug_key(&e, KEY_F9), core_goto(&e, 1, 0), t_debug_key(&e, KEY_F9);
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, KEY_C_F10));
	places("f.c", 3, 0xF80);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 6, 0xF80);
	stop(TARGET_EXIT, 0);
	gone();
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	/* Shift+F5 before the cursor's answer: the answer sends nothing and "ended" stays */
	CHECK(t_debug_key(&e, KEY_C_F10) && command() == SESSION_ASK && t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.asked = true, .tag = CURSOR}, (uint64_t[]){0x5000}, 8);
	CHECK(state == ENDING && strstr(e.msg, "ended") && command() == (uint32_t)-1);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	CHECK(t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);

	/* 8: :Break if: the breakpoint's addresses carry its condition, the others none; set on a line without one, it
	   sets one (⊕); alone it takes the condition away; F9 takes the breakpoint with its condition */
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	core_goto(&e, 0, 0);
	CHECK(t_debug_break(&e, "iffy") == -1 && strstr(e.msg, ":Break if") && !t_debug_sign(e.buf, 0));
	char longer[VIEW_TEXT + 8];
	memset(longer, 'x', sizeof longer - 1), longer[sizeof longer - 1] = 0, memcpy(longer, "if ", 3);
	CHECK(t_debug_break(&e, longer) == -1 && strstr(e.msg, "too long") && !t_debug_sign(e.buf, 0));
	longer[3 + VIEW_TEXT] = 0;   /* VIEW_TEXT bytes: no room for its 0 (PR 243's review, R10) */
	CHECK(t_debug_break(&e, longer) == -1 && strstr(e.msg, "too long") && !t_debug_sign(e.buf, 0));
	longer[3 + VIEW_TEXT - 1] = 0;
	CHECK(t_debug_break(&e, longer) == 0 && t_debug_sign(e.buf, 0) == 3 && t_debug_key(&e, KEY_F9) && !t_debug_sign(e.buf, 0));
	core_goto(&e, 1, 0);
	CHECK(t_debug_break(&e, "if  n == 2") == 0 && t_debug_sign(e.buf, 1) == 3);
	t_core_draw(&e, NULL, &g);
	CHECK(sign(&g, &e, 1)->len == 3 && !memcmp(grid_text(sign(&g, &e, 1)), "\xe2\x8a\x95", 3) && sign(&g, &e, 1)->face == FACE_DEBUG_BREAKPOINT);
	CHECK(t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	CHECK(command() == SESSION_RUN && got.c.count == 4 && got_n == sizeof got.c + 32 + 4 + 2 * sizeof(SessionBreak) + 2 + 7 + 1);
	CHECK(!memcmp((const char *)more() + 32, "\0\0\1\1\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0n == 2\0", 4 + 14 + 12 + 7));
	stop(TARGET_TRAP, 0);
	frame(path, 2);
	CHECK(t_debug_sign(e.buf, 1) == 2);
	core_goto(&e, 1, 0);
	CHECK(t_debug_break(&e, "if") == 0 && t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	core_goto(&e, 4, 0);
	CHECK(t_debug_break(&e, "if\tv") == 0 && t_debug_sign(e.buf, 4) == 3 && t_debug_key(&e, KEY_F9) && !t_debug_sign(e.buf, 4));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)) && t_debug_break(&e, "if v") == -1 && strstr(e.msg, "needs a file"));
	CHECK(!core_win_goto(&e, 'p', 1) && e.buf->path && !strcmp(e.buf->path, "f.c"));
	CHECK(t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	/* while the answers come, F9 and :Break change the breakpoints: they are asked for again, and the run goes with them as
	   they are then (in force at once, as Visual Studio's; DebugPlace.tla, Send), from copies (review of PR 243, A and B).
	   A: line 2's, with a condition, taken away before its answer */
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	core_goto(&e, 1, 0);
	CHECK(t_debug_break(&e, "if i == 1") == 0 && t_debug_key(&e, KEY_F5) && t_debug_key(&e, KEY_F9) && nbp == 1);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	places("f.c", 4, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 2);
	/* B: line 4 has the longest condition; its answer fills all but two places of the run, then it gets another as long
	   and line 2 one, before line 2's answer: asked again, the run goes with the new ones, and as many places as fit */
	memset(longer, 'v', sizeof longer - 1), memcpy(longer, "if ", 3), longer[VIEW_TEXT + 2] = 0;
	core_goto(&e, 3, 0);
	CHECK(t_debug_break(&e, longer) == 0 && bp[0].cond);
	static uint64_t filling[(sizeof run.m.at - 2 * (sizeof(SessionBreak) + 2) - (VIEW_TEXT - 1)) / 9 - 2];
	for (size_t i = 0; i < sizeof filling / 8; i++) filling[i] = 0x1000 + i;
	CHECK(t_debug_key(&e, KEY_F5) && command() == SESSION_ASK && ((const Ask *)more())->tag == 0);
	event((SessionEvent){.asked = true, .tag = 0}, filling, sizeof filling);
	longer[3] = 'w';
	CHECK(t_debug_break(&e, longer) == 0);
	core_goto(&e, 1, 0);
	CHECK(t_debug_break(&e, longer) == 0 && command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = 1}, (uint64_t[]){0x1080, 0x10C0, 0x1100, 0x1140, 0x1180}, 40);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == 0);
	event((SessionEvent){.asked = true, .tag = 0}, filling, sizeof filling);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == 1);
	event((SessionEvent){.asked = true, .tag = 1}, (uint64_t[]){0x1080, 0x10C0, 0x1100, 0x1140, 0x1180}, 40);   /* none of them fit */
	size_t conds = 2 * (sizeof(SessionBreak) + 2) + 2 * (VIEW_TEXT - 1), room = (sizeof run.m.at - conds) / 9;
	const char *kept = (const char *)more() + 9 * room + sizeof(SessionBreak);   /* line 4's condition */
	CHECK(t_debug_key(&e, KEY_CTRL_C));   /* the fullest run leaves room for a halt behind it (DebugPlace.tla, Bounded) */
	CHECK(command() == SESSION_RUN && got.c.count == room && got_n == sizeof got.c + 9 * room + conds);
	CHECK(kept[0] == 'w' && strspn(kept + 1, "v") == VIEW_TEXT - 2 && !kept[VIEW_TEXT - 1] && !kept[VIEW_TEXT]);
	CHECK(command() == SESSION_HALT);
	core_goto(&e, 1, 0);
	CHECK(t_debug_break(&e, "if") == 0 && command() == (uint32_t)-1);   /* while it runs: Ctrl-C's halt out serves it too */
	stop(TARGET_TRAP, 0);   /* but it stopped by itself first: that stop is shown */
	frame(path, 4);
	CHECK(t_debug_break(&e, "if") == 0 && t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	/* the run's room (review of PR 243, second pass, R4, R15): line 4 with a condition of 255 bytes, sent whole, and an
	   answer with more places than fit: as many as fit go, and none of line 2's */
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	memset(longer, 'c', sizeof longer - 1), memcpy(longer, "if ", 3), longer[VIEW_TEXT + 2] = 0;
	CHECK(t_debug_break(&e, longer) == 0);
	static uint64_t spots[7300];   /* more places than a run holds */
	for (size_t i = 0; i < sizeof spots / 8; i++) spots[i] = 0x1000 + i;
	CHECK(t_debug_key(&e, KEY_F5) && command() == SESSION_ASK && ((const Ask *)more())->tag == 0);
	event((SessionEvent){.asked = true, .tag = 0}, spots, sizeof spots);
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = 1}, (uint64_t[]){0x1080, 0x10C0}, 16);
	size_t records = 2 * (sizeof(SessionBreak) + 2) + VIEW_TEXT - 1, fit = (sizeof run.m.at - records) / 9;
	const char *texts = (const char *)more() + 9 * fit + sizeof(SessionBreak);
	CHECK(command() == SESSION_RUN && got.c.count == fit && got_n == sizeof got.c + 9 * fit + records);
	CHECK(strspn(texts, "c") == VIEW_TEXT - 1 && !texts[VIEW_TEXT - 1]);
	/* R3, R1b: Run To Cursor's two places first, of no breakpoint, though line 4 has a condition, then line 4's answer
	   fills the rest of the run, and none of line 2's fit */
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	CHECK(t_debug_break(&e, "if n == 4") == 0);
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, KEY_C_F10));
	places("f.c", 3, 0xF80);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == 0);
	event((SessionEvent){.asked = true, .tag = 0}, spots, sizeof spots);
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = 1}, (uint64_t[]){0x1080, 0x10C0}, 16);
	records = 2 * (sizeof(SessionBreak) + 2) + 6, fit = (sizeof run.m.at - 2 * 9 - records) / 9;
	const unsigned char *nums = (const unsigned char *)more() + 8 * (fit + 2);
	CHECK(command() == SESSION_RUN && got.c.count == fit + 2 && got_n == sizeof got.c + 9 * (fit + 2) + records);
	CHECK(nums[0] == SESSION_NONE && nums[1] == SESSION_NONE && !nums[2] && !nums[fit + 1] && !strcmp((const char *)nums + fit + 2 + sizeof(SessionBreak), "n == 4"));
	stop(TARGET_TRAP, 0);
	frame(path, 3);
	core_goto(&e, 3, 0);
	CHECK(t_debug_break(&e, "if") == 0 && t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	/* R8: a condition set on a breakpoint there asks for a redraw (⊕ for ●) */
	redrawn();
	core_goto(&e, 3, 0);
	CHECK(t_debug_break(&e, "if x") == 0 && redrawn() && t_debug_break(&e, "if") == 0 && redrawn());
	CHECK(command() == SESSION_HALT && command() == (uint32_t)-1);   /* to put them in force: one, however many changes */

	/* 9: :Break log and :Break hits. A message while it runs is a line of Output (shown below), and it runs on: nothing
	   asked, the keys still wait */
	event((SessionEvent){.said = true}, "n is 3", 6);
	event((SessionEvent){.said = true}, "n is 4", 6);
	CHECK(state == BUSY && command() == (uint32_t)-1 && out && core_buf_shown(&e, out) && holds(&e, out, "n is 3\nn is 4\n", 1) && e.buf->path && !strcmp(e.buf->path, "f.c"));
	/* its height set by hand is not the windows' */
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, out)));
	core_resize(&e, 0, 4, 1);
	CHECK(panes[1].size == 4 && !panes[0].size && !core_win_goto(&e, 'p', 1));
	/* line 4's breakpoint taken away while it runs (line 2's moves into its place): the stop's hits still find theirs */
	core_goto(&e, 3, 0);
	CHECK(t_debug_key(&e, KEY_F9) && !t_debug_sign(e.buf, 3) && nbp == 1);
	event((SessionEvent){.stop = {.kind = TARGET_TRAP, .thread = 7}}, (uint32_t[]){2, 5}, 8);
	frame(path, 2);
	core_goto(&e, 1, 0);
	static const char *const wrong[] = {"hits x", "hits 0", "hits >=", "hits 5 6", "hits -1", "hits 99999999999", "hitsy 2", "logo"};
	for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) CHECK(t_debug_break(&e, wrong[i]) == -1 && strstr(e.msg, ":Break hits [= | >= | %] {count}") && bp[0].rule == 0);
	CHECK(t_debug_break(&e, "hits 4 ") == 0 && bp[0].rule == SESSION_EQUAL && bp[0].every == 4 && t_debug_break(&e, "hits % 2") == 0 && bp[0].rule == SESSION_MULTIPLE && bp[0].every == 2);
	CHECK(t_debug_break(&e, "hits = 7") == 0 && bp[0].rule == SESSION_EQUAL && bp[0].every == 7 && t_debug_break(&e, "hits") == 0 && bp[0].rule == 0);
	CHECK(t_debug_break(&e, "hits >=3") == 0 && bp[0].rule == SESSION_AT_LEAST && bp[0].every == 3);
	core_goto(&e, 2, 0);
	CHECK(t_debug_break(&e, "log v is {v}") == 0 && t_debug_sign(e.buf, 2) == 4);
	t_core_draw(&e, NULL, &g);
	CHECK(sign(&g, &e, 2)->len == 3 && !memcmp(grid_text(sign(&g, &e, 2)), "\xe2\x97\x86", 3) && sign(&g, &e, 2)->face == FACE_DEBUG_BREAKPOINT);
	core_goto(&e, 4, 0);
	CHECK(t_debug_break(&e, "hits % 2") == 0 && t_debug_sign(e.buf, 4) == 3 && t_debug_key(&e, KEY_F9) && !t_debug_sign(e.buf, 4));
	memset(longer, 'x', sizeof longer - 1), memcpy(longer, "log ", 4);
	CHECK(t_debug_break(&e, longer) == -1 && strstr(e.msg, "message is too long"));
	/* the run carries line 2's hits (5, not line 4's 2) and rule, line 3's message */
	CHECK(t_debug_key(&e, KEY_F5));
	places("f.c", 2, 0x1080), places("f.c", 3, 0x3000);
	static const char carried[] = "\0\0\1\1" "\5\0\0\0\2\0\0\0\3\0\0\0" "\0\0" "\0\0\0\0\0\0\0\0\0\0\0\0" "\0v is {v}\0";
	CHECK(command() == SESSION_RUN && got.c.count == 4 && got_n == sizeof got.c + 32 + sizeof carried - 1 && !memcmp((const char *)more() + 32, carried, sizeof carried - 1));
	stop(TARGET_TRAP, 0);
	frame(path, 3);
	/* line 2's hit count changed while the answers come: asked again, the run goes with the new one (review of PR 244, R13) */
	CHECK(t_debug_key(&e, KEY_F5));
	core_goto(&e, 1, 0);
	CHECK(t_debug_break(&e, "hits 9") == 0);
	places("f.c", 2, 0x1080), places("f.c", 3, 0x3000);
	places("f.c", 2, 0x1080), places("f.c", 3, 0x3000);
	static const char nine[] = "\0\0\1\1" "\5\0\0\0\1\0\0\0\x09\0\0\0" "\0\0" "\0\0\0\0\0\0\0\0\0\0\0\0" "\0v is {v}\0";
	CHECK(command() == SESSION_RUN && got.c.count == 4 && got_n == sizeof got.c + 32 + sizeof nine - 1 && !memcmp((const char *)more() + 32, nine, sizeof nine - 1));
	stop(TARGET_TRAP, 0);
	frame(path, 3);
	/* :Break alone: the breakpoints as the quickfix list, in the order set, with what :Break gave them and their hits */
	core_goto(&e, 0, 0), t_debug_key(&e, KEY_F9), core_goto(&e, 3, 0), t_debug_break(&e, "if x");
	core_goto(&e, 1, 0), t_debug_key(&e, KEY_F9), core_goto(&e, 1, 0), t_debug_break(&e, "hits 9");   /* line 2's set anew: last, though not last in bp[] */
	bp[nbp - 1].hits = 3;
	CHECK(t_debug_break(&e, "") == 0 && holds(&e, e.buf->nr, "f.c:3:1: log v is {v}\nf.c:1:1: breakpoint\nf.c:4:1: if x\nf.c:2:1: hits = 9, hit 3 times\n", 1));
	CHECK(!core_win_goto(&e, 'p', 1) && e.buf->path && !strcmp(e.buf->path, "f.c"));
	core_goto(&e, 0, 0), t_debug_key(&e, KEY_F9), core_goto(&e, 3, 0), t_debug_key(&e, KEY_F9);
	/* 64 breakpoints with the longest condition and message, and Run To Cursor's line in 4096 places: the breakpoints
	   go whole, and as many of the places as fit after them (review of PR 244, 1) */
	static char cond_long[VIEW_TEXT + 3], say_long[VIEW_TEXT + 4];
	memset(cond_long, 'c', VIEW_TEXT + 2), memcpy(cond_long, "if ", 3), memset(say_long, 'm', VIEW_TEXT + 3), memcpy(say_long, "log ", 4);
	CHECK(!core_edit_file(&e, "sub/g.c", 0));
	for (size_t l = 0; l < BREAKPOINTS - 2; l++) {
		core_goto(&e, l, 0);
		CHECK(t_debug_break(&e, cond_long) == 0 && t_debug_break(&e, say_long) == 0);
	}
	CHECK(nbp == BREAKPOINTS && !core_edit_file(&e, "f.c", 0));
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, KEY_C_F10) && command() == SESSION_ASK && ((const Ask *)more())->tag == CURSOR);
	event((SessionEvent){.asked = true, .tag = CURSOR}, spots, 8 * PLACES);
	for (int i = 0; i < BREAKPOINTS; i++) {
		CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == (uint32_t)i);
		event((SessionEvent){.asked = true, .tag = (uint32_t)i}, "", 0);
	}
	records = 2 * sizeof(SessionBreak) + 4 + 8 + (BREAKPOINTS - 2) * (sizeof(SessionBreak) + 2 * VIEW_TEXT), fit = (sizeof run.m.at - records) / 9;
	CHECK(command() == SESSION_RUN && got.c.count == fit && fit < PLACES && got_n == sizeof got.c + 9 * fit + records);
	stop(TARGET_TRAP, 0);
	frame(path, 3);
	CHECK(!core_edit_file(&e, "sub/g.c", 0));
	for (size_t l = 0; l < BREAKPOINTS - 2; l++) {
		core_goto(&e, l, 0);
		CHECK(t_debug_key(&e, KEY_F9));
	}
	CHECK(nbp == 2 && !core_edit_file(&e, "f.c", 0));
	/* 10: K at a stop: the value under the cursor in a float there (Visual Studio's DataTip): the name with what it is a
	   member of, or the Visual area; one ask out; its answer shown only where it was asked, while it stands still, at those
	   frames, and a run, Shift+F5 and a stop's frames close it (DebugLook.tla, TipNow) */
	static char a255[VIEW_TEXT];   /* line 3: a name of VIEW_TEXT - 1 bytes, then one of VIEW_TEXT */
	memset(a255, 'a', VIEW_TEXT - 1);
	FILE *hf = fopen("h.c", "w");
	CHECK(hf && fprintf(hf, "p->q.r[i + 1].s = a.b;\nx[2][k]->y zz ]].w (u).v\n%s %sb\n", a255, a255) > 0 && !fclose(hf) && !core_edit_file(&e, "h.c", 0));
	static const struct { size_t l, c; const char *x; } names[] = {{0, 14, "p->q.r[i + 1].s"}, {0, 5, "p->q.r"}, {0, 0, "p"}, {0, 1, NULL}, {0, 7, "i"},
		{0, 20, "a.b"}, {0, 18, "a"}, {0, 15, NULL}, {1, 9, "x[2][k]->y"}, {1, 10, NULL}, {1, 11, "zz"}, {1, 17, "w"}, {1, 23, "v"}, {1, 21, NULL}};
	for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
		core_goto(&e, names[i].l, names[i].c);
		CHECK(t_debug_key(&e, 'K') == !!names[i].x);
		if (!names[i].x) { CHECK(command() == (uint32_t)-1); continue; }
		tip_asked(names[i].x), tip_answer(names[i].x, "5");
		char want[64];
		snprintf(want, sizeof want, "%s = 5", names[i].x);
		CHECK(floats(&e, want));
	}
	core_goto(&e, 1, 0), keys_feed(&e, 'v', 0), keys_feed(&e, 'l', 0), keys_feed(&e, 'l', 0);
	CHECK(t_debug_key(&e, 'K'));
	tip_asked("x[2"), tip_answer("x[2", "?");
	CHECK(floats(&e, "x[2 = ?"));
	keys_feed(&e, KEY_ESC, 0);
	/* in Insert mode K is a letter; an answer without its row shows nothing */
	e.mode = MODE_INSERT;
	CHECK(!t_debug_key(&e, 'K') && command() == (uint32_t)-1);
	e.mode = MODE_NORMAL;
	core_float(&e, NULL, 0, 0, NULL), core_goto(&e, 0, 0);
	CHECK(t_debug_key(&e, 'K'));
	tip_asked("p");
	event((SessionEvent){.asked = true, .tag = TIP}, (uint64_t[]){0}, 8);
	CHECK(floats(&e, NULL));
	/* a name or a Visual area of VIEW_TEXT - 1 bytes is asked; of VIEW_TEXT, too long, as :Watch says (review of PR 264) */
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, 'K'));
	tip_asked(a255), tip_answer("a", "1");
	core_goto(&e, 2, VIEW_TEXT);
	CHECK(t_debug_key(&e, 'K') && strstr(e.msg, "too long") && command() == (uint32_t)-1);
	core_goto(&e, 2, 0), keys_feed(&e, 'v', 0), keys_feed(&e, 'e', 0);
	CHECK(t_debug_key(&e, 'K'));
	tip_asked(a255), tip_answer("a", "1");
	keys_feed(&e, 'l', 0), *e.msg = 0;
	CHECK(t_debug_key(&e, 'K') && strstr(e.msg, "too long") && command() == (uint32_t)-1);
	keys_feed(&e, KEY_ESC, 0);
	/* a K while one is out asks nothing; moved meanwhile, or a stop's frames in meanwhile, its answer shows nothing */
	core_float(&e, NULL, 0, 0, NULL), core_goto(&e, 0, 14);
	CHECK(t_debug_key(&e, 'K') && t_debug_key(&e, 'K'));
	tip_asked("p->q.r[i + 1].s");
	CHECK(command() == (uint32_t)-1);
	tip_answer("p->q.r[i + 1].s", "5");
	CHECK(floats(&e, "p->q.r[i + 1].s = 5"));
	core_goto(&e, 0, 5);
	CHECK(t_debug_key(&e, 'K'));
	core_goto(&e, 0, 14);
	tip_asked("p->q.r"), tip_answer("p->q.r", "5");
	CHECK(floats(&e, "p->q.r[i + 1].s = 5"));   /* the float as it was (core_float closes it at the next redraw) */
	core_goto(&e, 0, 7);
	CHECK(t_debug_key(&e, 'K'));
	core_goto(&e, 1, 7);
	tip_asked("i"), tip_answer("i", "5");
	CHECK(floats(&e, "p->q.r[i + 1].s = 5"));
	core_goto(&e, 0, 0);
	CHECK(t_debug_key(&e, 'K') && !core_edit_file(&e, "f.c", 0));
	core_goto(&e, 0, 0);
	tip_asked("p"), tip_answer("p", "5");
	CHECK(floats(&e, "p->q.r[i + 1].s = 5") && !core_edit_file(&e, "h.c", 0));
	core_float(&e, NULL, 0, 0, NULL), core_goto(&e, 0, 0);
	CHECK(t_debug_key(&e, 'K'));
	tip_asked("p");
	event((SessionEvent){.asked = true, .tag = STACK}, &(AskFrame){.addr = 0x1000, .line = 1, .file = "h.c"}, sizeof(AskFrame));
	rows(0, LOCALS, (uint32_t)-1, NULL, NULL, 0, 0), rows(0, WATCH, (uint32_t)-1, NULL, NULL, 0, 0);
	CHECK(e.win->line == 0 && e.win->col == 0 && !strcmp(e.buf->path, "h.c"));
	tip_answer("p", "5");
	CHECK(floats(&e, NULL));
	/* a stop's frames close it */
	CHECK(t_debug_key(&e, 'K'));
	tip_asked("p"), tip_answer("p", "5");
	CHECK(floats(&e, "p = 5"));
	event((SessionEvent){.asked = true, .tag = STACK}, &(AskFrame){.addr = 0x1000, .line = 1, .file = "h.c"}, sizeof(AskFrame));
	rows(0, LOCALS, (uint32_t)-1, NULL, NULL, 0, 0), rows(0, WATCH, (uint32_t)-1, NULL, NULL, 0, 0);
	CHECK(floats(&e, NULL));
	/* a run closes it, and an answer that comes while it runs shows nothing */
	CHECK(t_debug_key(&e, 'K'));
	tip_asked("p"), tip_answer("p", "5");
	CHECK(floats(&e, "p = 5") && t_debug_key(&e, 'K') && t_debug_key(&e, KEY_F10) && floats(&e, NULL));
	tip_asked("p"), tip_answer("p", "5");
	CHECK(floats(&e, NULL) && !t_debug_key(&e, 'K'));   /* K while it runs: the language server's */
	places("f.c", 2, 0x1080), places("f.c", 3, 0x3000);
	CHECK(command() == SESSION_RUN && command() == (uint32_t)-1);
	stop(TARGET_STEP, 0);
	frame(path, 3);
	/* nor in a buffer without a file (the windows', Output) */
	CHECK(!core_edit_file(&e, "h.c", 0));
	char *file = e.buf->path;
	e.buf->path = NULL;
	CHECK(!t_debug_key(&e, 'K') && command() == (uint32_t)-1);
	e.buf->path = file;
	CHECK(!core_edit_file(&e, "f.c", 0));
	/* a message's breakpoint taken away and its rule too; line 4's again first, so the order is as before */
	core_goto(&e, 2, 0);
	CHECK(t_debug_break(&e, "log") == 0 && bp[1].id && !bp[1].say && t_debug_break(&e, "log again") == 0 && t_debug_key(&e, KEY_F9) && nbp == 1);   /* F9 takes its message too */
	core_goto(&e, 1, 0);
	CHECK(t_debug_break(&e, "hits") == 0 && t_debug_key(&e, KEY_F9) && nbp == 0);
	CHECK(t_debug_break(&e, "") == 0 && strstr(e.msg, "no breakpoints"));
	core_goto(&e, 3, 0), t_debug_key(&e, KEY_F9), core_goto(&e, 1, 0), t_debug_key(&e, KEY_F9);
	CHECK(t_debug_key(&e, KEY_F5));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);

	/* 4 */
	stop(TARGET_EXIT, 3);
	CHECK(strstr(e.msg, "ended with code 3"));
	int fd = wakefd;
	redrawn();
	gone();
	CHECK(redrawn() && fcntl(fd, F_GETFD) == -1);   /* the wake closed */
	CHECK(t_debug_sign(e.buf, 1) == 1 && !t_debug_sign(e.buf, 4) && !t_debug_key(&e, KEY_F10));
	bp[1].hits = 9;
	SEEN(t_debug_start(&e, "nothing.exe") == 0 && command() == SESSION_OPEN && !bp[1].hits && holds(&e, out, "\n", 1));   /* a session counts from 0, its Output empty */
	stop(TARGET_EXIT, 0);
	CHECK(strstr(e.msg, "does not start"));
	int had = pane;   /* as before a session's first stop: no windows, and the end still redraws */
	pane = 0, redrawn();
	gone();
	CHECK(redrawn());
	pane = had;
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	core_float(&e, "hover", 5, 0, NULL);
	CHECK(t_debug_key(&e, KEY_S_F5) && strstr(e.msg, "ended") && floats(&e, NULL));   /* what K showed goes (part 10) */
	CHECK(command() == SESSION_QUIT && t_debug_key(&e, KEY_F10) && command() == (uint32_t)-1);   /* ending: the keys send nothing */
	stop(TARGET_TRAP, 0);   /* a stop sent before the quit was taken does not count: nothing asked, the keys still dead */
	CHECK(state == ENDING && command() == (uint32_t)-1 && t_debug_key(&e, KEY_F10) && command() == (uint32_t)-1);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(state == NONE && wakefd == -1);
	CHECK(t_debug_sign(e.buf, 1) == 1 && t_debug_sign(e.buf, 3) == 1);

	/* 6: a stop in inner(), which main() called; Locals has p, a record (closed), and n */
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	stop(TARGET_TRAP, 0);
	AskFrame two[2] = {{.addr = 0x1000, .line = 4, .name = "inner", .module = "prog.exe"}, {.addr = 0x2000, .line = 2, .name = "main", .module = "prog.exe"}};
	memcpy(two[0].file, path, strlen(path) + 1), memcpy(two[1].file, path, strlen(path) + 1);
	stack(two, 2);
	AskRow p = {.row = {.child = 11, .text = "p"}, .parts = 2, .value = "{1, 2}", .type = "Pair"}, n = {.row = {.child = 12, .text = "n"}, .value = "3", .type = "int"},
	       pa = {.row = {.parent = 99, .child = 0, .depth = 1, .label = 3, .text = "(p).a"}, .value = "1", .type = "int"},
	       pb = {.row = {.child = 13, .text = "p.b"}, .value = "'b' (98)", .type = "char"};
	rows(0, LOCALS, (uint32_t)-1, NULL, (AskRow[]){p, n}, 2, 2), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(e.buf->nr != pane && e.win->line == 3 && core_buf_shown(&e, pane) && redrawn());   /* below the code, the cursor staying */
	CHECK(shows(&e, "Call Stack\n\xe2\x86\x92 prog.exe!inner() Line 4\n  prog.exe!main() Line 2\nLocals\n"
	                "\xe2\x96\xb8 p  {1, 2}  Pair\n  n  3       int\nWatch 1\n", 1));
	/* Enter on p opens it (its key sent), and again closes it; outside the windows Enter stays Vim's */
	CHECK(!t_debug_key(&e, KEY_ENTER));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)) && e.buf->nr == pane);
	CHECK(t_debug_key(&e, KEY_C_F10) && t_debug_key(&e, KEY_CS_F10) && command() == (uint32_t)-1);   /* a buffer without a file: nothing asked */
	core_goto(&e, table[0].line, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && table[0].open.count == 1 && table[0].open.open[0].parent == 0 && table[0].open.open[0].child == 11);
	rows(0, LOCALS, 1, NULL, (AskRow[]){p, pa, n}, 3, 3), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(shows(&e, "Locals\n\xe2\x96\xbe p    {1, 2}  Pair\n    a  1       int\n  n    3       int\nWatch 1\n", 0));
	core_goto(&e, table[0].line + 1, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && command() == (uint32_t)-1);   /* a row with nothing below it opens into nothing: no ask */
	core_goto(&e, table[0].line, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && table[0].open.count == 0);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(shows(&e, "  n  3       int\n  ... 68 more\nWatch 1\n", 0) && table[1].line == table[0].line + 4);
	/* Enter twice before the answers: one look out at a time, the second after them, with p closed again */
	CHECK(t_debug_key(&e, KEY_ENTER) && t_debug_key(&e, KEY_ENTER) && looking == 2 && again && table[0].open.count == 0);
	rows(0, LOCALS, 1, NULL, (AskRow[]){p, pa, n}, 3, 3), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(looking == 2 && !again);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 2), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(!looking && command() == (uint32_t)-1 && table[1].line == table[0].line + 3);
	/* K on main's line at inner's frame, then Enter on main's frame before its answer: the cursor is back where K was,
	   but the answer, inner's, shows nothing (review of PR 264, B4) */
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && e.buf->nr != pane);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 2), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, 'K'));
	tip_asked("B");
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && e.win->line == 1 && e.win->col == 0);
	tip_answer("B", "2");
	CHECK(floats(&e, NULL));
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_ENTER));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 2), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	/* Enter on main's frame: the code in the window it came from, at main's line, its arrow there; main's tables asked */
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && e.buf->nr != pane && core_buf_shown(&e, pane) && e.buf->path && !strcmp(e.buf->path, "f.c") && e.win->line == 1 && t_debug_sign(e.buf, 1) == 2 && t_debug_sign(e.buf, 3) == 1);
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(shows(&e, "  prog.exe!inner() Line 4\n\xe2\x86\x92 prog.exe!main() Line 2\n", 0));
	CHECK(t_debug_key(&e, 'K'));   /* K at the frame looked at (part 10) */
	tip_asked("B"), tip_answer("B", "2");
	CHECK(floats(&e, "B = 2"));
	core_float(&e, NULL, 0, 0, NULL);
	/* :Watch: an expression too long, then p.b (at the frame looked at) */
	char along[VIEW_TEXT + 1];
	memset(along, 'x', VIEW_TEXT), along[VIEW_TEXT] = 0;
	CHECK(t_debug_watch(&e, along) == -1 && strstr(e.msg, "too long") && command() == (uint32_t)-1);
	SEEN(t_debug_watch(&e, "p.b") == 0 && nwatch == 1);
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 0, "p.b", &pb, 1, 1);
	CHECK(shows(&e, "Watch 1\n  p.b  'b' (98)  char\n", 0));
	/* Delete on Locals' row takes nothing away; on the watch it takes it away */
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, table[0].line, 0);
	CHECK(t_debug_key(&e, KEY_DEL) && nwatch == 1 && command() == (uint32_t)-1);
	core_goto(&e, table[1].line, 0);
	CHECK(t_debug_key(&e, KEY_DEL) && nwatch == 0);
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 0, NULL, NULL, 0, 0);
	CHECK(table[1].n == 0 && shows(&e, "  n  3  int\nWatch 1\n", 0));   /* the columns as wide as their widest rows */
	/* F10 from the windows: the step is the stopped thread's; a table's answer that comes after it shows nothing */
	CHECK(t_debug_key(&e, KEY_F10));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OVER_LINE, 4, 0x1000);
	event((SessionEvent){.asked = true, .tag = LOCALS}, (uint64_t[]){0}, 8);
	CHECK(table[0].n == 1 && t_debug_key(&e, KEY_ENTER) == 0);   /* while it runs, Enter is Vim's */
	stop(TARGET_STEP, 0);
	stack(two, 2);   /* a stop looks at the innermost frame again */
	CHECK(e.buf->nr != pane && e.win->line == 3 && cur == 0);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	/* the windows' buffer is read-only and has no numbers; Enter in Visual or insert mode there is Vim's */
	const Buf *wb = core_buf_find(&e, pane);
	CHECK(wb->nonumber && wb->nomodifiable);
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, table[0].line, 0);
	keys_feed(&e, 'V', 0);
	CHECK(e.ks.visual && !t_debug_key(&e, KEY_ENTER));
	keys_feed(&e, KEY_ESC, 0);
	e.mode = MODE_INSERT;
	CHECK(!t_debug_key(&e, KEY_ENTER));
	e.mode = MODE_NORMAL;
	CHECK(!e.ks.visual && t_debug_key(&e, KEY_ENTER) && t_debug_key(&e, KEY_ENTER) && table[0].open.count == 0);   /* opened and closed again */
	rows(0, LOCALS, 1, NULL, (AskRow[]){p, pa, n}, 3, 70), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 0, NULL, NULL, 0, 0);
	/* VIEW_OPEN rows open: one more opens nothing and asks nothing */
	for (uint32_t i = 0; i < VIEW_OPEN; i++) table[0].open.open[i].parent = 1000 + i, table[0].open.open[i].child = 0;
	table[0].open.count = VIEW_OPEN;
	CHECK(t_debug_key(&e, KEY_ENTER) && table[0].open.count == VIEW_OPEN && command() == (uint32_t)-1);
	table[0].open.count = 0;
	/* watches p and (p).a, p opened: Delete on its part (p).a is not Delete on the watch (p).a; on that watch's own row it is */
	AskRow wp = {.row = {.child = 21, .text = "p"}, .parts = 2, .value = "{1, 2}", .type = "Pair"},
	       wpa = {.row = {.parent = 98, .child = 0, .depth = 1, .label = 3, .text = "(p).a"}, .value = "1", .type = "int"},
	       wa = {.row = {.child = 22, .text = "(p).a"}, .value = "1", .type = "int"};
	CHECK(!t_debug_watch(&e, "p"));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 0, "p", &wp, 1, 1);
	CHECK(!t_debug_watch(&e, "(p).a") && nwatch == 2);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 0, "p", (AskRow[]){wp, wa}, 2, 2);
	core_goto(&e, table[1].line, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && table[1].open.count == 1);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, "p", (AskRow[]){wp, wpa, wa}, 3, 3);
	CHECK(shows(&e, "Watch 1\n\xe2\x96\xbe p      {1, 2}  Pair\n    a    1       int\n  (p).a  1       int\n", 0));
	core_goto(&e, table[1].line + 1, 0);
	CHECK(t_debug_key(&e, KEY_DEL) && nwatch == 2 && command() == (uint32_t)-1);
	core_goto(&e, table[1].line + 2, 0);
	CHECK(t_debug_key(&e, KEY_DEL) && nwatch == 1 && !strcmp(watches[0], "p"));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, "p", (AskRow[]){wp, wpa}, 2, 2);
	core_goto(&e, table[1].line, 0);
	CHECK(t_debug_key(&e, KEY_DEL) && nwatch == 0);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0);
	CHECK(shows(&e, "  ... 68 more\nWatch 1\n", 0));
	/* 11: :Memory {expression}: Memory 1 below the tables, asked after them at each look, at the frame looked at: its 256
	   bytes as Visual Studio's Memory window shows them, 16 a row with their address and as text (. for what is no
	   printable ASCII), ?? where they cannot be read; no value; :Memory alone takes it away; an expression too long */
	CHECK(t_debug_memory(&e, along) == -1 && strstr(e.msg, "too long") && command() == (uint32_t)-1);
	CHECK(!t_debug_memory(&e, "&p"));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x401000, MEMORY_BYTES, 1);
	CHECK(command() == (uint32_t)-1);
	CHECK(shows(&e, "Watch 1\nMemory 1  &p\n0x0000000000401000  3c 3d 3e 3f 40 41 42 43 44 45 46 47 48 49 4a 4b  <=>?@ABCDEFGHIJK\n", 0));
	CHECK(shows(&e, "\n0x0000000000401040  7c 7d 7e 7f 80 81 82 83 84 85 86 87 88 89 8a 8b  |}~.............\n", 0));
	CHECK(shows(&e, "\n0x00000000004010e0  1c 1d 1e 1f 20 21 22 23 24 25 26 27 28 29 2a 2b  .... !\"#$%&'()*+\n", 0));
	CHECK(shows(&e, "\n0x00000000004010f0  2c 2d 2e 2f 30 31 32 33 34 35 36 37 38 39 3a 3b  ,-./0123456789:;\n", 0) && !shows(&e, "0x0000000000401100", 0));
	/* two keys: the look noted meanwhile waits for all three answers (DebugLook.tla, OneLook) */
	core_goto(&e, table[0].line, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && t_debug_key(&e, KEY_ENTER) && again);
	rows(0, LOCALS, (uint32_t)-1, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == MEMORY && command() == (uint32_t)-1);
	event((SessionEvent){.asked = true, .tag = MEMORY}, "", 0);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x401000, MEMORY_BYTES, 1);
	core_goto(&e, 2, 0);   /* Enter on main's frame: Memory 1 asked at it */
	CHECK(t_debug_key(&e, KEY_ENTER));
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 1, NULL, NULL, 0, 0), memory(1, "&p", 0, 0, 0);
	CHECK(shows(&e, "Watch 1\nMemory 1  &p\n  no value\n", 0) && !shows(&e, "0x0", 0));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_ENTER));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1);
	CHECK(shows(&e, "Memory 1  &p\n0x0000000000402000  3c 3d 3e 3f 40 41 42 43 44 45 46 47 48 49 4a 4b  <=>?@ABCDEFGHIJK\n0x0000000000402010  4c 4d 4e 4f ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ??  LMNO????????????\n", 0));
	CHECK(shows(&e, "\n0x00000000004020f0  ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ??  ????????????????\n", 0));
	/* 12: :Disassembly: the code around the frame looked at, asked after Memory 1 at each look by the frame's address:
	   the instructions before it start at the first byte whose instructions run into it exactly (here not the first
	   of them: a 10-byte mov from byte 120 runs past it), the frame's with the arrow; a relative call by its target.
	   At most 8 before and 16 from it; an answer without the bytes before, or for another place: no code. Again:
	   it goes; :Disassembly x is no command */
	static unsigned char c[MEMORY_BYTES];
	memset(c, 0x90, sizeof c);
	memcpy(c + 120, "\x48\xb8", 2);
	memcpy(c + CODE_BEFORE, "\x55\x48\x89\xe5\xe8\x10\x00\x00\x00\xc3", 10);
	CHECK(!t_debug_disassembly(&e));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1), code_of(0, 0x1000, 0, c, CODE_BEFORE + 10);
	CHECK(command() == (uint32_t)-1);
	CHECK(shows(&e, "\nDisassembly\n  0000000000000FF9  mov eax, 90909090h\n  0000000000000FFE  nop\n  0000000000000FFF  nop\n"
	                "\xe2\x86\x92 0000000000001000  push rbp\n  0000000000001001  mov rbp, rsp\n  0000000000001004  call 0000000000001019h\n"
	                "  0000000000001009  ret\n", 0) && !shows(&e, "000100A", 0));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));   /* :Disassembly left the cursor in the code */
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && !again);   /* the same frame again: all four asked anew; nops everywhere */
	memset(c, 0x90, sizeof c);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1), code_of(0, 0x1000, 0, c, MEMORY_BYTES);
	CHECK(shows(&e, "\nDisassembly\n  0000000000000FF8  nop\n", 0) && !shows(&e, "0FF7", 0) && shows(&e, "\xe2\x86\x92 0000000000001000  nop\n", 0));
	CHECK(shows(&e, "  000000000000100F  nop\n", 0) && !shows(&e, "0001010", 0));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));   /* two keys: the look noted meanwhile waits for all four answers */
	core_goto(&e, table[0].line, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && t_debug_key(&e, KEY_ENTER) && again);
	rows(0, LOCALS, (uint32_t)-1, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1);
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->tag == CODE && command() == (uint32_t)-1);
	event((SessionEvent){.asked = true, .tag = CODE}, "", 0);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1), code_of(0, 0x1000, 0, c, MEMORY_BYTES);
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));   /* Enter went to the frame's code */
	/* no start before it runs into it exactly (a call from byte 127 runs past it): none before it, 16 from it; a size
	   is written (dword ptr) */
	static unsigned char c2[MEMORY_BYTES];
	memset(c2, 0x90, sizeof c2), c2[CODE_BEFORE - 1] = 0xe8, memcpy(c2 + CODE_BEFORE, "\x8b\x03", 2);
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_ENTER));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1), code_of(0, 0x1000, 0, c2, MEMORY_BYTES);
	CHECK(shows(&e, "\nDisassembly\n\xe2\x86\x92 0000000000001000  mov eax, dword ptr [rbx]\n  0000000000001002  nop\n", 0));
	CHECK(shows(&e, "  0000000000001010  nop\n", 0) && !shows(&e, "0001011", 0));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, 2, 0);   /* main's frame: asked at its address; fewer bytes than those before it */
	CHECK(t_debug_key(&e, KEY_ENTER));
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 1, NULL, NULL, 0, 0), memory(1, "&p", 0, 0, 0), code_of(1, 0x2000, 0, c, CODE_BEFORE);
	CHECK(shows(&e, "\nDisassembly\n  no code\n", 0));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, 2, 0);
	CHECK(t_debug_key(&e, KEY_ENTER));   /* an answer for another place */
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 1, NULL, NULL, 0, 0), memory(1, "&p", 0, 0, 0), code_of(1, 0x2000, 1, c, MEMORY_BYTES);
	CHECK(shows(&e, "\nDisassembly\n  no code\n", 0));
	CHECK(!t_debug_disassembly(&e));
	rows(1, LOCALS, 0, NULL, (AskRow[]){n}, 1, 1), rows(1, WATCH, 1, NULL, NULL, 0, 0), memory(1, "&p", 0, 0, 0);
	CHECK(command() == (uint32_t)-1 && !shows(&e, "Disassembly", 0));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, 1, 0);   /* back at the frame part 11 left */
	CHECK(t_debug_key(&e, KEY_ENTER));
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1);
	/* a stop with no frame empties both tables, the count of rows past them too */
	CHECK(t_debug_key(&e, KEY_F10));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OVER_LINE, 4, 0x1000);
	/* while it runs: Memory 1's answer shows nothing, and :Memory anew shows no value, not the last bytes */
	static union { uint64_t align[1 + MEMORY_BYTES / 8]; unsigned char b[8 + MEMORY_BYTES]; } running = {.align = {0x403000}};
	event((SessionEvent){.asked = true, .tag = MEMORY}, running.b, sizeof running.b);
	CHECK(!shows(&e, "0x0000000000403000", 0) && shows(&e, "0x0000000000402000", 0));
	CHECK(!t_debug_memory(&e, "&q") && command() == (uint32_t)-1 && shows(&e, "Memory 1  &q\n  no value\n", 0));
	CHECK(!t_debug_memory(&e, "&p") && command() == (uint32_t)-1);
	stop(TARGET_STEP, 0);
	stack(two, 2);
	rows(0, LOCALS, 0, NULL, (AskRow[]){p, n}, 2, 70), rows(0, WATCH, 1, NULL, NULL, 0, 0), memory(0, "&p", 0x402000, 20, 1);
	CHECK(shows(&e, "0x0000000000402000", 0));
	CHECK(t_debug_key(&e, KEY_F10));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OVER_LINE, 4, 0x1000);
	stop(TARGET_STEP, 0);
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = STACK}, "", 0);
	CHECK(shows(&e, "Call Stack\nLocals\nWatch 1\nMemory 1  &p\n  no value\n", 1));   /* and Memory 1 (part 11) */
	CHECK(!t_debug_disassembly(&e) && command() == (uint32_t)-1 && shows(&e, "Call Stack\nLocals\nWatch 1\nMemory 1  &p\n  no value\n", 1));   /* no frame, no Disassembly */
	CHECK(!t_debug_disassembly(&e));
	CHECK(!t_debug_memory(&e, "") && command() == (uint32_t)-1 && shows(&e, "Call Stack\nLocals\nWatch 1\n", 1));   /* :Memory alone: it goes */
	/* a stop with more frames and rows than an answer may have: ASK_MOST of each taken. A frame outside the program
	   without a name or a line, one with a name and no line, each module without its directory; a row opens by what the
	   engine counts below it, not by its value or type; the Name and Value columns at most 40 and 60 wide */
	CHECK(t_debug_key(&e, KEY_F10));
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_STEP_OVER_LINE, 4, 0x1000);
	stop(TARGET_STEP, 0);
	static AskFrame many[ASK_MOST + 6];
	for (int i = 0; i < ASK_MOST + 6; i++) many[i] = two[1];
	many[0] = two[0];
	many[1] = (AskFrame){.addr = 0x3000, .module = "C:\\Windows\\kernel32.dll"};
	many[2] = (AskFrame){.addr = 0x4000, .name = "f", .module = "/lib/x.so"};
	stack(many, ASK_MOST + 6);
	CHECK(nframes == ASK_MOST);
	static AskRow lots[ASK_MOST + 2];
	for (int i = 0; i < ASK_MOST + 2; i++) lots[i] = n;
	lots[0] = (AskRow){.row = {.child = 31, .text = "word"}, .parts = 8, .value = "0x7000 \"hi\"", .type = "char [8]"};
	lots[1] = (AskRow){.row = {.child = 32, .text = "any"}, .value = "0x0", .type = "void *"};
	lots[2] = (AskRow){.row = {.child = 33, .text = "none"}, .value = "{}", .type = "Empty"};
	lots[3] = (AskRow){.row = {.child = 34}, .value = {0}, .type = "char"};
	memset(lots[3].row.text, 'x', 50), memset(lots[3].value, 'y', 70);
	rows(0, LOCALS, 0, NULL, lots, ASK_MOST + 2, 70), rows(0, WATCH, -1, NULL, NULL, 0, 0);
	CHECK(table[0].n == ASK_MOST && shows(&e, "Call Stack\n\xe2\x86\x92 prog.exe!inner() Line 4\n  kernel32.dll!0x3000\n  x.so!f()\n  prog.exe!main() Line 2\n", 0));
	char want[1024];
	snprintf(want, sizeof want, "\xe2\x96\xb8 %-40s  %-60s  char [8]\n  %-40s  %-60s  void *\n  %-40s  %-60s  Empty\n  %s  %s  char\n  %-40s  %-60s  int\n",
	         "word", lots[0].value, "any", "0x0", "none", "{}", lots[3].row.text, lots[3].value, "n", "3");
	CHECK(shows(&e, want, 0) && shows(&e, "  ... 6 more\nWatch 1\n", 0));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)));
	core_goto(&e, table[0].line + 1, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && command() == (uint32_t)-1);   /* nothing below void * */
	core_goto(&e, table[0].line + 2, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && command() == (uint32_t)-1);
	core_goto(&e, table[0].line, 0);
	CHECK(t_debug_key(&e, KEY_ENTER) && table[0].open.count == 1);   /* a char [8] opens into its 8 */
	rows(0, LOCALS, 1, NULL, lots, ASK_MOST, 78), rows(0, WATCH, -1, NULL, NULL, 0, 0);
	/* the end empties them, the count of rows past them too; :Watch alone shows them again after :q */
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(state == NONE && shows(&e, "Call Stack\nLocals\nWatch 1\n", 1));
	CHECK(!core_win_goto(&e, 'w', core_buf_shown(&e, pane)) && !core_close(&e, 1) && !core_buf_shown(&e, pane));
	CHECK(t_debug_watch(&e, "") == 0 && core_buf_shown(&e, pane) && e.buf->nr != pane && command() == (uint32_t)-1);
	/* 32 watches are the most */
	for (int i = 0; i < WATCHES; i++) CHECK(!t_debug_watch(&e, "w"));
	CHECK(t_debug_watch(&e, "w") == -1 && strstr(e.msg, "32 watches") && nwatch == WATCHES);
	while (nwatch) free(watches[--nwatch]);
	table[0].open.count = table[1].open.count = 0;

	/* 5: a second buffer has none of f.c's signs; its breakpoints go by its path from here, one outside by its whole path */
	Buf *f = e.buf;
	CHECK(!core_edit_file(&e, "sub/g.c", 0) && !t_debug_signs(e.buf) && !t_debug_sign(e.buf, 1) && !t_debug_sign(e.buf, 3));
	redrawn();
	core_goto(&e, 9, 0);
	CHECK(t_debug_key(&e, KEY_F9) && redrawn() && t_debug_sign(e.buf, 9) == 1 && !t_debug_sign(f, 9));
	char outside[] = "/tmp/debug_frontXXXXXX", o[300];
	CHECK(mkdtemp(outside));
	snprintf(o, sizeof o, "%s/h.c", outside);
	FILE *h = fopen(o, "w");
	CHECK(h && fputs("one\ntwo\n", h) >= 0 && !fclose(h));
	CHECK(!core_edit_file(&e, o, 0));
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_F9));
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080), places("sub/g.c", 10, 0x1100), places(o, 2, 0x1180);
	ran(ENGINE_RUN, 8, 0x1000);
	stop(TARGET_TRAP, 0);
	frame(path, 4);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT && t_debug_key(&e, KEY_F10) && command() == (uint32_t)-1);   /* stopped, then ending: F10 sends nothing */
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(state == NONE);
	/* no file: no breakpoint; then 64 are the most */
	CHECK(!core_edit_file(&e, "", 0) && t_debug_key(&e, KEY_F9) && strstr(e.msg, "needs a file") && !t_debug_sign(e.buf, 0));
	CHECK(!core_edit_file(&e, "sub/g.c", 0));
	for (size_t l = 10; l < 70 && nbp < BREAKPOINTS; l++) {
		core_goto(&e, l, 0);
		CHECK(t_debug_key(&e, KEY_F9));
	}
	CHECK(nbp == BREAKPOINTS);
	core_goto(&e, 0, 0);
	CHECK(t_debug_key(&e, KEY_F9) && strstr(e.msg, "64 breakpoints") && nbp == BREAKPOINTS && !t_debug_sign(e.buf, 0));
	/* Ctrl+Shift+F9: none left, a condition's and a message's strings with them; again: there are none */
	core_goto(&e, 10, 0);
	CHECK(!t_debug_break(&e, "if x") && !t_debug_break(&e, "log y") && t_debug_sign(e.buf, 10) == 4);
	redrawn();
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && strstr(e.msg, "all breakpoints deleted") && redrawn() && !t_debug_sign(e.buf, 10) && !t_debug_sign(e.buf, 69));
	CHECK(t_debug_key(&e, KEY_CS_F9) && strstr(e.msg, "no breakpoints"));
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 1 && t_debug_sign(e.buf, 10) == 1);   /* over the first place: what was left there would leak */

	/* 13 (Davy, 2026-12-23): breakpoints follow their statement, as Visual Studio's: a line put above moves one down, one
	   taken away moves it up, undo and redo move it back; a join brings it along; its own line deleted leaves it on the
	   line in its place (Neovim's extmarks, nvim-dap's signs), and of two that meet there one is left; one in another
	   file first, which the core skips */
	CHECK(!core_edit_file(&e, "f.c", 0));
	core_goto(&e, 0, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 2 && !core_edit_file(&e, "sub/g.c", 0) && e.win->line == 10);
	typed(&e, "ggOx\x1b");
	CHECK(t_debug_sign(e.buf, 11) == 1 && !t_debug_sign(e.buf, 10));
	typed(&e, "ggdd");
	CHECK(t_debug_sign(e.buf, 10) == 1 && !t_debug_sign(e.buf, 11));
	typed(&e, "u");
	CHECK(t_debug_sign(e.buf, 11) == 1 && !t_debug_sign(e.buf, 10));
	typed(&e, "\x12");
	CHECK(t_debug_sign(e.buf, 10) == 1);
	core_goto(&e, 9, 0), typed(&e, "J");
	CHECK(t_debug_sign(e.buf, 9) == 1 && !t_debug_sign(e.buf, 10));
	typed(&e, "u");   /* the join undone: it stays on the first of the two lines (Neovim's extmark goes back down) */
	CHECK(t_debug_sign(e.buf, 9) == 1 && core_line_len(&e, 10) == 2);
	core_goto(&e, 8, 0), typed(&e, "0vjjd");   /* a charwise delete over it: it comes to the line the rest joins (op_delete) */
	CHECK(t_debug_sign(e.buf, 8) == 1 && !t_debug_sign(e.buf, 9));
	core_goto(&e, 9, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 3);
	core_goto(&e, 8, 0), typed(&e, "ddggOx\x1b");   /* both on line 8, then both move down */
	CHECK(nbp == 3 && t_debug_sign(e.buf, 9) == 1 && !t_debug_sign(e.buf, 8) && !t_debug_sign(e.buf, 10));
	core_goto(&e, 9, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 1 && !t_debug_sign(e.buf, 9));
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	/* while it runs (Davy, 2026-12-23): Ctrl-C halts it where it is, once a run; F9 puts a breakpoint in force at once: a
	   halt, then on with the breakpoints as they are, the halt not shown; at a stop the arrow follows the text too */
	char gpath[300];
	snprintf(gpath, sizeof gpath, "%s/sub/g.c", dir);
	core_goto(&e, 4, 0);
	CHECK(t_debug_key(&e, KEY_CTRL_C) == 0 && t_debug_key(&e, KEY_F9));   /* no session: Ctrl-C is not the debugger's */
	core_marks = NULL;   /* so that the stop's arrow hands them to the core (stood) */
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	CHECK(t_debug_key(&e, KEY_CTRL_C) && command() == (uint32_t)-1);   /* nothing runs yet: wanted, it waits for the run */
	stop(TARGET_MODULE, 0);
	places("sub/g.c", 5, 0x1000);
	CHECK(state == STOPPED);   /* it stands still: no run, the stack asked (frame) */
	frame(gpath, 5);
	CHECK(strstr(e.msg, "halted") && t_debug_sign(e.buf, 4) == 2);
	typed(&e, "ggOx\x1b");
	CHECK(t_debug_sign(e.buf, 5) == 2 && !t_debug_sign(e.buf, 4));
	typed(&e, "u");
	CHECK(t_debug_key(&e, KEY_F5));
	places("sub/g.c", 5, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	CHECK(t_debug_key(&e, KEY_CTRL_C) && command() == SESSION_HALT && t_debug_key(&e, KEY_CTRL_C) && command() == (uint32_t)-1);
	core_goto(&e, 6, 0);
	CHECK(t_debug_key(&e, KEY_F9) && command() == (uint32_t)-1);   /* the halt out serves it too; Ctrl-C's wins: shown */
	stop(TARGET_HALT, 0);
	frame(gpath, 5);
	CHECK(state == STOPPED && strstr(e.msg, "halted"));
	CHECK(t_debug_key(&e, KEY_F5));
	places("sub/g.c", 5, 0x1000), places("sub/g.c", 7, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	core_goto(&e, 7, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && command() == SESSION_HALT && t_debug_key(&e, KEY_F9) && t_debug_key(&e, KEY_F9) && command() == (uint32_t)-1);
	stop(TARGET_HALT, 0);
	places("sub/g.c", 5, 0x1000), places("sub/g.c", 7, 0x1080), places("sub/g.c", 8, 0x1100);
	ran(ENGINE_RUN, 6, 0x1000);
	CHECK(state == BUSY && !e.msg[0]);
	stop(TARGET_TRAP, 0);   /* the halt for F9 met a stop of its own: that one is shown */
	frame(gpath, 8);
	CHECK(state == STOPPED && strstr(e.msg, "breakpoint") && t_debug_sign(e.buf, 7) == 2);
	typed(&e, "ggOx\x1b");
	CHECK(t_debug_sign(e.buf, 8) == 2 && t_debug_sign(e.buf, 5) == 1 && t_debug_sign(e.buf, 7) == 1);
	CHECK(t_debug_key(&e, KEY_CTRL_C) == 0);   /* stopped: Ctrl-C is not the debugger's */
	/* two meet while it runs: both stay, as the program's lines for them differ (DebugLine.tla, Armed), :Break alone
	   too, till the next start; the places asked are the program's lines, which the line put above did not move */
	CHECK(t_debug_key(&e, KEY_F5));
	places("sub/g.c", 5, 0x1000);
	core_goto(&e, 5, 0), typed(&e, "2dd");
	CHECK(t_debug_break(&e, "") == 0 && nbp == 3);
	places("sub/g.c", 7, 0x1080), places("sub/g.c", 8, 0x1100);
	ran(ENGINE_RUN, 6, 0x1000);
	CHECK(t_debug_break(&e, "") == 0 && nbp == 3);   /* the run out: both still */
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(state == NONE && t_debug_key(&e, KEY_CTRL_C) == 0 && t_debug_break(&e, "") == 0 && nbp == 2);   /* ended: one goes */
	/* 14 (review of PR 310): what comes after Shift+F5 sends nothing; a step is not halted by F9; Ctrl-C before the
	   loader's breakpoint leaves it to come; a wish lives one session; the breakpoints the engine takes at the start are tidy */
	{
	char gp[300];
	snprintf(gp, sizeof gp, "%s/sub/g.c", dir);
	CHECK(!core_edit_file(&e, "sub/g.c", 0));
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);   /* two that meet on line 5: one goes to the engine */
	core_goto(&e, 4, 0);
	CHECK(t_debug_key(&e, KEY_F9));
	core_goto(&e, 5, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 2);
	core_goto(&e, 4, 0), typed(&e, "dd");
	CHECK(nbp == 2 && t_debug_sign(e.buf, 4) == 1 && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("sub/g.c", 5, 0x1000);
	CHECK(nbp == 1 && asks == 0);
	ran(ENGINE_RUN, 2, 0x1000);
	CHECK(t_debug_key(&e, KEY_CS_F9) && command() == SESSION_HALT);   /* none left: in force at once too */
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT && state == ENDING);
	event((SessionEvent){.gone = true}, "", 0);
	/* Shift+F5 while the places come, then long texts: the answers send no run (go() never counted them) */
	static char lng[VIEW_TEXT + 3];
	memset(lng, 'v', sizeof lng - 1), memcpy(lng, "if ", 3);
	core_goto(&e, 4, 0); CHECK(t_debug_key(&e, KEY_F9));
	core_goto(&e, 6, 0); CHECK(t_debug_key(&e, KEY_F9) && nbp == 2);
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	CHECK(command() == SESSION_ASK && command() == SESSION_ASK && asks == 2);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT && state == ENDING);
	CHECK(t_debug_break(&e, lng) == 0);
	core_goto(&e, 4, 0); CHECK(t_debug_break(&e, lng) == 0);
	core_goto(&e, 5, 0); CHECK(t_debug_key(&e, KEY_F9) && nbp == 3);
	event((SessionEvent){.asked = true, .tag = 0}, (uint64_t[]){0x1000}, 8);
	event((SessionEvent){.asked = true, .tag = 1}, (uint64_t[]){0x1100}, 8);
	CHECK(asks == 0 && command() == (uint32_t)-1);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	/* F10, F9 while the step runs: no halt, the step goes on with the breakpoints it took; Ctrl-C does halt it */
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	ran(ENGINE_RUN, 0, 0);
	stop(TARGET_TRAP, 0);
	frame(gp, 5);
	CHECK(state == STOPPED && t_debug_key(&e, KEY_F10));
	ran(ENGINE_STEP_OVER_LINE, 0, 0);
	core_goto(&e, 40, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 1 && command() == (uint32_t)-1);
	CHECK(t_debug_key(&e, KEY_CTRL_C) && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	frame(gp, 6);
	CHECK(state == STOPPED && t_debug_key(&e, KEY_CS_F9) && !nbp && command() == (uint32_t)-1);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	/* Ctrl-C before the loader's breakpoint: halted there, and at F5 the loader's breakpoint is still the loader's; the
	   wish ends with the session, which ends halted: the next one's Ctrl-C halts */
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	ran(ENGINE_RUN, 0, 0);
	CHECK(t_debug_key(&e, KEY_CTRL_C) && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	frame(gp, 5);
	CHECK(state == STOPPED && t_debug_key(&e, KEY_F5));
	ran(ENGINE_RUN, 0, 0);
	stop(TARGET_BREAK, 0);   /* the loader's */
	ran(ENGINE_RUN, 0, 0);
	CHECK(state == BUSY && t_debug_key(&e, KEY_CTRL_C) && command() == SESSION_HALT);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	ran(ENGINE_RUN, 0, 0);
	CHECK(t_debug_key(&e, KEY_CTRL_C) && command() == SESSION_HALT);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	/* Ctrl-C before the first stop, none set: right behind the run; F9 on and off before it: the run took them, no halt */
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	CHECK(t_debug_key(&e, KEY_CTRL_C) && command() == (uint32_t)-1);
	stop(TARGET_MODULE, 0);
	CHECK(command() == SESSION_RUN && command() == SESSION_HALT && command() == (uint32_t)-1);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	CHECK(t_debug_key(&e, KEY_F9) && t_debug_key(&e, KEY_F9) && nbp == 0 && command() == (uint32_t)-1);
	stop(TARGET_MODULE, 0);
	ran(ENGINE_RUN, 0, 0);
	/* the 65th refused while it runs: no halt (the 64 asked one by one) */
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	for (size_t l = 0; l < BREAKPOINTS; l += 1) { core_goto(&e, l, 0); CHECK(t_debug_key(&e, KEY_F9)); }
	CHECK(nbp == BREAKPOINTS && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	for (uint32_t i = 0; i < BREAKPOINTS; i += 1) CHECK(command() == SESSION_ASK);
	for (uint32_t i = 0; i < BREAKPOINTS; i += 1) event((SessionEvent){.asked = true, .tag = i}, (uint64_t[]){0x1000 + 0x40 * i}, 8);
	CHECK(command() == SESSION_RUN && command() == (uint32_t)-1);
	core_goto(&e, BREAKPOINTS, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == BREAKPOINTS && command() == (uint32_t)-1);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	/* the last line deleted with a breakpoint on it: on the new last line, as Neovim's extmark, there at the next run */
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	typed(&e, "G");
	size_t last = e.win->line;
	CHECK(t_debug_key(&e, KEY_F9));
	typed(&e, "dd");
	CHECK(t_debug_sign(e.buf, last - 1) == 1 && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	char lp[32];
	snprintf(lp, sizeof lp, "sub/g.c:%zu", last);
	CHECK(command() == SESSION_ASK && !strcmp((const char *)((const Ask *)more() + 1), lp) && bp[0].m.line == last - 1);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	typed(&e, "u");
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	/* one in another file stays where it is while this one's text moves (R4) */
	CHECK(!core_edit_file(&e, "f.c", 0));
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_F9) && !core_edit_file(&e, "sub/g.c", 0));
	typed(&e, "ggOx\x1bggdd");
	typed(&e, "ggOx\x1b");
	CHECK(nbp == 1 && bp[0].m.line == 1);
	typed(&e, "u");
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	}
	/* F10, and :Break if while the step's places come: asked again, so the run is counted with the text it carries
	   (second review of PR 310, S3: without the wish the texts go past the run, as in A) */
	{
	static uint64_t fill[QUEUE_BYTES / 8 - 64];   /* more than fit */
	static char lng[VIEW_TEXT + 3];
	char gp[300];
	snprintf(gp, sizeof gp, "%s/sub/g.c", dir);
	memset(lng, 'v', sizeof lng - 1), memcpy(lng, "if ", 3);
	CHECK(!core_win_goto(&e, 'p', 1) && e.buf->path && !strcmp(e.buf->path, "sub/g.c"));
	core_goto(&e, 4, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 1 && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("sub/g.c", 5, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	stop(TARGET_TRAP, 0);
	frame(gp, 5);
	CHECK(state == STOPPED && t_debug_key(&e, KEY_F10) && command() == SESSION_ASK && asks == 1);
	core_goto(&e, 4, 0);
	CHECK(t_debug_break(&e, lng) == 0 && command() == (uint32_t)-1);
	event((SessionEvent){.asked = true, .tag = 0}, fill, sizeof fill);
	CHECK(command() == SESSION_ASK && asks == 1);   /* again, no run yet */
	event((SessionEvent){.asked = true, .tag = 0}, fill, sizeof fill);
	CHECK(command() == SESSION_RUN && got.c.how == ENGINE_STEP_OVER_LINE && got.c.count == (sizeof run.m.at - (sizeof(SessionBreak) + 2) - (VIEW_TEXT - 1)) / 9 && command() == (uint32_t)-1);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	/* an exception before the loader's breakpoint is shown; the loader's breakpoint, still to come, is run past as
	   after a halt (second review of PR 310, S5) */
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	ran(ENGINE_RUN, 0, 0);
	stop(TARGET_EXCEPTION, 0xC0000135);
	frame(gp, 5);
	CHECK(state == STOPPED && t_debug_key(&e, KEY_F5));
	ran(ENGINE_RUN, 0, 0);
	stop(TARGET_BREAK, 0);   /* the loader's */
	ran(ENGINE_RUN, 0, 0);
	CHECK(state == BUSY && t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	}
	/* the fullest run leaves room behind it for Ctrl-C's halt and Shift+F5's quit (DebugPlace.tla, Bounded) */
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !core_win_goto(&e, 'p', 1) && e.buf->path && !strcmp(e.buf->path, "sub/g.c"));
	core_goto(&e, 4, 0);
	CHECK(t_debug_key(&e, KEY_F9) && nbp == 1 && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	static uint64_t full[QUEUE_BYTES / 8 - 64];   /* more than fit */
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = 0}, full, sizeof full);
	CHECK(t_debug_key(&e, KEY_CTRL_C) && t_debug_key(&e, KEY_S_F5));
	CHECK(command() == SESSION_RUN && got.c.count == (sizeof run.m.at - (sizeof(SessionBreak) + 2)) / 9 && command() == SESSION_HALT && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	/* 15 (DebugLine.tla): a run asks for a breakpoint's place by the line the program has, which an edit made without a
	   build does not move; one set in a file edited since the start waits for the next start, hollow (Visual Studio's
	   "the source differs"); an edit undone again is none */
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	core_goto(&e, 4, 0);
	CHECK(t_debug_key(&e, KEY_F9) && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("sub/g.c", 5, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	typed(&e, "ggOx\x1b");
	core_goto(&e, 7, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && strstr(e.msg, "changed since") && t_debug_sign(e.buf, 7) == 5 && t_debug_sign(e.buf, 5) == 1 && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	places("sub/g.c", 5, 0x1000);   /* the first only, by its line in the program */
	ran(ENGINE_RUN, 2, 0x1000);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(t_debug_sign(e.buf, 7) == 1 && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("sub/g.c", 6, 0x1000), places("sub/g.c", 8, 0x1080);   /* the lines as they are at the start */
	ran(ENGINE_RUN, 4, 0x1000);
	typed(&e, "ggOx\x1bu");
	core_goto(&e, 9, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && !e.msg[0] && t_debug_sign(e.buf, 9) == 1 && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	places("sub/g.c", 6, 0x1000), places("sub/g.c", 8, 0x1080), places("sub/g.c", 10, 0x1100);
	ran(ENGINE_RUN, 6, 0x1000);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	/* two that meet while it runs stay two, and F9 there takes both (DebugLine.tla, "merges"); a file opened since the
	   start, then edited, is changed too */
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp);
	core_goto(&e, 4, 0);
	CHECK(t_debug_key(&e, KEY_F9));
	core_goto(&e, 5, 0);
	CHECK(t_debug_key(&e, KEY_F9) && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("sub/g.c", 5, 0x1000), places("sub/g.c", 6, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	core_goto(&e, 4, 0), typed(&e, "dd");
	CHECK(nbp == 2 && t_debug_sign(e.buf, 4) == 1 && t_debug_break(&e, "") == 0 && nbp == 2 && !core_win_goto(&e, 'p', 1));
	CHECK(t_debug_key(&e, KEY_F9) && !nbp && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	ran(ENGINE_RUN, 0, 0);
	CHECK(!core_edit_file(&e, "late.c", 0));
	typed(&e, "ix\x1bOy\x1b");
	e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && strstr(e.msg, "changed since") && t_debug_sign(e.buf, 0) == 5 && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	ran(ENGINE_RUN, 0, 0);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	/* review of PR 364: with no session none waits, whatever the last one's edits; undone to before the start's state
	   is changed too; a waiting one is hollow on screen, with a condition too, and F9 takes it away with no word */
	core_goto(&e, 1, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && !e.msg[0] && nbp == 2 && t_debug_sign(e.buf, 1) == 1 && t_debug_key(&e, KEY_F9) && nbp == 1);
	typed(&e, "Goz\x1b");
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("late.c", 1, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	typed(&e, "u");
	core_goto(&e, 1, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && strstr(e.msg, "changed since") && t_debug_sign(e.buf, 1) == 5 && command() == SESSION_HALT);
	CHECK(t_debug_break(&e, "if x") == 0 && t_debug_sign(e.buf, 1) == 5);
	t_core_draw(&e, NULL, &g);
	CHECK(sign(&g, &e, 1)->len == 3 && !memcmp(grid_text(sign(&g, &e, 1)), "\xe2\x97\x8b", 3) && sign(&g, &e, 1)->face == FACE_DEBUG_BREAKPOINT);
	CHECK(t_debug_break(&e, "if") == 0 && command() == (uint32_t)-1);
	stop(TARGET_HALT, 0);
	places("late.c", 1, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && !e.msg[0] && nbp == 1 && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	places("late.c", 1, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	/* a file is known by its path and text (review of PR 364, 1): deleted and opened again it is the same file, changed
	   by a letter written while it runs, unchanged if its edits were written before; one first opened since the start
	   was as on disk then, and is changed once written since */
	CHECK(t_debug_key(&e, KEY_CS_F9) && !nbp && !system("seq 20 > n1.c; seq 20 > n2.c") && !core_edit_file(&e, "n2.c", 0));
	typed(&e, "ggOx\x1b:w\r");
	CHECK(!core_edit_file(&e, "n1.c", 0) && t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	ran(ENGINE_RUN, 0, 0);
	typed(&e, "ggrx:w\r");
	CHECK(!core_buf_delete(&e, e.buf->nr, 0) && !core_edit_file(&e, "n1.c", 0));
	core_goto(&e, 5, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && strstr(e.msg, "changed since") && t_debug_sign(e.buf, 5) == 5 && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	ran(ENGINE_RUN, 0, 0);
	CHECK(!core_edit_file(&e, "n2.c", 0) && !core_buf_delete(&e, e.buf->nr, 0) && !core_edit_file(&e, "n2.c", 0));
	core_goto(&e, 5, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && !e.msg[0] && t_debug_sign(e.buf, 5) == 1 && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	places("n2.c", 6, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	CHECK(!system("seq 30 > n3.c") && !core_edit_file(&e, "n3.c", 0));
	core_goto(&e, 5, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && strstr(e.msg, "changed since") && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	places("n2.c", 6, 0x1000);
	ran(ENGINE_RUN, 2, 0x1000);
	/* one first opened since the start and not written since is as the program has it: in force at once (second pass of
	   the review: stepping into another file and setting one there) */
	CHECK(!system("seq 30 > n4.c && touch -d 2001-01-01 n4.c") && !core_edit_file(&e, "n4.c", 0));
	core_goto(&e, 5, 0), e.msg[0] = 0;
	CHECK(t_debug_key(&e, KEY_F9) && !e.msg[0] && t_debug_sign(e.buf, 5) == 1 && command() == SESSION_HALT);
	stop(TARGET_HALT, 0);
	places("n2.c", 6, 0x1000), places("n4.c", 6, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	CHECK(t_debug_key(&e, KEY_S_F5) && command() == SESSION_QUIT);
	event((SessionEvent){.gone = true}, "", 0);
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", outside);
	CHECK(!system(cmd));

	core_free(&e);
	grid_free(&g);
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	CHECK(!system(cmd));
	printf("test_debug_front: breakpoints, the start, the loader's breakpoint, stops, steps, the end; the arrow over a breakpoint, the dot over a git change; Run To Cursor and Set Next Statement; :Break if, hits, log, :Break alone; K at a stop; :Memory; :Disassembly\n");
	return 0;
}
