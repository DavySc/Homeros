/* Second pass: a line with more places than half a queue message holds (front.sh front2_main.c).
   Ctrl+Shift+F10; the engine answers the cursor's line with n places. */
int main(int argc, char **argv)
{
	static Editor e;
	static uint64_t places_[8192];
	char dir[] = "/tmp/pr234XXXXXX", path[200];
	uint32_t n = argc > 1 ? (uint32_t)atoi(argv[1]) : 8184;   /* 8180: the most an answer holds */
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
	for (uint32_t i = 0; i < n; i++) places_[i] = 0x1000 + 16 * i;
	CHECK(t_debug_key(&e, KEY_CS_F10));
	CHECK(command() == SESSION_ASK);
	printf("the cursor's line answered with %u places\n", n);
	event((SessionEvent){.asked = true, .tag = CURSOR}, places_, 8 * n);
	uint32_t k = command();
	printf("the editor's next command: kind %u, %u bytes\n", k, got_n);
	return 0;
}
