/* Review of PR 243: a breakpoint whose condition says no at every turn of a
   hot loop (session.sh puts this main after tests/test_debug_session.c's
   head, with the pretend target made hot: it comes to its trap at every
   wait, as a loop's breakpoint does under a real target; the condition
   "never" always says no).  A halt, an ask and a quit sent while it runs:
   is any of them taken? */
int main(void)
{
	SessionEvent ev;
	struct { SessionCommand c; uint64_t at; char cond[8]; } m = {{.kind = SESSION_RUN, .how = ENGINE_RUN, .thread = 1, .count = 1}, 0x401000, "never"};
	alarm(60), (void)is_answer;
	fd = eventfd(0, EFD_NONBLOCK);
	session_start(&s, wake, 0);
	send(SESSION_OPEN, 0, "program");
	if (!take(&ev, 5000) || ev.stop.kind != TARGET_MODULE) return printf("no program\n"), 1;
	hot = 1;
	if (!queue_push(&s.commands, &m, sizeof m, false)) abort();
	usleep(300000);
	printf("the run is under way: the condition was looked at %u times in 0.3 s and said no each time\n", conditions);
	double at = now();
	send(SESSION_HALT, 0, 0);
	if (take(&ev, 5000)) printf("halt: taken after %.0f ms (kind %d)\n", now() - at, ev.stop.kind);
	else printf("halt: NOT taken in 5 s (the condition looked at %u times by now)\n", conditions);
	ask(5, "x");
	if (take(&ev, 5000)) printf("ask: answered\n"); else printf("ask: NOT answered in 5 s\n");
	send(SESSION_QUIT, 0, 0);
	at = now();
	while (take(&ev, 5000)) if (ev.gone) return printf("quit: the session ended after %.0f ms\n", now() - at), 0;
	printf("quit: the session has NOT ended 5 s after the quit (Shift+F5)\n");
	return 1;
}
