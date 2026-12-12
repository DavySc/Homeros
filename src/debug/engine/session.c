#include "session.h"
#include "ask.h"
#include <stdlib.h>
#include <string.h>

/* An event, with the `answer` bytes written after its head in s->event */
static void tell(Session *s, SessionEvent ev)
{
	memcpy(s->event, &ev, sizeof ev);
	queue_push(&s->events, s->event, (uint32_t)sizeof ev + ev.answer, true);
}

enum { ROOM = QUEUE_BYTES - 8 - sizeof(SessionEvent) };   /* a message has at most QUEUE_BYTES - 4 bytes */

/* An ask's event, with the answer when there is a stopped program to look at. n: the command's bytes. */
static void answer(Session *s, const Engine *stopped, uint32_t n)
{
	SessionEvent ev = {.asked = true, .stale = !stopped};
	const uint64_t *ask = s->command + sizeof(SessionCommand) / 8;
	if (n >= sizeof(SessionCommand) + sizeof(Ask)) ev.tag = ((const Ask *)ask)->tag;
	if (stopped) ev.answer = ask_answer(stopped, ask, n - (uint32_t)sizeof(SessionCommand), s->event + sizeof ev / 8, ROOM);
	tell(s, ev);
}

/* The engine asks between its waits for the target (engine.h, halt): a halt or a quit stops it, an ask is answered
   without a look at the target. Anything else the editor sends while the target runs is dropped (Halt.tla: it does not). */
static bool halt(void *arg)
{
	Session *s = arg;
	SessionCommand c;
	for (uint32_t n; !s->quit && (n = queue_pop(&s->commands, s->command, sizeof s->command, false));) {
		memcpy(&c, s->command, sizeof c);
		s->quit = c.kind == SESSION_QUIT;
		if (c.kind == SESSION_HALT || s->quit) return true;
		if (c.kind == SESSION_ASK) answer(s, NULL, n);
	}
	return s->quit;
}

/* Breakpoint number k of the run under way (session.h): its SessionBreak, its condition and its message; NULL: none */
static char *record(Session *s, uint32_t k)
{
	char *at = (char *)(s->run + s->run_count) + s->run_count, *end = (char *)s->run + s->run_bytes, *say, *after;
	for (uint32_t i = 0;; i += 1, at = after + 1) {
		if ((size_t)(end - at) < sizeof(SessionBreak) || !(say = memchr(at + sizeof(SessionBreak), 0, (size_t)(end - at) - sizeof(SessionBreak))) ||
		    !(after = memchr(say + 1, 0, (size_t)(end - say) - 1)))
			return NULL;
		if (i == k) return at;
	}
}

/* The engine asks when a thread comes to a breakpoint (engine.h, pass): it lets it pass where the breakpoint's condition
   says no or its hit count is not yet met, and where it has a message, sent then (Visual Studio's Breakpoint Settings) */
static bool pass(void *arg, const void *engine, uint32_t thread, uint64_t addr)
{
	Session *s = arg;
	const uint8_t *of = (const uint8_t *)(s->run + s->run_count);
	uint32_t i = 0;
	while (i < s->run_count && s->run[i] != addr) i += 1;
	char *r = i < s->run_count && of[i] != SESSION_NONE ? record(s, of[i]) : NULL;
	SessionBreak b;
	if (!r) return false;
	const char *cond = r + sizeof b, *say = cond + strlen(cond) + 1;
	if (*cond && ask_zero(engine, thread, cond)) return true;
	memcpy(&b, r, sizeof b), b.hits += 1, memcpy(r, &b, sizeof b);   /* counted where the condition holds, as Visual Studio counts */
	if (b.rule == SESSION_EQUAL ? b.hits != b.every : b.rule == SESSION_AT_LEAST ? b.hits < b.every : b.rule == SESSION_MULTIPLE && (!b.every || b.hits % b.every)) return true;
	if (!*say) return false;
	tell(s, (SessionEvent){.said = true, .answer = ask_say(engine, thread, say, s->event + sizeof(SessionEvent) / 8, ROOM)});
	return true;
}

static void *session(void *arg)
{
	Session *s = arg;
	Engine e;
	bool open = false;
	while (!s->quit) {
		SessionCommand c;
		SessionEvent ev = {0};
		uint32_t n = queue_pop(&s->commands, s->command, sizeof s->command, true);
		const void *more = s->command + sizeof c / 8;
		memcpy(&c, s->command, sizeof c);
		s->quit = c.kind == SESSION_QUIT;
		if (c.kind == SESSION_OPEN && !open) {
			((char *)s->command)[n - 1] = 0;
			open = engine_open(&e, n > sizeof c ? more : NULL, c.count, &ev.stop.thread);
			ev.stop.kind = open ? TARGET_MODULE : TARGET_EXIT, ev.stop.addr = open && e.module_count ? e.modules[0].image.base : 0;
			if (open) e.halt = halt, e.halt_arg = e.pass_arg = s, e.pass = pass;
		} else if (c.kind == SESSION_RUN && open && c.count <= (n - sizeof c) / 9) {
			memcpy(s->run, more, s->run_bytes = n - sizeof c), s->run_count = c.count;   /* an ask on the way takes the command's place */
			s->breaks = 0;
			for (const uint8_t *of = (const uint8_t *)(s->run + c.count), *k = of; k < of + c.count; k += 1)
				if (*k != SESSION_NONE && *k >= s->breaks) s->breaks = *k + 1u;
			ev.stop = engine_run(&e, (int)c.how, c.thread, s->run, c.count);
			ev.stop.text = 0, ev.answer = 4 * s->breaks;
			for (uint32_t k = 0; k < s->breaks; k += 1) {   /* the hits, each breakpoint's (0: none sent) */
				const char *r = record(s, k);
				memcpy((char *)(s->event + sizeof ev / 8) + 4 * k, r ? r : (const char *)&(uint32_t){0}, 4);
			}
			if (ev.stop.kind == TARGET_EXIT) engine_close(&e), open = false;
		} else {   /* an ask; or a halt when nothing runs (the target had stopped by itself), or a command that makes no sense now */
			if (c.kind == SESSION_ASK) answer(s, open ? &e : NULL, n);
			continue;
		}
		tell(s, ev);
	}
	if (open) engine_close(&e);
	queue_push(&s->events, &(SessionEvent){.gone = true}, sizeof(SessionEvent), true);
	return 0;
}

void session_start(Session *s, void (*wake)(void *), void *wake_arg)
{
	queue_init(&s->commands, 0, 0), queue_init(&s->events, wake, wake_arg);
	s->quit = false;
	if (pthread_create(&s->thread, 0, session, s)) abort();
}
