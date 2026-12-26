/* The engine thread and its queues (engine/session.c, design/specs/DebugHalt.tla) on a made-up target, so that it runs here under
   the sanitizers: every run command is answered by one stop event, a halt stops the run it was sent during and no
   later one, a quit ends the thread, and only the engine thread ever touches the target (the made-up target
   aborts on a call from another thread, and on a call that makes no sense in its state).
   The made-up target: one thread; running, it stops on its first trap after three waits (a trap at GONE: the
   program ends there), or after one step. */
#include "debug_rename.h"
#include "../src/debug/engine/engine.c"
#include "../src/debug/engine/session.c"
#include <poll.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>

enum { GONE = 0xdead };
struct Target { pthread_t owner; bool running; uint64_t trap, rip; uint32_t step, waits; };
static bool hot;   /* the program in a loop through its trap: it comes to it at the first wait, which never times out */

static void own(Target *t, bool running)
{
	if (pthread_equal(pthread_self(), t->owner) && t->running == running) return;
	fprintf(stderr, "test_session: the target is called from another thread, or in the wrong state\n");
	abort();
}

Target *target_open(const char *command_line, uint32_t pid, TargetEvent *first)
{
	Target *t = calloc(1, sizeof *t);
	if (!t || pid || strcmp(command_line, "program")) abort();
	t->owner = pthread_self();
	*first = (TargetEvent){.kind = TARGET_MODULE, .thread = 1, .addr = 0x400000, .text = "program"};
	return t;
}
void target_resume(Target *t, const uint64_t *traps, uint32_t count, uint32_t step_thread)
{
	own(t, false);
	t->running = true, t->trap = count ? traps[count - 1] : 0, t->step = step_thread, t->waits = 0;
}
bool target_wait(Target *t, uint32_t ms, TargetEvent *e)
{
	own(t, true);
	usleep(ms * 20);
	*e = (TargetEvent){.kind = TARGET_RUNNING, .thread = 1};
	if (t->step) e->kind = TARGET_STEP, e->addr = t->rip += 1;
	else if (t->trap && ((t->waits += 1) == 3 || hot)) e->kind = t->trap == GONE ? TARGET_EXIT : TARGET_TRAP, e->addr = t->rip = t->trap;
	return !(t->running = e->kind == TARGET_RUNNING);
}
static bool refuse;   /* the next halt is refused, as by an attached target before the system's breakpoint (target.h) */
bool target_halt(Target *t) { return own(t, true), refuse ? (refuse = false) : (t->running = false, true); }
void target_swallow(Target *t) { own(t, false); }
bool target_read(Target *t, uint64_t addr, void *bytes, uint32_t n) { return own(t, false), (void)addr, (void)bytes, (void)n, false; }
bool target_write(Target *t, uint64_t addr, const void *bytes, uint32_t n) { return own(t, false), (void)addr, (void)bytes, (void)n, false; }
bool target_regs(Target *t, uint32_t thread, TargetRegs *regs) { return own(t, false), *regs = (TargetRegs){.rip = t->rip}, thread == 1; }
uint32_t target_threads(const Target *t, uint32_t *ids, uint32_t room) { return (void)t, (void)ids, (void)room, 0; }
void target_close(Target *t) { own(t, false), free(t); }
/* A made-up answer: the ask's own bytes after its head (at most 16; for "full" as many f as there is room for), read from the target's side: only between two runs. */
uint32_t ask_answer(const Engine *e, const void *ask, uint32_t n, void *out, uint32_t cap)
{
	uint32_t more = n < sizeof(Ask) ? 0 : n - (uint32_t)sizeof(Ask) < 16 ? n - (uint32_t)sizeof(Ask) : 16;
	own(e->target, false);
	if (cap < 16) abort();
	memcpy(out, (const char *)ask + sizeof(Ask), more);
	if (more == 5 && !memcmp(out, "full", 5)) memset(out, 'f', more = cap);   /* all the room there is */
	return more;
}
/* A made-up condition: "two" says no twice, then yes; any other text says yes. */
static uint32_t conditions;
bool ask_zero(const Engine *e, uint32_t thread, const char *text) { return own(e->target, false), thread == 1 && !strcmp(text, "two") && (conditions += 1) % 3 != 0; }
/* A made-up message: the text itself, cut to cap */
uint32_t ask_say(const Engine *e, uint32_t thread, const char *text, void *out, uint32_t cap)
{
	uint32_t n = (uint32_t)strlen(text) < cap ? (uint32_t)strlen(text) : cap;
	return own(e->target, false), (void)thread, memcpy(out, text, n), n;
}

