/* PR 244 review: messages (events with `said`) while the user is busy elsewhere, and what a message costs the editor.
   Prints what it finds; nothing here is a CHECK of a wanted behaviour but the first few. */
#include <time.h>
static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static int wins(const Editor *e) { int n = 0; for (const Win *w = e->wins; w; w = w->next) n++; return n; }
static void say(const char *t) { event((SessionEvent){.said = true}, t, (uint32_t)strlen(t)); }
int main(void)
{
	static Editor e;
	char dir[] = "/tmp/debug_frontXXXXXX", path[200];
	(void)shows, (void)ran, (void)places, (void)cleared, (void)redrawn, (void)sign, (void)gone, (void)frame;
	alarm(300);
	CHECK(mkdtemp(dir) && !chdir(dir));
	CHECK(!system("seq 70 > g.c"));
	CHECK(!core_open(&e, "g.c"));
	snprintf(path, sizeof path, "%s/g.c", dir);
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	CHECK(command() == SESSION_RUN);
	stop(TARGET_BREAK, 0);
	CHECK(command() == SESSION_RUN && state == BUSY);
	/* A: the first message shows Output below; the cursor stays in the code */
	const Win *code = e.win;
	say("one");
	printf("A: %d windows, cursor in the code %d, Output holds one line %d\n", wins(&e), e.win == code, holds(&e, out, "one\n", 1));
	/* B: a message while typing in insert mode */
	keys_feed(&e, 'i', 0), keys_feed(&e, 'X', 0);
	say("two");
	keys_feed(&e, 'Y', 0);
	char b[8];
	b[text_read(e.buf->text, 0, b, 3)] = 0;
	printf("B: insert mode kept %d, the code's text starts \"%s\", cursor in the code %d\n", e.mode == MODE_INSERT, b, e.win == code);
	keys_feed(&e, KEY_ESC, 0);
	/* C: a message while a command line is being typed */
	keys_feed(&e, ':', 0), keys_feed(&e, 'e', 0);
	say("three");
	printf("C: command-line mode kept %d, msg \"%s\"\n", e.mode == MODE_CMDLINE, e.msg);
	keys_feed(&e, KEY_ESC, 0);
	/* D: Output's window closed by the user; the next message */
	CHECK(!core_win_goto(&e, 'j', 1) && e.buf->nr == out);
	keys_feed(&e, ':', 0), keys_feed(&e, 'q', 0), keys_feed(&e, KEY_ENTER, 0);
	printf("D: after :q in Output %d windows", wins(&e));
	say("four");
	printf(", after the next message %d (cursor in the code %d)\n", wins(&e), e.win == code);
	/* E: an empty message, first in an empty Output (a new session empties it) */
	/* F: what a message costs: N of 40 bytes, one loop turn each */
	for (int round = 0; round < 3; round++) {
		int n = 20000;
		double t0 = ms();
		for (int i = 0; i < n; i++) say("iteration 12345 of the loop, x is 67890");
		double t1 = ms();
		printf("F: %d messages in %.0f ms (%.1f us each), Output now %zu bytes\n", n, t1 - t0, (t1 - t0) * 1e3 / n, text_len(core_buf_find(&e, out)->text));
	}
	/* G: 1500 messages queued before the editor takes any (a full queue): one turn of woke() takes them all */
	static union { uint64_t align[8]; SessionEvent ev; char b[sizeof(SessionEvent) + 8]; } m;
	m.ev = (SessionEvent){.said = true, .answer = 3}, memcpy(m.b + sizeof(SessionEvent), "abc", 3);
	int q = 0;
	while (queue_push(&s.events, &m, (uint32_t)sizeof(SessionEvent) + 3, false)) q++;
	double t0 = ms();
	CHECK(loop_once(1000) == 0);
	printf("G: %d queued messages taken in one turn, %.1f ms\n", q, ms() - t0);
	return 0;
}
