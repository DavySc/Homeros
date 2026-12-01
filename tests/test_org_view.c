/* The agenda buffer (src/org/view.c) through keys_input, as main.c feeds
   keys: SPC o a a over a ~/org with a subdirectory, a hidden one and a
   file of another extension shows org_agenda's text of the files in
   directory-files-recursively's order (the subdirectory's first); an open
   buffer's unsaved text counts; vd, f, b, . move the span; RET goes to the
   entry's line; :OrgAgenda t and m; q leaves. */
#define _GNU_SOURCE   /* memmem */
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
	for (; *s; s++) keys_input(e, *s == '\r' ? KEY_ENTER : (unsigned char)*s, s[1] != 0);
}
static void put(const char *path, const char *s)
{
	FILE *f = fopen(path, "w");
	CHECK(f && fputs(s, f) >= 0 && !fclose(f));
}
static char *text(Editor *e, size_t *n)
{
	static char b[1 << 16];
	*n = text_read(e->buf->text, 0, b, sizeof b);
	return b;
}
/* the buffer holds org_agenda's answer for files f */
static int shows(Editor *e, const OrgFile *f, int nf, int key, const char *match, long day)
{
	size_t len, lines, n;
	const OrgAt *at;
	const char *t = org_agenda(f, nf, key, match, day, date_now(), &len, &at, &lines);
	char *b = text(e, &n);
	return t && n == len && !memcmp(b, t, n);
}

int main(void)
{
	char home[] = "/tmp/org_viewXXXXXX", p[256];
	CHECK(mkdtemp(home));
	CHECK(!setenv("HOME", home, 1));
	long today = date_fdiv(date_now(), 1440), monday = today - (((today + 3) % 7 + 7) % 7);
	int y, m, d;
	date_civil(today, &y, &m, &d);
	char a[256], s[256];
	snprintf(a, sizeof a, "* TODO Pay rent :home:\nSCHEDULED: <%04d-%02d-%02d>\n", y, m, d);
	snprintf(s, sizeof s, "* NEXT Write report :work:\nDEADLINE: <%04d-%02d-%02d>\n", y, m, d);
	snprintf(p, sizeof p, "%s/org", home); CHECK(!mkdir(p, 0700));
	snprintf(p, sizeof p, "%s/org/sub", home); CHECK(!mkdir(p, 0700));
	snprintf(p, sizeof p, "%s/org/.hidden", home); CHECK(!mkdir(p, 0700));
	snprintf(p, sizeof p, "%s/org/a.org", home); put(p, a);
	snprintf(p, sizeof p, "%s/org/sub/s.org", home); put(p, s);
	snprintf(p, sizeof p, "%s/org/.hidden/h.org", home); put(p, s);
	snprintf(p, sizeof p, "%s/org/notes.txt", home); put(p, s);
	static Editor e;
	snprintf(p, sizeof p, "%s/scratch", home);
	CHECK(!core_open(&e, p));
	OrgFile f[2] = { { "s.org", s, strlen(s) }, { "a.org", a, strlen(a) } };

	feed(&e, " oaa");
	CHECK(e.buf->nomodifiable && shows(&e, f, 2, 'a', "", monday));
	CHECK(e.win->line == 1 + (size_t)(today - monday));   /* on today's line, as Org leaves point; no entries before today here */
	feed(&e, "vd");
	CHECK(shows(&e, f, 2, 'd', "", today));
	feed(&e, "f");
	CHECK(shows(&e, f, 2, 'd', "", today + 1));
	feed(&e, "bb");
	CHECK(shows(&e, f, 2, 'd', "", today - 1));
	feed(&e, ".");
	CHECK(shows(&e, f, 2, 'd', "", today));
	feed(&e, "vw");
	CHECK(shows(&e, f, 2, 'a', "", monday));
	feed(&e, "ff");
	CHECK(shows(&e, f, 2, 'a', "", monday + 14));

	/* RET on the deadline line: s.org at the entry's org-marker, the
	   deadline's timestamp */
	feed(&e, ".vd");
	size_t n, l = 0;
	char *b = text(&e, &n), *q = b;
	for (char *z; (z = memchr(q, '\n', b + n - q)) && !memmem(q, (size_t)(z - q), "Write report", 12); q = z + 1) l++;
	core_goto(&e, l, 0);
	feed(&e, "\r");
	CHECK(e.buf->path && strstr(e.buf->path, "sub/s.org") && e.win->line == 1 && e.win->col == 10);

	/* an open buffer's text, unsaved, is what the agenda reads */
	CHECK(!core_edit(&e, core_line_start(&e, 0) + 2, 0, "WAIT ", 5));
	feed(&e, ":OrgAgenda t\r");
	char s2[256];
	snprintf(s2, sizeof s2, "* WAIT NEXT Write report :work:\nDEADLINE: <%04d-%02d-%02d>\n", y, m, d);
	OrgFile g[2] = { { "s.org", s2, strlen(s2) }, { "a.org", a, strlen(a) } };
	CHECK(shows(&e, g, 2, 't', "", today));
	feed(&e, ":OrgAgenda m work\r");
	CHECK(shows(&e, g, 2, 'm', "work", today));
	feed(&e, "q");
	CHECK(!e.buf->nomodifiable);
	return 0;
}