static Session s;
static int fd;
static void wake(void *arg) { uint64_t one = 1; (void)arg; if (write(fd, &one, sizeof one) < 0) abort(); }

/* A command with a text of 8 bytes, or one breakpoint of no breakpoint's (it always stops) */
static void send(uint32_t kind, uint64_t breakpoint, const char *text)
{
	struct { SessionCommand c; char more[9]; } m = {{.kind = kind, .how = ENGINE_RUN, .thread = 1, .count = breakpoint != 0}, {0}};
	memcpy(m.more, text ? (const void *)text : (const void *)&breakpoint, 8), m.more[8] = (char)SESSION_NONE;
	if (!queue_push(&s.commands, &m, sizeof m.c + (text ? 8 : breakpoint ? 9 : 0), false)) abort();
}
/* A run with two breakpoints: the first address (no condition) of breakpoint 0, the second of breakpoint 1, which has hits
   so far, a rule, a condition and a message */
static void send_two(uint64_t first, uint64_t second, SessionBreak b, const char *cond, const char *say)
{
	struct { SessionCommand c; uint64_t at[2]; char more[2 + 2 * sizeof(SessionBreak) + 64]; } m = {{SESSION_RUN, ENGINE_RUN, 1, 2}, {first, second}, {0, 1}};
	char *t = m.more + 2 + sizeof b + 2;   /* breakpoint 0: nothing */
	memcpy(t, &b, sizeof b), t += sizeof b;
	t += sprintf(t, "%s", cond) + 1, t += sprintf(t, "%s", say) + 1;
	if (!queue_push(&s.commands, &m, (uint32_t)(t - (char *)&m), false)) abort();
}
/* An ask with this tag and text (up to 15 characters); with no text, one cut short of its head. */
static void ask(uint32_t tag, const char *text)
{
	struct { SessionCommand c; Ask a; char more[16]; } m = {{.kind = SESSION_ASK}, {.tag = tag}, {0}};
	if (text) strcpy(m.more, text);
	if (!queue_push(&s.commands, &m, text ? sizeof m.c + sizeof m.a + (uint32_t)strlen(text) + 1 : sizeof m.c + 8, false)) abort();
}
/* The editor's side: clear the wake, then take. False when nothing comes in ms. */
static char answered[QUEUE_BYTES];   /* what came behind the last event */
static bool take(SessionEvent *ev, int ms)
{
	static struct { SessionEvent ev; char answer[QUEUE_BYTES]; } m;
	for (;;) {
		uint64_t n;
		uint32_t got = queue_pop(&s.events, &m, sizeof m, false);
		if (got) {
			*ev = m.ev, memcpy(answered, m.answer, m.ev.answer);
			if (got != sizeof m.ev + m.ev.answer) abort();
			return true;
		}
		if (poll(&(struct pollfd){fd, POLLIN, 0}, 1, ms) == 0) return false;
		if (read(fd, &n, sizeof n) < 0) abort();
	}
}
/* The last event is the answer to the ask with this tag and text: the text again; stale: nothing but the tag. */
static bool is_answer(const SessionEvent *ev, uint32_t tag, const char *text, bool stale)
{
	return ev->asked && !ev->gone && ev->tag == tag && ev->stale == stale && ev->answer == (stale || !text ? 0 : strlen(text) + 1) && (stale || !text || !strcmp(answered, text));
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6; }

#define FAIL(...) return printf("test_session: round %u: ", round), printf(__VA_ARGS__), printf("\n"), 1

