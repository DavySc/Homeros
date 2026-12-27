/* requirements (design/FEATURES.md): F4.10 F4.16 */
/* :Ask and SPC a (tools.h) through a stand-in `rex` on PATH that keeps its
   arguments and its stdin, and ends as the test says: the lines, name and
   JSON it gets, what is never sent, and each of its ends as a message. */
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "lsp.h"
#include "tools.h"

static Editor e;

static void type(const char *s) { for (; *s; s++) keys_input(&e, (unsigned char)*s, 0); }

static void put(const char *name, const char *s)
{
	FILE *f = fopen(name, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}

/* types s; once rex is done its stdin is want and the message msg */
static void ask(const char *s, const char *want, const char *msg)
{
	char got[4096];
	unlink("in");
	type(s);
	core_changed = 0;
	for (int i = 0; i < 2000 && !*e.msg; i++) loop_once(10);
	CHECK(core_changed);
	FILE *f = fopen("in", "r");
	CHECK(f);
	got[fread(got, 1, sizeof got - 1, f)] = 0;
	fclose(f);
	if (strcmp(got, want)) fprintf(stderr, "got  %s\nwant %s\n", got, want);
	CHECK(!strcmp(got, want));
	if (strcmp(e.msg, msg)) fprintf(stderr, "message %s\n", e.msg);
	CHECK(!strcmp(e.msg, msg));
}

/* types s; nothing is sent and the message starts with msg */
static void no(const char *s, const char *msg)
{
	unlink("in");
	type(s);
	if (strncmp(e.msg, msg, strlen(msg))) fprintf(stderr, "message %s\n", e.msg);
	CHECK(!strncmp(e.msg, msg, strlen(msg)) && access("in", F_OK));
}

int main(void)
{
	char dir[] = "/tmp/tools_askXXXXXX", path[4096];
	CHECK(mkdtemp(dir) && !chdir(dir) && !mkdir("bin", 0700) && !mkdir("src", 0700) && !mkdir("homeros", 0700));
	snprintf(path, sizeof path, "%s/bin:%s", dir, getenv("PATH"));
	setenv("PATH", path, 1), setenv("XDG_CONFIG_HOME", dir, 1);
	unsetenv("REX_BLOCK");
	put("bin/rex", "#!/bin/sh\necho \"$*\" > args\ncat > tmp\nmv tmp in\ncat err >&2\nexec sh rc\n");
	CHECK(!chmod("bin/rex", 0700));
	put("err", ""), put("rc", "exit 0");
	put("src/a.c", "one \"1\"\n\ttwo\nthree\nfour\n");
	CHECK(!core_open(&e, "src/a.c"));

	no(":Ask why?\r", "Ask: Homeros is not running in Rex");
	setenv("REX_BLOCK", "b1", 1);

	/* the cursor's line, a range, the area, the file; the
	   question as typed, and rex's arguments without it */
	ask(" awhy?\r", "{\"question\":\"why?\",\"context\":\"src/a.c:1\\none \\\"1\\\"\\n\"}", "Asked Claude about src/a.c:1");
	CHECK(!system("test \"$(cat args)\" = 'do ask_agent --args -'"));
	ask(":.,2Ask $HOME `x` \"q\"\r", "{\"question\":\"$HOME `x` \\\"q\\\"\",\"context\":\"src/a.c:1-2\\none \\\"1\\\"\\n\\ttwo\\n\"}", "Asked Claude about src/a.c:1-2");
	ask("jvj aq\r", "{\"question\":\"q\",\"context\":\"src/a.c:2-3\\n\\ttwo\\nthree\\n\"}", "Asked Claude about src/a.c:2-3");
	CHECK(e.mode == MODE_NORMAL && !e.ks.visual);
	ask(":%Ask\r", "{\"question\":\"\",\"context\":\"src/a.c:1-4\\none \\\"1\\\"\\n\\ttwo\\nthree\\nfour\\n\"}", "Asked Claude about src/a.c:1-4");
	ask(":0Ask q\r", "{\"question\":\"q\",\"context\":\"src/a.c:1\\none \\\"1\\\"\\n\"}", "Asked Claude about src/a.c:1");
	no(":3,2Ask q\r", "E493"), no(":1,9Ask q\r", "E16"), no(":Asker\r", "E492"), no(":Ask!\r", "E492");

	/* changes not written, and characters that would be keys in Claude's
	   pane: Escape, Delete, C1's CSI; a line's end from CTRL-R in the
	   question is a blank */
	type("ggyj");
	put("src/c", "\x1b[201~\x7f\xc2\x9b\xc2\xa9\xc3\xa9x\n");
	CHECK(!core_edit_file(&e, "src/c", 1));
	type("$x");
	ask(" a\x12" "0?\r", "{\"question\":\"one \\\"1\\\"  two?\",\"context\":\"src/c:1 (unsaved changes)\\n[201~\xc2\xa9\xc3\xa9\\n\"}", "Asked Claude about src/c:1");

	/* a diagnostic goes with its own line only (Bombus's, in this process) */
	put("q.sql", "select 1\nSELECT 2\n");
	CHECK(!core_edit_file(&e, "q.sql", 1));
	int n;
	for (int i = 0; i < 200 && (lsp_diags(e.buf->lsp, &n), !n); i++) loop_once(10);
	const LspDiag *d = lsp_diags(e.buf->lsp, &n);
	char want[4096];
	CHECK(n == 1 && !strchr(d->msg, '"'));
	snprintf(want, sizeof want, "{\"question\":\"q\",\"context\":\"q.sql:2\\nline 2: info: %s\\nSELECT 2\\n\"}", d->msg);
	ask("G aq\r", want, "Asked Claude about q.sql:2");
	ask("gg aq\r", "{\"question\":\"q\",\"context\":\"q.sql:1\\nselect 1\\n\"}", "Asked Claude about q.sql:1");

	/* a buffer without a file: results; a file outside the directory */
	CHECK(!core_new(&e, 0));
	e.buf->status = "Results";
	ask(" aq\r", "{\"question\":\"q\",\"context\":\"Results:1\\n\\n\"}", "Asked Claude about Results:1");
	e.buf->status = NULL;
	CHECK(!chdir("src"));
	put("err", ""), put("rc", "exit 0");
	CHECK(!core_edit_file(&e, "../q.sql", 1));
	snprintf(want, sizeof want, "{\"question\":\"q\",\"context\":\"%s:1\\nselect 1\\n\"}", e.buf->full);
	snprintf(path, sizeof path, "Asked Claude about %s:1", e.buf->full);
	ask(" aq\r", want, path);
	CHECK(!chdir(".."));

	/* passwords and more than 100 KB stay here */
	put("homeros/sql", "db postgres localhost x user=me pass=secret\n");
	CHECK(!core_edit_file(&e, "homeros/sql", 1));
	no(" aq\r", "Ask: not sent, this file holds passwords");
	FILE *f = fopen("big", "w");
	CHECK(f && fprintf(f, "%099999d\nx\n", 0) == 100002 && !fclose(f));
	CHECK(!core_edit_file(&e, "big", 1));
	no(":%Ask q\r", "Ask: more than 100 KB");
	type(":1Ask q\r");
	CHECK(!strcmp(e.msg, ""));   /* 100,000 bytes go */
	no(":2Ask q\r", "Ask: still asking about big:1");
	for (*e.msg = 0; !*e.msg; ) loop_once(10);
	CHECK(!strcmp(e.msg, "Asked Claude about big:1"));

	/* rex's refusal in its words, one without words, no answer in time */
	put("err", "Claude is not running in the agent pane.\nmore\n"), put("rc", "exit 1");
	const char *two = "{\"question\":\"q\",\"context\":\"big:2\\nx\\n\"}";
	ask(":2Ask q\r", two, "Claude is not running in the agent pane.");
	put("err", ""), put("rc", "exit 4");
	ask(":2Ask q\r", two, "Ask: rex ended with exit code 4");
	put("err", "half"), put("rc", "exec sleep 60");
	long long t0 = loop_now();
	ask(":2Ask q\r", two, "Ask: no answer from Rex in 5 s. Look in Claude's pane before you ask again");
	CHECK(loop_now() - t0 < 10000000000);

	snprintf(path, sizeof path, "rm -rf %s", dir);
	CHECK(!system(path));
	core_free(&e);
	printf("test_tools_ask: ok\n");
	return 0;
}
