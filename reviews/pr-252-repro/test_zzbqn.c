/* review of PR 252: probes of BQN's session */
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "grid.h"
#include "repl.h"
#include "session.h"

int main(int argc, char **argv)
{
	const char *which = argc > 1 ? argv[1] : "";
	char dir[] = "/tmp/zzbqnXXXXXX";
	CHECK(mkdtemp(dir) && !chdir(dir));
	FILE *f;
	CHECK((f = fopen("t.bqn", "w")) && fputs("a←1+2\n", f) >= 0 && !fclose(f));
	if (!strcmp(which, "epipe")) {
		/* a BQN that answers the Run, then closes its input and lives on:
		   the next line's write fails while the process is still ours */
		CHECK(!mkdir("bin", 0755));
		CHECK((f = fopen("bin/BQN", "w")) && fputs("#!/bin/sh\nprintf '   '\nread a\nread b\nprintf '3\\n   \"\\342\\220\\204\"\\n   '\nexec 0<&-\nsleep 3\n", f) >= 0 && !fclose(f));
		CHECK(!chmod("bin/BQN", 0755));
		char path[4096]; snprintf(path, sizeof path, "%s/bin:%s", dir, getenv("PATH")); setenv("PATH", path, 1);
	}
	CHECK(!core_open(&e, "t.bqn"));
	if (!strcmp(which, "epipe")) {
		keys_input(&e, KEY_F5, 0);
		until("3\n   \n");
		for (int i = 0; i < 30; i++) loop_once(10);
		CHECK(!core_win_goto(&e, 'j', 1));
		keys_input(&e, 'A', 0);
		type("1+1\n");
		printf("first Enter: msg [%s]\n", e.msg);
		type("1+1\n");
		for (int i = 0; i < 30; i++) loop_once(10);
		printf("survived: shown [%s] msg [%s]\n", shown(), e.msg);
		return 0;
	}
	if (!strcmp(which, "early") || !strcmp(which, "early2")) {
		/* keys typed after F5 before the session's first prompt is there */
		CHECK((f = fopen("t.bqn", "w")) && fputs("a←6×7\n•Show a+1\nF←{𝕩+\"a\"}\n", f) >= 0 && !fclose(f));
		keys_input(&e, 'Z', 0); keys_input(&e, 0x1b, 0);
		CHECK(!core_edit_file(&e, "t.bqn", 1));
		keys_input(&e, KEY_F5, 0);
		if (which[5]) { for (int i = 0; i < 400 && !strstr(shown(), "43"); i++) loop_once(1); printf("at the keys: [%s]\n", shown()); }
		CHECK(!core_win_goto(&e, 'j', 1));
		type("GAa-2\n");
		for (int i = 0; i < 200; i++) loop_once(10);
		printf("shown [%s] msg [%s]\n", shown(), e.msg);
	} else if (!strcmp(which, "glyph")) {
		/* where PR 251 and 252 meet: the backslash keymap in the file and in the session */
		type("Go\\a\x1b");
		size_t n; const unsigned char *l = core_line(&e, core_lines(&e) - 1, &n);
		printf("in the file, backslash a gives [%.*s]\n", (int)n, l);
		type("u");
		keys_input(&e, KEY_F5, 0);
		until("3\n   \n");
		CHECK(!core_win_goto(&e, 'j', 1));
		type("GA1\\+2\n");
		for (int i = 0; i < 100; i++) loop_once(10);
		printf("in the session: [%s]\n", shown());
	} else if (!strcmp(which, "ahead")) {
		/* a second line typed while the first still runs */
		keys_input(&e, KEY_F5, 0);
		until("3\n   \n");
		CHECK(!core_win_goto(&e, 'j', 1));
		keys_input(&e, 'A', 0);
		type("•Delay 0.5\n");
		type("1+1\n");
		for (int i = 0; i < 200; i++) loop_once(10);
		printf("shown [%s]\n", shown());
		printf("idle now; Ctrl-C taken (ends CBQN): %d\n", repl_key(&e, KEY_CTRL_C));
		for (int i = 0; i < 50; i++) loop_once(10);
		printf("shown [%s]\n", shown());
	} else if (!strcmp(which, "first")) {
		/* the fresh process's prompt and the Run's output in one read: the
		   editor is busy 300 ms after F5 */
		keys_input(&e, KEY_F5, 0);
		usleep(300000);
		for (int i = 0; i < 200; i++) loop_once(10);
		printf("shown [%s]\n", shown());
		printf("idle now; Ctrl-C taken (ends CBQN): %d\n", repl_key(&e, KEY_CTRL_C));
	}
	return 0;
}
