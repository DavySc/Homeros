/* PR 244 review, finding 1: Run To Cursor on a line with 4096 places while 64 breakpoints carry long conditions and
   messages: go() counts 9 * ahead + the breakpoints' records past sizeof run.m.at, the room of the first answer wraps
   and send_run() writes past `run` (ASan: global-buffer-overflow) or queue_push() asserts. */
int main(void)
{
	static Editor e;
	static uint64_t many[4096];
	char dir[] = "/tmp/debug_frontXXXXXX", path[200], text[300];
	(void)shows, (void)ran, (void)places, (void)cleared, (void)redrawn, (void)sign, (void)gone;
	alarm(300);
	CHECK(mkdtemp(dir) && !chdir(dir));
	CHECK(!system("seq 70 > g.c"));
	CHECK(!core_open(&e, "g.c"));
	snprintf(path, sizeof path, "%s/g.c", dir);
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	CHECK(command() == SESSION_RUN);
	stop(TARGET_BREAK, 0);
	CHECK(command() == SESSION_RUN);
	stop(TARGET_TRAP, 0);
	frame(path, 70);
	CHECK(state == STOPPED);
	int texts = getenv("TEXTS") ? atoi(getenv("TEXTS")) : 255;
	for (size_t l = 0; l < 64; l++) {
		core_goto(&e, l, 0);
		memset(text, 'x', sizeof text), memcpy(text, "if ", 3), text[3 + texts] = 0;
		CHECK(t_debug_break(&e, text) == 0);
		memcpy(text, "log ", 4);
		CHECK(t_debug_break(&e, text) == 0);
	}
	core_goto(&e, 66, 0);
	CHECK(t_debug_key(&e, KEY_C_F10) && command() == SESSION_ASK);
	for (uint32_t i = 0; i < 4096; i++) many[i] = 0x100000 + 16 * i;
	event((SessionEvent){.asked = true, .tag = CURSOR}, many, getenv("PLACES") ? 8 * (uint32_t)atoi(getenv("PLACES")) : sizeof many);
	for (int i = 0; i < 64; i++) {
		CHECK(command() == SESSION_ASK);
		event((SessionEvent){.asked = true, .tag = ((const Ask *)more())->tag}, (uint64_t[]){0x1000 + 0x100 * (uint64_t)i, 0x1040}, 16);
	}
	CHECK(command() == SESSION_RUN);
	printf("the run: %u addresses, %u bytes (the most a command has: %u)\n", got.c.count, got_n, (unsigned)QUEUE_BYTES - 4);
	return 0;
}
