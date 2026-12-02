#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "date.h"
#include "keys.h"
#include "org.h"
static void feed(Editor *e, const char *s)
{
	for (; *s; s++) keys_input(e, *s == '\r' ? KEY_ENTER : *s == '\033' ? KEY_ESC : (unsigned char)*s, s[1] != 0);
}
static void put(const char *path, const char *s) { FILE *f = fopen(path, "w"); fputs(s, f); fclose(f); }
static void show(Editor *e, const char *what)
{
	static char b[1 << 16];
	size_t n = text_read(e->buf->text, 0, b, sizeof b - 1);
	b[n] = 0;
	char *nl = strchr(b, '\n'); 
	char *l2 = nl ? strchr(nl + 1, '\n') : NULL;
	printf("[%s] buf %d path=%s status=%s mode=%d nomod=%d line=%zu msg=%s\n  first: %.*s\n", what, e->buf->nr, e->buf->path ? e->buf->path : "-", e->buf->status ? e->buf->status : "-", e->mode, e->buf->nomodifiable, e->win->line, e->msg, (int)(l2 ? l2 - b : (long)n), b);
}
int main(int argc, char **argv)
{
	char home[] = "/tmp/zz_viewXXXXXX", p[256];
	int which = argc > 1 ? atoi(argv[1]) : 0;
	CHECK(mkdtemp(home));
	setenv("HOME", home, 1);
	long today = date_fdiv(date_now(), 1440);
	int y, m, d;
	date_civil(today, &y, &m, &d);
	char a[512];
	snprintf(a, sizeof a, "* TODO Pay rent :home:\nSCHEDULED: <%04d-%02d-%02d>\n* TODO far\nfiller filler filler\nfiller\nDEADLINE: <%04d-%02d-%02d>\n", y, m, d, y, m, d);
	snprintf(p, sizeof p, "%s/org", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/org/a.org", home); put(p, a);
	static Editor e;
	if (which == 0) {   /* command line and search typed in the week agenda */
		snprintf(p, sizeof p, "%s/scratch", home);
		CHECK(!core_open(&e, p));
		feed(&e, " oaa"); show(&e, "open");
		feed(&e, "/f"); show(&e, "after /f");
		feed(&e, "\033"); 
		feed(&e, ":b"); show(&e, "after :b");
		feed(&e, "\033");
		feed(&e, ":OrgAgenda t\r"); show(&e, "after :OrgAgenda t typed in the week agenda");
		feed(&e, ":OrgAgenda m home\r"); show(&e, "after :OrgAgenda m home typed in the todo list");
	}
	if (which == 1) {   /* unsaved text in an unnamed buffer */
		CHECK(!core_open(&e, NULL));
		feed(&e, "ihello\033"); show(&e, "typed");
		feed(&e, " oaa"); show(&e, "open");
		feed(&e, "q"); show(&e, "q");
	}
	if (which == 2) {   /* RET after the file shrank */
		snprintf(p, sizeof p, "%s/scratch", home);
		CHECK(!core_open(&e, p));
		feed(&e, " oat"); show(&e, "todo list");
		snprintf(p, sizeof p, "%s/org/a.org", home); put(p, "x\n");
		core_goto(&e, 4, 0); show(&e, "on last entry");
		feed(&e, "\r"); show(&e, "RET");
	}
	if (which == 3) {   /* bad arguments, missing ~/org */
		snprintf(p, sizeof p, "%s/scratch", home);
		CHECK(!core_open(&e, p));
		feed(&e, ":OrgAgenda\r"); show(&e, ":OrgAgenda");
		feed(&e, ":OrgAgenda x\r"); show(&e, ":OrgAgenda x");
		feed(&e, ":OrgAgenda m\r"); show(&e, ":OrgAgenda m");
		feed(&e, ":OrgAgenda mhome\r"); show(&e, ":OrgAgenda mhome");
		feed(&e, ":OrgAgenda m a||b\r"); show(&e, ":OrgAgenda m a||b");
		feed(&e, ":OrgAgenda t\r"); show(&e, ":OrgAgenda t");
		snprintf(p, sizeof p, "rm -rf %s/org", home); if (system(p)) return 1;
		feed(&e, "r"); show(&e, "r without ~/org");
		feed(&e, "\r"); show(&e, "RET after failed r");
		feed(&e, "q"); show(&e, "q");
		feed(&e, " oaa"); show(&e, "SPC o a a without ~/org");
	}
	if (which == 4) {   /* agenda in two windows, q, reopen; RET with TAB */
		snprintf(p, sizeof p, "%s/scratch", home);
		CHECK(!core_open(&e, p));
		feed(&e, " oat"); core_goto(&e, 3, 0);
		keys_input(&e, KEY_TAB, 0); show(&e, "TAB");
		feed(&e, " oat"); show(&e, "again from the file");
		feed(&e, ":bd\r"); show(&e, ":bd in agenda");
		feed(&e, " oat"); show(&e, "after bd");
		feed(&e, "ix\033"); show(&e, "insert in agenda");
		feed(&e, "dd"); show(&e, "dd in agenda");
		feed(&e, ":w\r"); show(&e, ":w in agenda");
	}
	if (which == 6) {
		snprintf(p, sizeof p, "%s/scratch", home);
		CHECK(!core_open(&e, p));
		feed(&e, " oaa"); show(&e, "open");
		feed(&e, "V"); feed(&e, "f"); show(&e, "V then f"); printf("visual=%d\n", e.ks.visual);
		feed(&e, "\033."); 
		feed(&e, "y"); feed(&e, "f"); show(&e, "y then f"); feed(&e, "\033\033.");
		feed(&e, "3"); feed(&e, "f"); show(&e, "3 then f"); feed(&e, "\033\033.");
		feed(&e, "\"a"); feed(&e, "b"); show(&e, "\"a then b");
	}
	if (which == 5) {   /* r fails, then RET on an entry line of the old view */
		snprintf(p, sizeof p, "%s/scratch", home);
		CHECK(!core_open(&e, p));
		feed(&e, " oat"); core_goto(&e, 3, 0);
		snprintf(p, sizeof p, "chmod 000 %s/org", home); if (system(p)) return 1;
		if (argc > 2) { snprintf(p, sizeof p, "rm -rf %s/org", home); if (system(p)) return 1; }
		feed(&e, "r"); show(&e, "r, ~/org gone");
		feed(&e, "\r"); show(&e, "RET on the old entry line");
	}
	return 0;
}
