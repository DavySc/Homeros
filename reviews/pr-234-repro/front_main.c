/* Review of PR 234: the new keys against the played engine (the head of
   tests/test_debug_front.c, up to its main, goes before this file: see
   front.sh).  Each case prints what the editor did. */
static void begin(Editor *e, const char *path)
{
	CHECK(t_debug_start(e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	printf("  first run of the session: count %u (0 wanted: no breakpoint is set)\n", (command(), got.c.count));
	stop(TARGET_BREAK, 0);
	command();
	stop(TARGET_STEP, 0);
	frame(path, 2);
}
int main(void)
{
	static Editor e;
	char dir[] = "/tmp/pr234XXXXXX", path[200];
	alarm(120);
	(void)sign, (void)redrawn, (void)cleared, (void)ran;
	CHECK(mkdtemp(dir) && !chdir(dir) && !system("printf 'a\\nb\\nc\\nd\\ne\\n' > f.c"));
	CHECK(!core_open(&e, "f.c"));
	snprintf(path, sizeof path, "%s/f.c", dir);

	printf("A. Run To Cursor, the program ends before the line; the next :Debug\n");
	begin(&e, path);
	core_goto(&e, 3, 0);
	CHECK(t_debug_key(&e, KEY_C_F10));
	places("f.c", 4, 0x5000);
	CHECK(command() == SESSION_RUN && got.c.count == 2);
	stop(TARGET_EXIT, 0);
	gone();
	CHECK(t_debug_start(&e, "prog.exe") == 0 && command() == SESSION_OPEN);
	stop(TARGET_MODULE, 0);
	CHECK(command() == SESSION_RUN);
	printf("  the new session's first run carries %u addresses", got.c.count);
	if (got.c.count) printf(", the first 0x%llx: the old cursor's line", (unsigned long long)*(const uint64_t *)more());
	printf("\n");
	stop(TARGET_BREAK, 0);
	CHECK(command() == SESSION_RUN);
	printf("  its second run carries %u\n", got.c.count);
	e.msg[0] = 0;
	event((SessionEvent){.stop = {.kind = TARGET_TRAP, .thread = 7, .addr = 0x5000}}, "", 0);
	frame(path, 4);
	printf("  a stop there: state %s, message '%s', line %zu\n", state == STOPPED ? "STOPPED" : "other", e.msg, e.win->line + 1);
	t_debug_key(&e, KEY_S_F5); gone();

	printf("B. Shift+F5 while the cursor's line is asked for\n");
	begin(&e, path);
	CHECK(t_debug_key(&e, KEY_C_F10));
	CHECK(t_debug_key(&e, KEY_S_F5) && state == ENDING);
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = CURSOR}, "", 0);
	printf("  after the answer (no code): state %s, message '%s'\n", state == ENDING ? "ENDING" : state == STOPPED ? "STOPPED" : "BUSY", e.msg);
	printf("  F10 now: %s\n", (t_debug_key(&e, KEY_F10), state == BUSY) ? "sends a step" : "nothing");
	state = ENDING; gone();
	while (command() != (uint32_t)-1) {}

	printf("C. Ctrl+Shift+F10 typed before the stop's frame is in, on a line without code\n");
	begin(&e, path);
	t_debug_key(&e, KEY_F10); command();
	core_goto(&e, 0, 0);
	stop(TARGET_STEP, 0);              /* the stop: the stack is asked for */
	CHECK(t_debug_key(&e, KEY_CS_F10));   /* the key, typed ahead */
	AskFrame f = {.addr = 0x1000, .line = 4};
	snprintf(f.file, sizeof f.file, "%s", path);
	stack(&f, 1);                      /* the frame's answer comes while the cursor's ask is out */
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = CURSOR}, "", 0);
	printf("  state %s, message '%s', cursor line %zu (4 wanted), stopped sign on line 4: %d (2 wanted), commands waiting: %s\n",
	       state == STOPPED ? "STOPPED" : "other", e.msg, e.win->line + 1, t_debug_sign(e.buf, 3), command() == (uint32_t)-1 ? "none" : "one");
	t_debug_key(&e, KEY_S_F5);
	while (command() != SESSION_QUIT) {}
	event((SessionEvent){.gone = true}, "", 0);
	looking = again = 0;   /* this played engine left C's look unanswered; the real one answers before it goes */

	printf("D. the same, refused by the engine (another function)\n");
	begin(&e, path);
	t_debug_key(&e, KEY_F10); command();
	core_goto(&e, 0, 0);
	stop(TARGET_STEP, 0);
	CHECK(t_debug_key(&e, KEY_CS_F10));
	stack(&f, 1);
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = CURSOR}, (uint64_t[]){0x9000}, 8);
	if (state == STOPPED) rows(0, LOCALS, (uint32_t)-1, NULL, NULL, 0, 0), rows(0, WATCH, (uint32_t)-1, NULL, NULL, 0, 0);   /* second pass: the frame is no longer dropped, so its look comes first */
	CHECK(command() == SESSION_ASK && ((const Ask *)more())->kind == ASK_GOTO);
	event((SessionEvent){.asked = true, .tag = GOTO}, "", 0);
	printf("  state %s, message '%s', cursor line %zu (4 wanted), stopped sign on line 4: %d (2 wanted)\n",
	       state == STOPPED ? "STOPPED" : "other", e.msg, e.win->line + 1, t_debug_sign(e.buf, 3));

	printf("E. Locals' answer comes while the cursor's ask is out (Ctrl+F10 on a line without code)\n");
	t_debug_key(&e, KEY_F10); command();
	stop(TARGET_STEP, 0);
	stack(&f, 1);
	CHECK(command() == SESSION_ASK);   /* Locals asked */
	const Ask *q = more();
	uint32_t tag = q->tag;
	CHECK(command() == SESSION_ASK);   /* Watch asked */
	core_goto(&e, 0, 0);
	CHECK(t_debug_key(&e, KEY_C_F10));
	static union { uint64_t a; char b[8 + sizeof(AskRow)]; } m;
	AskRow r = {.row.child = 1};
	snprintf(r.row.text, sizeof r.row.text, "total");
	m.a = 1; memcpy(m.b + 8, &r, sizeof r);
	event((SessionEvent){.asked = true, .tag = tag}, m.b, sizeof m.b);
	event((SessionEvent){.asked = true, .tag = WATCH}, &(uint64_t){0}, 8);
	CHECK(command() == SESSION_ASK);
	event((SessionEvent){.asked = true, .tag = CURSOR}, "", 0);
	printf("  state %s, message '%s', Locals shows total: %s, commands waiting: %s\n", state == STOPPED ? "STOPPED" : "other", e.msg,
	       shows(&e, "total", 0) ? "yes" : "NO", command() == (uint32_t)-1 ? "none" : "one");
	return 0;
}
