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
      session; Shift+F5 ends it.
   5. The edges: a buffer without a file, the 65th breakpoint, a command line
      too long or none, a breakpoint's file outside the current directory, a
      second buffer's signs, a stop in Visual or insert mode, a frame with no
      line, no file on disk or no frame at all, a halt's thread, a frame's
      answer while it runs, the wake cleared and closed, a redraw for each.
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
#define session_start play_start
#include "../src/debug/debug.c"
#define core_draw t_core_draw
#define core_pum t_core_pum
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
/* the run that follows: of kind h, by thread 7 for a step, with the n addresses from a on */
static void ran(uint32_t h, uint32_t n, uint64_t a)
{
	CHECK(command() == SESSION_RUN && got.c.how == h && got.c.count == n && got_n == sizeof got.c + 8 * n);
	CHECK(h == ENGINE_RUN || got.c.thread == 7);
	for (uint32_t i = 0; i < n; i++) CHECK(((const uint64_t *)more())[i] == a + 0x40 * i);
	CHECK(command() == (uint32_t)-1);
}
/* a stop: the editor asks for the frame; it is at line l (from 1) of path */
static void frame(const char *path, uint32_t l)
{
	CHECK(command() == SESSION_ASK);
	const Ask *q = more();
	CHECK(q->kind == ASK_STACK && q->thread == 7 && q->most == 1 && q->tag == FRAME);
	AskFrame f = {.addr = 0x1000, .line = l};
	snprintf(f.file, sizeof f.file, "%s", path);
	event((SessionEvent){.asked = true, .tag = FRAME}, &f, sizeof f);
}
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
	CHECK(!core_open(&e, "f.c") && !grid_resize(&g, 12, 40));
	git_attach(e.buf);
	for (int i = 0; i < 400 && !git_signs(e.buf); i++) CHECK(loop_once(20) == 0);
	snprintf(path, sizeof path, "%s/f.c", dir);

	/* 1 */
	core_goto(&e, 3, 0);
	CHECK(t_debug_key(&e, KEY_F9) && t_debug_sign(e.buf, 3) == 1 && t_debug_signs(e.buf));
	CHECK(t_debug_key(&e, KEY_F9) && !t_debug_sign(e.buf, 3) && !t_debug_signs(e.buf));
	CHECK(t_debug_key(&e, KEY_F9));
	core_goto(&e, 1, 0);
	CHECK(t_debug_key(&e, KEY_F9) && t_debug_sign(e.buf, 1) == 1 && t_debug_sign(e.buf, 3) == 1 && !t_debug_sign(e.buf, 2));
	CHECK(!t_debug_key(&e, KEY_F5) && !t_debug_key(&e, KEY_F10));   /* no session: not the debugger's (F5 stays SQL's elsewhere) */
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
	event((SessionEvent){.asked = true, .tag = FRAME}, &late, sizeof late);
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
	event((SessionEvent){.asked = true, .tag = FRAME}, "", 0);   /* no frame */
	CHECK(strstr(e.msg, "no frame"));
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
	CHECK(t_debug_start(&e, "nothing.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_EXIT, 0);
	CHECK(strstr(e.msg, "Windows only"));
	gone();
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	places("f.c", 4, 0x1000), places("f.c", 2, 0x1080);
	ran(ENGINE_RUN, 4, 0x1000);
	CHECK(t_debug_key(&e, KEY_S_F5) && strstr(e.msg, "ended"));
	CHECK(command() == SESSION_QUIT && t_debug_key(&e, KEY_F10) && command() == (uint32_t)-1);   /* ending: the keys send nothing */
	event((SessionEvent){.gone = true}, "", 0);
	CHECK(state == NONE && wakefd == -1);
	CHECK(t_debug_sign(e.buf, 1) == 1 && t_debug_sign(e.buf, 3) == 1);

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
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", outside);
	CHECK(!system(cmd));

	core_free(&e);
	grid_free(&g);
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	CHECK(!system(cmd));
	printf("test_debug_front: breakpoints, the start, the loader's breakpoint, stops, steps, the end; the arrow over a breakpoint, the dot over a git change\n");
	return 0;
}