int main(void)
{
	alarm(300);   /* a planted loop that never ends fails (the Makefile's FAIL line) instead of holding its shard */
	uint32_t seed = 1, round = 0, halted = 0, trapped = 0, races = 0, raced = 0, asks = 0, late = 0;
	double worst = 0;
	SessionEvent ev;
	fd = eventfd(0, EFD_NONBLOCK);
	session_start(&s, wake, 0);
	ask(77, "early");   /* no program yet: nothing to look at */
	if (!take(&ev, 5000) || !is_answer(&ev, 77, "early", true)) FAIL("an ask before a program is open is not answered as stale");
	send(SESSION_OPEN, 0, "program");
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_MODULE || ev.stop.thread != 1 || ev.asked) FAIL("the program did not open");
	send(SESSION_OPEN, 0, "program");
	if (take(&ev, 30)) FAIL("a second program was opened beside the first");
	for (; round < 400; round += 1) {
		uint32_t what = (seed = seed * 1664525u + 1013904223u) >> 28;   /* 0..15 */
		if (what < 2) send(SESSION_HALT, 0, 0);   /* a halt when nothing runs is nothing */
		/* stopped: every ask has its answer, in order, a cut one an empty answer */
		ask(round, "first"), ask(0, NULL), ask(round + 1000, "second");
		if (!take(&ev, 5000) || !is_answer(&ev, round, "first", false) || !take(&ev, 5000) || !is_answer(&ev, 0, NULL, false) || !take(&ev, 5000) || !is_answer(&ev, round + 1000, "second", false)) FAIL("three asks are not answered in turn");
		ask(round, "full");   /* an answer as long as a message can carry */
		if (!take(&ev, 5000) || !ev.asked || ev.stale || ev.answer < QUEUE_BYTES - 16 - sizeof ev || strspn(answered, "f") < ev.answer) FAIL("a full answer has %u bytes", ev.answer);
		asks += 4;
		if (what < 6) {   /* to the breakpoint */
			/* an ask on the way is answered, and the run's breakpoints are still the run's when the trap comes */
			SessionEvent other;
			send(SESSION_RUN, 0x401000 + what, 0), usleep(what * 60), ask(round, "mid");
			if (!take(&ev, 5000) || !take(&other, 5000)) FAIL("no stop on the breakpoint, or no answer");
			if (ev.asked) { SessionEvent swap = ev; ev = other, other = swap; }
			if (ev.stop.kind != TARGET_TRAP || ev.stop.addr != 0x401000 + what || !other.asked || other.tag != round) FAIL("no stop on the breakpoint after an ask during the run (event %d at %llx)", ev.stop.kind, (unsigned long long)ev.stop.addr);
			asks += 1;
			/* two breakpoints, the first with no condition: the thread passes the second where its condition says no (twice of
			   three times), and where it says yes on an odd hit (it stops at a multiple of 2): the hits come back, counted on */
			send_two(0x403000, 0x401000 + what, (SessionBreak){10 + 2 * round, SESSION_MULTIPLE, 2}, "two", "");
			if (!take(&ev, 5000) || ev.stop.kind != TARGET_TRAP || ev.stop.addr != 0x401000 + what || conditions != 6 * (trapped + 1)) FAIL("a breakpoint with a condition stopped after %u looks at it, of %u", conditions, 6 * (trapped + 1));
			if (ev.answer != 8 || memcmp(answered, (uint32_t[]){0, 12 + 2 * round}, 8)) FAIL("the hits came back as %u bytes", ev.answer);
			trapped += 1;
		} else if (what < 11) {   /* a halt races the breakpoint: one stop, whichever */
			/* and an ask races both: answered as stale before the stop, or with an answer after it */
			send(SESSION_RUN, 0x402000, 0), usleep(what * 60), ask(round, "race"), send(SESSION_HALT, 0, 0);
			SessionEvent other;
			if (!take(&ev, 5000) || !take(&other, 5000)) FAIL("no stop, or no answer");
			if (ev.asked ? !is_answer(&ev, round, "race", true) : !other.asked || other.stale || other.tag != round || other.answer != 5) FAIL("an ask during a run and its stop came in an order that cannot be");
			late += !ev.asked, asks += 1;
			if (ev.asked) ev = other;
			if (ev.stop.kind != TARGET_TRAP && ev.stop.kind != TARGET_HALT) FAIL("no stop");
			races += 1, raced += ev.stop.kind == TARGET_HALT;
		}
		/* a run that only a halt ends: the halt sent before it (if the breakpoint won above, it is still in the queue) does not end it */
		send(SESSION_RUN, 0, 0);
		if (take(&ev, 30)) FAIL("a run without breakpoints stopped by itself (event %d)", ev.stop.kind);
		ask(round, "running");   /* answered at once, without a look at the target (the made-up one ends the test if it is looked at) */
		if (!take(&ev, 5000) || !is_answer(&ev, round, "running", true)) FAIL("an ask while the target runs is not answered as stale");
		asks += 1;
		double at = now();
		send(SESSION_HALT, 0, 0);
		if (!take(&ev, 5000) || ev.stop.kind != TARGET_HALT) FAIL("a halt did not stop the target");
		if (now() - at > 250) FAIL("a halt took %.0f ms", now() - at);
		worst = now() - at > worst ? now() - at : worst, halted += 1;
	}
	/* a halt the target refuses: the run goes on, the next halt stops it */
	send(SESSION_RUN, 0, 0);
	refuse = true;
	send(SESSION_HALT, 0, 0);
	if (take(&ev, 100)) FAIL("a refused halt stopped the run (event %d)", ev.stop.kind);
	send(SESSION_HALT, 0, 0);
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_HALT) FAIL("a halt after a refused one did not stop the target");
	/* hit count = 3: it stops at the third hit, and on from there at none (the first hit is 1, as Visual Studio counts) */
	send_two(0x403000, 0x404000, (SessionBreak){0, SESSION_EQUAL, 3}, "", "");
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_TRAP || ev.answer != 8 || memcmp(answered, (uint32_t[]){0, 3}, 8)) FAIL("hit count = 3 stopped at hit %u", ev.answer == 8 ? ((uint32_t *)answered)[1] : 0);
	send_two(0x403000, 0x404000, (SessionBreak){3, SESSION_EQUAL, 3}, "", "");
	if (take(&ev, 100)) FAIL("hit count = 3 stopped again (event %d)", ev.stop.kind);
	send(SESSION_HALT, 0, 0);
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_HALT || ev.answer != 8 || ((uint32_t *)answered)[1] <= 3) FAIL("the hits after hit count = 3 were not counted on");
	/* an address of no breakpoint (Run To Cursor's) stops, whatever breakpoint 0 says */
	struct { SessionCommand c; uint64_t at[2]; char more[2 + sizeof(SessionBreak) + 6]; } cursor = {{SESSION_RUN, ENGINE_RUN, 1, 2}, {0x403000, 0x405000}, {0, (char)SESSION_NONE}};
	memcpy(cursor.more + 2 + sizeof(SessionBreak), "two\0", 5);
	uint32_t looked = conditions;
	if (!queue_push(&s.commands, &cursor, sizeof cursor.c + sizeof cursor.at + 2 + sizeof(SessionBreak) + 5, false)) abort();
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_TRAP || ev.stop.addr != 0x405000 || conditions != looked || ev.answer != 4) FAIL("Run To Cursor's address went with breakpoint 0's condition (%u looks)", conditions - looked);
	/* the run's bounds (PR 244's review, S7, S8): one with 8 bytes an address is refused (the ask after it is answered,
	   nothing runs), and a record cut short is none, though the run before left one in its place in the engine's copy:
	   the breakpoint stops at its first hit, its condition not asked */
	struct { SessionCommand c; uint64_t at[2]; } eight = {{SESSION_RUN, ENGINE_RUN, 1, 2}, {0x403000, 0x405000}};
	if (!queue_push(&s.commands, &eight, sizeof eight, false)) abort();
	ask(80, "after");
	if (!take(&ev, 5000) || !is_answer(&ev, 80, "after", false)) FAIL("a run with 8 bytes an address was taken");
	struct { SessionCommand c; uint64_t at[2]; uint8_t of[2]; } cut = {{SESSION_RUN, ENGINE_RUN, 1, 2}, {0x403000, 0x405000}, {SESSION_NONE, 0}};
	if (!queue_push(&s.commands, &cut, sizeof cut.c + sizeof cut.at + sizeof cut.of, false)) abort();
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_TRAP || ev.stop.addr != 0x405000 || conditions != looked) FAIL("a record cut short was read (%u looks)", conditions - looked);
	/* a breakpoint that lets its thread pass in a loop that never waits long: an ask is answered (stale) and a halt is
	   taken all the same (reviews of PR 243 and 244: run_on() looks at the commands only when a wait times out, and this
	   target's waits never do; a quit is asked for in the same loop below) */
	hot = true;
	send_two(0x403000, 0x404000, (SessionBreak){0, SESSION_ALWAYS, 0}, "", "hot");
	uint32_t hotly = 0;
	while (hotly < 50 && take(&ev, 5000) && ev.said) hotly += 1;
	ask(79, "hot");
	while (take(&ev, 5000) && ev.said) hotly += 1;
	if (!is_answer(&ev, 79, "hot", true)) FAIL("an ask in a loop through a breakpoint passed is not answered, after %u messages", hotly);
	send(SESSION_HALT, 0, 0);
	while (take(&ev, 5000) && ev.said) hotly += 1;
	if (ev.said || ev.stop.kind != TARGET_HALT) FAIL("a halt was not taken in a loop through a breakpoint passed, after %u messages", hotly);
	hot = false, asks += 1;
	/* a breakpoint with a message does not stop: from its second hit on (hit count >= 2) it sends the message each time,
	   until a halt; then its hits come back, the first one's too */
	uint32_t said = 1;
	send_two(0x403000, 0x404000, (SessionBreak){0, SESSION_AT_LEAST, 2}, "", "seen {n}");
	while (said < 4 && take(&ev, 5000) && ev.said && ev.answer == 8 && !memcmp(answered, "seen {n}", 8)) said += 1;
	if (said < 4) FAIL("%u messages, then event %d", said - 1, ev.stop.kind);
	send(SESSION_HALT, 0, 0);
	while (take(&ev, 5000) && ev.said) said += 1;
	if (ev.said || ev.asked || ev.stop.kind != TARGET_HALT || ev.answer != 8 || memcmp(answered, (uint32_t[]){0, said}, 8)) FAIL("after %u messages, no halt with their count and the first hit's", said - 1);
	/* the program ends: nothing runs until it is opened again */
	send(SESSION_RUN, GONE, 0);
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_EXIT) FAIL("no event for the program's end");
	ask(78, "ended");
	if (!take(&ev, 5000) || !is_answer(&ev, 78, "ended", true)) FAIL("an ask after the program's end is not answered as stale");
	send(SESSION_RUN, 0x401000, 0), send(SESSION_OPEN, 0, "program");
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_MODULE) FAIL("the ended program ran, or did not open again");
	hot = true;   /* and a quit, in that loop too */
	send_two(0x403000, 0x404000, (SessionBreak){0, SESSION_ALWAYS, 0}, "", "hot"), send(SESSION_QUIT, 0, 0);
	while (take(&ev, 5000) && ev.said) hotly += 1;
	if (ev.said || ev.stop.kind != TARGET_HALT || ev.gone || !take(&ev, 5000) || !ev.gone || take(&ev, 30)) FAIL("a quit did not stop the run and end the thread");
	pthread_join(s.thread, 0);
	if (!raced || raced == races) FAIL("halts that won their race with a breakpoint: %u of %u", raced, races);
	if (!late || late == races) FAIL("asks that came after the stop they raced: %u of %u", late, races);
	printf("test_session: %u stops on a breakpoint, %u halts (and %u of %u that raced a breakpoint), longest halt %.1f ms; %u asks answered (%u of %u that raced a stop after it); hit counts =, >= and multiple of, %u messages that did not stop, a halt in a loop through a breakpoint after %u\n", trapped, halted, raced, races, worst, asks, late, races, said - 1, hotly);
	return 0;
}
