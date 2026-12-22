/* Review of PR 243: :Break if against the played engine (the head of
   tests/test_debug_front.c, up to its main, goes before this file: see
   front.sh).  CASE=A (default), B or C in the environment.
   A. F5, and before the breakpoint's answer is in, F9 takes the conditional
      breakpoint away: the answer reads its freed condition.
   B. F5, the first breakpoint's answer in (a line with 7270 places), then
      :Break if {255 bytes} on it, then the second's answer: the run is
      written with conditions its room was not counted for.
   C. F5, then F9 takes an unconditional breakpoint away before the answers:
      its places are sent with another breakpoint's condition. */
int main(void)
{
	static Editor e;
	static uint64_t many[8192];
	char dir[] = "/tmp/pr243XXXXXX", path[200], c = getenv("CASE") ? *getenv("CASE") : 'A';
	alarm(120);
	(void)sign, (void)redrawn, (void)cleared, (void)ran, (void)places, (void)shows, (void)gone;
	CHECK(mkdtemp(dir) && !chdir(dir) && !system("printf 'a\\nb\\nc\\nd\\ne\\n' > f.c"));
	CHECK(!core_open(&e, "f.c"));
	snprintf(path, sizeof path, "%s/f.c", dir);
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0); command();
	stop(TARGET_BREAK, 0); command();
	stop(TARGET_STEP, 0);
	frame(path, 2);
	if (c == 'A') {
		core_goto(&e, 3, 0);
		CHECK(t_debug_break(&e, "if i == 1") == 0);
		CHECK(t_debug_key(&e, KEY_F5));
		printf("A: F5 pressed, the breakpoint's ask is out; F9 on its line\n"), fflush(stdout);
		CHECK(t_debug_key(&e, KEY_F9));
		places("f.c", 4, 0x1000);
		printf("A: the run went with %u addresses\n", (command(), got.c.count));
	} else if (c == 'B') {
		char cond[300] = "if ";
		memset(cond + 3, 'x', 255);
		for (uint32_t i = 0; i < 7270; i++) many[i] = 0x1000 + 16 * i;
		core_goto(&e, 1, 0);
		CHECK(t_debug_key(&e, KEY_F9));
		core_goto(&e, 3, 0);
		CHECK(t_debug_key(&e, KEY_F9));
		CHECK(t_debug_key(&e, KEY_F5));
		CHECK(command() == SESSION_ASK);
		event((SessionEvent){.asked = true, .tag = 0}, many, 8 * 7270);
		printf("B: the first breakpoint's 7270 places are in (used %zu of %zu); :Break if {255 bytes} on it\n", used, sizeof run.m.at), fflush(stdout);
		core_goto(&e, 1, 0);
		CHECK(t_debug_break(&e, cond) == 0);
		CHECK(command() == SESSION_ASK);
		event((SessionEvent){.asked = true, .tag = 1}, many, 0);
		printf("B: the run went, %u bytes\n", (command(), got_n));
	} else {
		core_goto(&e, 1, 0);
		CHECK(t_debug_key(&e, KEY_F9));
		core_goto(&e, 3, 0);
		CHECK(t_debug_break(&e, "if i == 1") == 0);
		CHECK(t_debug_key(&e, KEY_F5));
		core_goto(&e, 1, 0);
		CHECK(t_debug_key(&e, KEY_F9));
		places("f.c", 2, 0x1000), places("f.c", 4, 0x2000);
		CHECK(command() == SESSION_RUN);
		const char *t = (const char *)more() + 8 * got.c.count;
		for (uint32_t i = 0; i < got.c.count; i++, t += strlen(t) + 1)
			printf("C: address 0x%llx goes with condition \"%s\"\n", (unsigned long long)((const uint64_t *)more())[i], t);
	}
	return 0;
}
