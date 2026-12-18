/* requirements (design/FEATURES.md): F5.7 */
/* BQN's session when CBQN stops reading its input but lives on (a
   stand-in BQN on PATH answers the Run, closes its input and sleeps): the
   next line's write fails, which is said, and nothing waits after it. */
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "repl.h"
#include "session.h"

int main(void)
{
	char dir[] = "/tmp/bqnpipeXXXXXX", path[4096];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("bin", 0755));
	FILE *f = fopen("bin/BQN", "w");
	CHECK(f && fputs("#!/bin/sh\nprintf '   '\nread a\nread b\nprintf '3\\n   \"\\342\\220\\204\"\\n   '\nexec 0<&-\nsleep 3\n", f) >= 0 && !fclose(f));
	CHECK(!chmod("bin/BQN", 0755) && (f = fopen("t.bqn", "w")) && fputs("a\xe2\x86\x90" "1+2\n", f) >= 0 && !fclose(f));
	snprintf(path, sizeof path, "%s/bin:%s", dir, getenv("PATH"));
	CHECK(!setenv("PATH", path, 1) && !core_open(&e, "t.bqn"));
	keys_input(&e, KEY_F5, 0);
	until("3\n   \n");
	for (int i = 0; i < 30; i++) loop_once(10);   /* its input closed */
	CHECK(!core_win_goto(&e, 'j', 1));
	type("A1+1\n");
	CHECK(!strcmp(e.msg, "BQN: the process is gone"));
	type("1+1\n");
	CHECK(!strcmp(e.msg, "BQN: the process is gone"));
	repl_free();
	printf("test_bqn_pipe: a write CBQN no longer reads is said, nothing waits\n");
	return 0;
}
