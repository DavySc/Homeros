/* p2 FILE KEYS...: opens FILE, makes its buffer 'nomodifiable' (as :make's,
   the SQL results', K's float and the others are), types each KEYS through
   keys_input and prints the state; alarm(5) names a hang. */
#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "keys.h"

static Editor e;
static const char *now = "";
static void hung(int s) { (void)s; printf("   HANG in %s\n", now); _exit(3); }

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	signal(SIGALRM, hung);
	CHECK(argc > 1 && !core_open(&e, argv[1]));
	e.rows = 24; e.cols = 80;
	e.buf->nomodifiable = 1;
	for (int i = 2; i < argc; i++) {
		e.msg[0] = 0;
		now = argv[i];
		alarm(5);
		for (const char *k = argv[i]; *k; k++) keys_input(&e, (unsigned char)*k, 0);
		alarm(0);
		printf("%-12s line=%zu of %zu col=%zu mode=%d mod=%d msg=[%s]\n", "", e.win->line, core_lines(&e), e.win->col, e.mode, core_modified(e.buf), e.msg);
	}
	return 0;
}
