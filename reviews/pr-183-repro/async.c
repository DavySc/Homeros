/* PR 183 review: a stop arrives while the person is in Visual or insert
   mode in another buffer (the engine's events are asynchronous).  The engine
   thread is played as tests/test_debug_front.c plays it.
   async v | i   (run in an empty directory; ASan and UBSan on) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core.h"
#include "grid.h"
#include "keys.h"
#include "loop.h"
#define session_start play_start
#include "../../src/debug/debug.c"

static void *nothing(void *arg) { return arg; }
void play_start(Session *t, void (*w)(void *), void *arg)
{
	queue_init(&t->commands, 0, 0), queue_init(&t->events, w, arg);
	pthread_create(&t->thread, 0, nothing, 0);
}
static void event(SessionEvent ev, const void *answer, uint32_t n)
{
	static union { uint64_t align[QUEUE_BYTES / 8]; SessionEvent ev; } m;
	ev.answer = n, m.ev = ev;
	memcpy(&m.ev + 1, answer, n);
	queue_push(&s.events, &m, (uint32_t)(sizeof ev + n), false);
	loop_once(1000);
}
static void show(Editor *e, const char *what)
{
	size_t n; const unsigned char *l = core_line(e, e->win->line, &n);
	printf("%-28s text=\"%.*s\" buf=%s line=%zu col=%zu visual=%d vline=%zu lines=%zu\n", what, (int)n, (const char *)l, e->buf->path, e->win->line + 1, e->win->col, e->ks.visual, e->ks.vline + 1, text_lines(e->buf->text));
	fflush(stdout);
}

int main(int argc, char **argv)
{
	static Editor e;
	static Grid g;
	FILE *f = fopen("big.c", "w");
	for (int i = 0; i < 100; i++) fprintf(f, "line %d of big\n", i + 1);
	fclose(f);
	f = fopen("small.c", "w"), fputs("one\ntwo\nthree\n", f), fclose(f);
	if (argc < 2 || core_open(&e, "big.c") || grid_resize(&g, 24, 60)) return 2;
	debug_start(&e, "prog.exe");
	event((SessionEvent){.stop = {.kind = TARGET_MODULE, .thread = 7}}, "", 0);   /* no breakpoints: the run goes at once */
	event((SessionEvent){.stop = {.kind = TARGET_BREAK, .thread = 7}}, "", 0);    /* the loader's */
	if (argv[1][0] == 'v') { keys_input(&e, 'G', 0); keys_input(&e, 'V', 0); keys_input(&e, 'k', 0); }
	else { keys_input(&e, 'G', 0); keys_input(&e, 'A', 0); keys_input(&e, 'x', 0); }
	show(&e, "before the stop");
	event((SessionEvent){.stop = {.kind = TARGET_EXCEPTION, .thread = 7, .code = 0xc0000005}}, "", 0);
	AskFrame fr = {.addr = 0x1000, .line = 2};
	snprintf(fr.file, sizeof fr.file, "small.c");
	event((SessionEvent){.asked = true, .tag = FRAME}, &fr, sizeof fr);
	show(&e, "after the stop");
	core_draw(&e, NULL, &g);
	if (argv[1][0] == 'v') { keys_input(&e, 'd', 0); show(&e, "after d"); }
	else { keys_input(&e, 'y', 0); keys_input(&e, 27, 0); show(&e, "after y Esc"); keys_input(&e, 'u', 0); show(&e, "after u"); core_edit_file(&e, "big.c", 0); show(&e, "back in big.c"); }
	core_draw(&e, NULL, &g);
	printf("async: no crash; small.c is now %zu lines, modified=%d\n", text_lines(e.buf->text), core_modified(e.buf));
	return 0;
}
