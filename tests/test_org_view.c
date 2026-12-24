/* The agenda buffer (src/org/view.c) through keys_input, as main.c feeds
   keys: SPC o a a over a ~/org with a subdirectory, a hidden one, a link to
   a directory, a file of another extension, one that cannot be read (a
   socket) and one named .ORG shows org_agenda's text of the files in
   directory-files-recursively's order (the subdirectory's first); an open
   buffer's unsaved text counts, DOS line ends do not; vd, vw, f, b, .
   move the span, and not in Visual mode; RET goes to the entry's line;
   :OrgAgenda t and m; q leaves; a refresh that cannot read ~/org empties
   the buffer. */
#define _GNU_SOURCE   /* memmem */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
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
	snprintf(p, sizeof p, "%s/org/C.ORG", home); put(p, "* TODO Upper :work:\r\n");   /* read, and read as LF */
	char ln[256];
	snprintf(ln, sizeof ln, "%s/org/link", home); CHECK(!symlink("sub", ln));   /* not followed */
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	snprintf(sa.sun_path, sizeof sa.sun_path, "%s/org/0s.org", home);   /* listed, cannot be read */
	int sock = socket(AF_UNIX, SOCK_STREAM, 0);
	CHECK(sock >= 0 && !bind(sock, (struct sockaddr *)&sa, sizeof sa));
	static Editor e;
	snprintf(p, sizeof p, "%s/scratch", home);
	CHECK(!core_open(&e, p));
	OrgFile f[3] = { { "s.org", s, strlen(s) }, { "C.ORG", "* TODO Upper :work:\n", 20 }, { "a.org", a, strlen(a) } };

	feed(&e, " oaa");
	CHECK(e.buf->nomodifiable && shows(&e, f, 3, 'a', "", monday));
	CHECK(e.win->line == 1 + (size_t)(today - monday));   /* on today's line, as Org leaves point; no entries before today here */
	feed(&e, "vd");
	CHECK(shows(&e, f, 3, 'd', "", today));
	feed(&e, "f");
	CHECK(shows(&e, f, 3, 'd', "", today + 1));
	feed(&e, "bb");
	CHECK(shows(&e, f, 3, 'd', "", today - 1));
	feed(&e, ".");
	CHECK(shows(&e, f, 3, 'd', "", today));
	feed(&e, "vw");
	CHECK(shows(&e, f, 3, 'a', "", monday));
	size_t l0 = e.win->line;   /* below the header: k could move */
	feed(&e, "vk");   /* org-agenda-view-mode-dispatch: any other key is "Invalid key", taken */
	CHECK(e.win->line == l0 && shows(&e, f, 3, 'a', "", monday));
	feed(&e, "ff");
	CHECK(shows(&e, f, 3, 'a', "", monday + 14));
	/* in Visual mode f is Vim's (org-agenda-mode-map is not asked) */
	feed(&e, "Vf");
	CHECK(e.ks.visual && shows(&e, f, 3, 'a', "", monday + 14));
	feed(&e, "\033\033");
	/* vw from a day outside this week: that day's week */
	feed(&e, ".vdffffffffvw");
	CHECK(shows(&e, f, 3, 'a', "", today + 8 - (((today + 8 + 3) % 7 + 7) % 7)));
	/* r keeps the cursor (this week, where today's line is not line 0); RET on a date line stays */
	feed(&e, ".");
	core_goto(&e, 0, 0);
	feed(&e, "r");
	CHECK(e.win->line == 0);
	core_goto(&e, 1, 0);
	feed(&e, "\r");
	CHECK(e.buf->nomodifiable && e.win->line == 1);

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
	OrgFile g[3] = { { "s.org", s2, strlen(s2) }, f[1], f[2] };
	CHECK(shows(&e, g, 3, 't', "", today));
	/* f in the TODO list is Vim's: fr finds an r */
	b = text(&e, &n), q = b, l = 0;
	for (char *z; (z = memchr(q, '\n', b + n - q)) && !memmem(q, (size_t)(z - q), "Write report", 12); q = z + 1) l++;
	core_goto(&e, l, 0);
	feed(&e, "fr");
	CHECK(e.win->line == l && e.win->col > 0);
	char lm[257] = "work|";   /* 256 bytes: A.match cannot hold them and the NUL */
	memset(lm + 5, 'x', 251), lm[256] = 0;
	CHECK(org_agenda_open(&e, 'm', lm) < 0 && strstr(e.msg, "too long"));   /* not cut to another match */
	feed(&e, ":OrgAgenda m work\r");
	CHECK(shows(&e, g, 3, 'm', "work", today));
	/* a refresh that cannot read ~/org empties the buffer: RET then
	   finds no entry */
	char o2[256];
	snprintf(p, sizeof p, "%s/org", home); snprintf(o2, sizeof o2, "%s/org2", home);
	CHECK(!rename(p, o2));
	feed(&e, "r");
	CHECK(e.buf->nomodifiable && (text(&e, &n), n == 0));
	feed(&e, "\r");
	CHECK(e.buf->nomodifiable && strstr(e.msg, "Not on an entry"));
	feed(&e, "q");
	CHECK(!e.buf->nomodifiable);
	return 0;
}
