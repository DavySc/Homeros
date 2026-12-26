/* Review of PR 339, second pass: loop_breakcheck runs every watch function,
   and the file manager's (tools_watch) reads its directory again at once.
   A directory that shrinks at the instant a command polls: the command goes
   on in a buffer that was replaced under it.  Copy to tests/ and run
   `make test TESTS=r339oil`: ASan must stay silent, the cursor in the text. */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "check.h"
#include "core.h"
#include "keys.h"
#include "loop.h"
#include "text.h"
#include "tools.h"

static Editor e;
static int polled;
static void sync_(void *ctx, int fd) { (void)ctx, (void)fd; polled = 1; }

static void type(const char *k)
{
	for (; *k; k++) keys_input(&e, (unsigned char)*k, 0), tools_moved(&e);
}

int main(void)
{
	static const char *const K[] = { "l", "5l", ">>", ">G", "gUU", "gUG", "~", "J", "VGJ", "gqq", "gqG", "==", "Vrx", "p", "P", "3p", "\x16jjp", "ix\x1b", "dd", "x", "/a\rn", "@a", ".", "G", "$" };
	int bad = 0, shrunk = 0;
	for (size_t i = 0; i < sizeof K / sizeof *K; i++)
		for (int j = 0; j < 6; j++) {
			char dir[] = "/tmp/r339oilXXXXXX", name[32];
			int fd[2];
			CHECK(mkdtemp(dir) && !chdir(dir) && !setenv("HOME", dir, 1) && !pipe(fd));
			for (int f = 0; f < 40; f++) {
				snprintf(name, sizeof name, "aa%02d b.txt", f);
				FILE *o = fopen(name, "w");
				CHECK(o && !fclose(o));
			}
			CHECK(!core_open(&e, "aa00 b.txt"));
			type(" e");
			CHECK(core_lines(&e) >= 40);
			type("qajq" "yy" "G");
			loop_once(0);
			/* the next poll is j calls away */
			CHECK(write(fd[1], "c", 1) == 1 && !loop_watch(fd[0], sync_, NULL));
			for (polled = 0; !polled;) loop_breakcheck();
			loop_unwatch(fd[0]);
			for (int k = 0; k < 31 - j; k++) loop_breakcheck();
			for (int f = 1; f < 40; f++) {
				snprintf(name, sizeof name, "aa%02d b.txt", f);
				CHECK(!unlink(name));
			}
			type(K[i]);
			size_t lines = core_lines(&e), l = e.win->line;
			if (lines < 40) shrunk++;   /* the list was read again inside the command */
			if (l >= lines || e.win->col > core_line_start(&e, l + 1) - core_line_start(&e, l)) {
				fprintf(stderr, "%s, poll %d calls in: cursor line %zu col %zu of %zu lines\n", K[i], j, l, e.win->col, lines);
				bad++;
			}
			type("\x1bgg");
			close(fd[0]), close(fd[1]);
			core_free(&e);
			CHECK(!chdir("/tmp"));
			char rm[64];
			snprintf(rm, sizeof rm, "rm -rf %s", dir);
			CHECK(!system(rm));
		}
	printf("test_r339oil: %zu commands with the directory shrinking under each poll: %d bad; the list was shorter right after the command in %d of %zu runs\n", sizeof K / sizeof *K, bad, shrunk, 6 * sizeof K / sizeof *K);
	return bad != 0;
}
