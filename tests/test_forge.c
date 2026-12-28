/* requirements (design/FEATURES.md): F4.19 */
/* Package 17's GitHub and Azure DevOps part (src/git/forge.h) without the
   two sites: what a remote names, answers as curl gives them, the inbox
   from tests/fuzz_forge's answers, and page.c on the loop with a curl of
   our own first in PATH, which keeps each config it is given and answers
   from a file.  Every name and number is made up. */
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "git.h"
#include "loop.h"
#include "../src/git/gitint.h"
#include "../src/git/forge.h"

/* freed memory is used again at once, as in the editor Davy has: a page can
   stand where a closed one stood */
const char *__asan_default_options(void);
const char *__asan_default_options(void) { return "quarantine_size_mb=0:thread_local_quarantine_size_kb=0"; }

static char tmp[PATH_MAX];
static Editor e;

static void sh(const char *fmt, ...)
{
	char c[4096];
	va_list ap;
	va_start(ap, fmt);
	int n = snprintf(c, sizeof c, "cd '%s' && ", tmp);
	vsnprintf(c + n, sizeof c - (size_t)n, fmt, ap);
	va_end(ap);
	CHECK(!system(c));
}

static Str slurp(const char *path)
{
	Str s = { 0 };
	char b[4096];
	FILE *f = fopen(path, "r");
	for (size_t n; f && (n = fread(b, 1, sizeof b, f)); ) CHECK(!str_add(&s, b, n));
	if (f) fclose(f);
	CHECK(!str_add(&s, "", 0));
	return s;
}

static Str kept(const char *name) { char p[PATH_MAX + 32]; snprintf(p, sizeof p, "%s/%s", tmp, name); return slurp(p); }

/* --- the site --- */

static void sites(void)
{
	static const struct { const char *remote, *web; int az; } t[] = {
		{ "https://github.com/acme/ledger.git", "https://github.com/acme/ledger", 0 },
		{ "https://sam:secret@github.com/acme/ledger/", "https://github.com/acme/ledger", 0 },
		{ "git@github.com:acme/ledger.git", "https://github.com/acme/ledger", 0 },
		{ "ssh://git@github.com/acme/ledger", "https://github.com/acme/ledger", 0 },
		{ "https://acme@dev.azure.com/acme/My%20Web/_git/ledger", "https://dev.azure.com/acme/My%20Web/_git/ledger", 1 },
		{ "https://dev.azure.com/acme/_git/ledger", "https://dev.azure.com/acme/ledger/_git/ledger", 1 },
		{ "git@ssh.dev.azure.com:v3/acme/web/ledger", "https://dev.azure.com/acme/web/_git/ledger", 1 },
		{ "https://acme.visualstudio.com/DefaultCollection/web/_git/ledger", "https://dev.azure.com/acme/web/_git/ledger", 1 },
		{ "https://acme.visualstudio.com/_git/ledger", "https://dev.azure.com/acme/ledger/_git/ledger", 1 },
		{ "https://gitlab.com/acme/ledger.git", NULL, 0 }, { "https://github.com/acme", NULL, 0 },
		{ "https://github.com.evil.example/acme/ledger", NULL, 0 }, { "https://github.com/acme/ledger/x", NULL, 0 },
		{ "https://github.com/acme/led\"ger", NULL, 0 }, { "https://github.com/acme/led\nger", NULL, 0 },
		{ "https://github.com/acme/led ger", NULL, 0 }, { "https://evil.example/x@github.com/acme/ledger", NULL, 0 },
		{ "https://visualstudio.com.evil.example/web/_git/ledger", NULL, 0 }, { "git@evil.example:v3/acme/web/ledger", NULL, 0 },
		{ "/srv/ledger", NULL, 0 }, { "", NULL, 0 } };
	for (size_t i = 0; i < sizeof t / sizeof *t; i++) {
		Site s;
		int r = forge_site(t[i].remote, &s);
		if (r != (t[i].web ? 0 : -1) || (!r && (strcmp(s.web, t[i].web) || s.az != t[i].az))) {
			fprintf(stderr, "%s is %s\n", t[i].remote, r ? "no site" : s.web);
			exit(1);
		}
	}
}

/* --- answers --- */

static Page *page(const Screen *s, long long id, int az)
{
	Page *p = calloc(1, sizeof *p);
	CHECK(p);
	*p = (Page){ .s = s, .id = id, .now = 1800000000, .branch = "main" };
	CHECK(!forge_site(az ? "https://dev.azure.com/acme/web/_git/ledger" : "https://github.com/acme/ledger", &p->site));
	return p;
}

static const char *what(int kind) { (void)kind; return "It"; }

static void answers(void)
{
	Page *p = page(&inbox_screen, 0, 0);
	page_ask(p, 1, 7, NULL, "https://x.example/%s", "a\"b\noutput = c");
	page_ask(p, 1, 8, NULL, "https://x.example/2");
	page_ask(p, 2, 0, "{\"a\":\"b\\n\"}", "https://x.example/3");
	CHECK(!strcmp(p->run[0].cfg.s, "url = \"https://x.example/a\\\"b\\noutput = c\"\nurl = \"https://x.example/2\"\n"));
	CHECK(!strcmp(p->run[1].cfg.s, "url = \"https://x.example/3\"\nheader = \"Content-Type: application/json\"\ndata-raw = \"{\\\"a\\\":\\\"b\\\\n\\\"}\"\n"));
	Ask *a = &p->run[0];
	CHECK(!str_addz(&a->out, "{\"t\":\"<div>one &amp; <b>two</b></div><div>three &lt;4</div>\",\"n\":23456789012,\"at\":\"2026-12-24T10:39:00Z\",\"l\":[{\"x\":1},{\"x\":null}]}\x1e" "200\n"));
	CHECK(!str_addz(&a->out, "\x1e" "000\n") && !str_addz(&a->err, "curl: (6) Could not resolve host"));
	CHECK(!page_answers(p, a) && p->ndoc == 2);
	/* a log that writes marks of its own does not answer the next question */
	strcpy(p->mark, "0123abcd");
	Ask log = { .n = 2, .q = { { .kind = 5, .text = 1 }, { .kind = 6 } } };
	CHECK(!str_addz(&log.out, "a\x1e" "200\n{\"ok\":1}\x1e" "0123abce200\n\x1e" "0123abcd200\n{\"ok\":2}\x1e" "0123abcd200\n") && !page_answers(p, &log));
	CHECK(page_raw(p, 5, 0)->s.n == 27 && !strcmp(page_str(p, page_doc(p, 6, 0), doc_at(page_doc(p, 6, 0), 0, "ok")), "2"));
	str_free(&log.out);
	CHECK(page_no_login(401) && page_no_login(302) && page_no_login(203) && !page_no_login(200) && !page_no_login(403));
	const Doc *d = page_doc(p, 1, 7);
	CHECK(d && !page_doc(p, 1, 8) && !p->doc[1].code && strstr(p->doc[1].s.s, "resolve"));
	CHECK(!strcmp(page_html(p, d, doc_at(d, 0, "t")), "one & two\nthree <4"));
	CHECK(page_id(p, d, doc_at(d, 0, "n")) == 23456789012 && page_id(p, d, doc_at(d, 0, "none")) == -1);
	CHECK(page_time(p, d, doc_at(d, 0, "at")) == 1798108740);
	CHECK(!strcmp(page_str(p, d, doc_at(d, 0, "l.0.x")), "1") && !*page_str(p, d, doc_at(d, 0, "l.1.x")) && doc_at(d, 0, "l.2.x") < 0);
	/* wrapped between words, never wider than asked; a word longer than the line is cut */
	View v = { 0 };
	view_clear(&v);
	CHECK(sec_open(&v, T_STATUS, NULL, 0, 0) == 0);
	page_text(p, &v, 0, "one two three\n\nabcdefghijkl m", 8);
	sec_close(&v);
	CHECK(!sec_render(&v));
	if (strcmp(v.text.s, "one two\nthree\n\nabcdefgh\nijkl m\n")) { fprintf(stderr, "wrapped as:\n%s", v.text.s); exit(1); }
	/* a byte that is no text is four wide (<82>): it ends all the same */
	view_clear(&v);
	CHECK(sec_open(&v, T_STATUS, NULL, 0, 0) == 0);
	page_text(p, &v, 0, "\x82\x82 a", 3);
	sec_close(&v);
	CHECK(!sec_render(&v) && !strcmp(v.text.s, "\x82\x82\na\n"));
	/* a right end wider than the line leaves a third for what comes before it */
	view_clear(&v);
	CHECK(sec_open(&v, T_STATUS, NULL, 0, 0) == 0);
	putz(&p->r, 0, "a title");
	page_right(p, "0123456789abcdefghij", "\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1\1", 20, 15);
	page_line(p, &v);
	/* more questions than a round has room for are named */
	for (int i = p->run[0].n; i < NASK + 2; i++) page_ask(p, 1, i, NULL, "https://x.example/%d", i);
	page_failed(p, &v, what);
	sec_close(&v);
	CHECK(!sec_render(&v));
	if (strncmp(v.text.s, "a ti\xe2\x80\xa6  01234567\n", 17) || !strstr(v.text.s, "\n2 more not read: too many questions at once\n")) { fprintf(stderr, "shown as:\n%s", v.text.s); exit(1); }
	view_free(&v);
	page_free(p);
	/* numbered entities are their characters, what a browser never shows is out */
	p = page(&inbox_screen, 0, 1);
	Ask html = { .n = 1, .q = { { .kind = 1 } } };
	CHECK(!str_addz(&html.out, "{\"t\":\"<style>p{a:b}</style>it&#8217;s&#x27; &#xD800;&#7;&#;<script>x()\"}\x1e" "200\n") && !page_answers(p, &html));
	const char *t = page_html(p, page_doc(p, 1, 0), 1 + 1);
	if (strcmp(t, "it\xe2\x80\x99s' \xef\xbf\xbd &#;")) { fprintf(stderr, "html as: %s\n", t); exit(1); }
	str_free(&html.out);
	page_free(p);
}

/* --- the screens from the two sites' answers --- */

/* screen s of item id shows want, in this order, from the answers in file
   seed.  "@ADDRESS": where the browser goes from the line of the one before;
   "~TEXT": it is not after the one before.  The text stays in seen */
static View seen;
static void shows(const Screen *screen, const char *seed, long long id, int az, const char *const *want)
{
	Page *p = page(screen, id, az);
	Str s = slurp(seed);
	CHECK(s.n > 2);
	p->sub = 7;                        /* a log's */
	const char *at = s.s + 2;
	for (int round = 0, asked = 1; asked; round++) {
		for (int i = 0; i < NRUN; i++) p->run[i].n = p->run[i].git = 0, p->run[i].cfg.n = 0, p->run[i].out.n = 0;
		p->s->ask(p, round);
		CHECK(!p->run[0].cfg.n || !strstr(p->run[0].cfg.s, "a&b"));   /* a branch in a query */
		asked = 0;
		for (int i = 0; i < NRUN; i++) {
			for (int k = 0; k < p->run[i].n; k++) {
				const char *z = strchr(at, 0x1e);
				CHECK(z && (z = strchr(z, '\n')));
				CHECK(!str_add(&p->run[i].out, at, (size_t)(z + 1 - at)));
				at = z + 1;
			}
			asked += p->run[i].n;
			CHECK(!page_answers(p, &p->run[i]));
		}
	}
	CHECK(!*at);                       /* as many questions as the seed has answers */
	view_clear(&seen);
	CHECK(sec_open(&seen, T_STATUS, NULL, 0, 0) == 0);
	p->s->view(p, &seen, 80);
	sec_close(&seen);
	CHECK(!sec_render(&seen));
	const char *l = seen.text.s;
	for (int i = 0; i < seen.nsec; i++) CHECK(!p->s->key(NULL, p, &seen, i, 'z'));   /* no key of its own */
	for (; *want; want++) {
		if (**want == '@') {
			Str u = { 0 };
			size_t n = 0;
			for (const char *c = seen.text.s; c < l; c++) n += *c == '\n';
			p->s->url(p, &seen, sec_at(&seen, seen.vis[n]), &u);
			if (strcmp(u.n ? u.s : "", *want + 1)) { fprintf(stderr, "%s: line %zu opens %s, not %s\n", seed, n + 1, u.n ? u.s : "nothing", *want + 1); exit(1); }
			str_free(&u);
			continue;
		}
		const char *f = strstr(l, *want + (**want == '~'));
		if (**want == '~') {
			if (f) { fprintf(stderr, "%s: \"%s\" in\n%s", seed, *want + 1, seen.text.s); exit(1); }
			continue;
		}
		if (!f) { fprintf(stderr, "%s: no \"%s\" after what came before in\n%s", seed, *want, seen.text.s); exit(1); }
		l = f;
	}
	str_free(&s);
	page_free(p);
}

/* what stands behind the bytes of text, all the same */
static int behind(const char *text)
{
	const char *l = strstr(seen.text.s, text);
	CHECK(l && seen.bg.n == seen.text.n);
	const char *b = seen.bg.s + (l - seen.text.s);
	for (size_t i = 1; i < strlen(text); i++) CHECK(b[i] == *b);
	return (unsigned char)*b;
}

static void pulls(void)
{
	shows(&pr_screen, "tests/fuzz_forge/pr-github", 412, 0, (const char *const[]){ "Batch the ledger import  #412", "anna, 2 days ago\n",
		"○ draft    ✗ conflicts with its target    ✓ build passed    ✗ piet wants changes\n",
		"○ 1 approval to go    ○ 4 comments open", "import-batches → main\n", "Description\n", "\nOf 500 rows.\n",
		"Comments  3\n", "Good idea.", "Looks right.", "on line 7 of gone.sql", "resolved", "Files  0 of 2 read\n",
		/* no line of the new text any more, or none the diff shows: under the file's name */
		"○ import.sql", "+4 -3\n", "outdated", "Name this better.", "on line 12", "And here?", "CREATE PROC dbo.import\n",
		" 9998    DECLARE", " 9999  - WHILE 1 = 1\n", "It never ended.", "10000  - ", " 9999  + WHILE @n", "What happens when", "Nothing.",
		"10000  + ", "10001    BEGIN\n", "10002  - ", "10002  + ", "○ old name.txt -> notes.txt  renamed", "+1 -1\n", "    1  - one\n",
		"No newline at end of file\n", "    1  + two\n", NULL });
	/* the words that changed, whole characters; not where a line became two */
	CHECK(behind(" 9999  + WHILE ") == FACE_DIFF_ADD_BG && behind("@n < @total") == FACE_DIFF_ADD_WORD);
	CHECK(behind(" 9999  - WHILE ") == FACE_DIFF_DELETE_BG && behind("1 = 1") == FACE_DIFF_DELETE_WORD);
	CHECK(behind("é") == FACE_DIFF_DELETE_WORD && behind("è") == FACE_DIFF_ADD_WORD && behind("SELECT 'caf") == FACE_DIFF_DELETE_BG);
	CHECK(behind("DELETE TOP (500)\n") == FACE_DIFF_ADD_BG);
	CHECK(behind("10001    BEGIN\n") == FACE_NONE && behind("Nothing.   ") == FACE_NORMAL_FLOAT);
	/* the language's own colours on both sides */
	CHECK(seen.face.s[strstr(seen.text.s, "WHILE 1") - seen.text.s] == seen.face.s[strstr(seen.text.s, "WHILE @n") - seen.text.s]
	      && seen.face.s[strstr(seen.text.s, "WHILE 1") - seen.text.s] != FACE_NONE);
	/* no iteration to ask the comments for: they come as they were made */
	shows(&pr_screen, "tests/fuzz_forge/pr-azure", 412, 1, (const char *const[]){ "~Gone", "~voted", "~Comments  ", "Batch the ledger import  !412", "Anna, 2 days ago\n",
		"✗ Eva waits for changes    ✗ Work item linking    ◐ build running\n", "○ 1 approval to go    ○ 2 comments open",
		"import-batches → main\n", "Batches of 500 rows.\n", "Files  0 of 2 read\n", " 9999  - WHILE 1 = 1\n", "It never ended.", " 9999  + WHILE @n",
		"What happens when", "○ old name.txt -> notes.txt", "resolved", NULL });
	/* no colours for a file of over 256 KB, nor for any once 1 MB has them:
	   0.sql is large, the last of the six others is past the megabyte */
	Str s = slurp("tests/fuzz_forge/pr-github");
	s.n -= strlen("\x1e" "200\n");
	for (int f = 0; f < 7; f++) {
		int n = f ? 14000 : 20000;
		CHECK(!str_addf(&s, "diff --git %d.sql %d.sql\nindex 1111111..2222222 100644\n--- %d.sql\n+++ %d.sql\n@@ -0,0 +1,%d @@\n", f, f, f, f, n));
		for (int i = 0; i < n; i++) CHECK(!str_addf(&s, "+SELECT 123456%d\n", f));
	}
	CHECK(!str_addz(&s, "\x1e" "200\n"));
	char big[] = "/tmp/hgforgeXXXXXX";
	int fd = mkstemp(big);
	CHECK(fd >= 0 && write(fd, s.s, s.n) == (ssize_t)s.n && !close(fd));
	str_free(&s);
	shows(&pr_screen, big, 412, 0, (const char *const[]){ "SELECT 1234560", "SELECT 1234561", "SELECT 1234566", NULL });
	for (int f = 0; f < 7; f++) {
		char t[] = { "SELECT 123456?" };
		t[13] = (char)('0' + f);
		CHECK((seen.face.s[strstr(seen.text.s, t) - seen.text.s] == FACE_NONE) == (f == 0 || f == 6));
	}
	unlink(big);
}

/* --- on the loop --- */

static int nthen, code, renewed;
static void then(Editor *ed, Page *p, const Doc *d)
{
	CHECK(ed == &e);
	nthen++;
	code = d->code;
	renewed = p->renew;
	if (nthen == 1) CHECK(d->nt && !strcmp(page_str(p, d, doc_at(d, 0, "ok")), "yes"));
	page_again(ed, p);
}

/* answer n of our curl; its status */
static void answer(int n, const char *text, int status) { sh("printf '%s\\036%d\\n' > a%d", text, status, n); }

/* the screen's buffer */
static int on = S_INBOX;
static Aux *scr(void)
{
	Aux *a = git_repos ? git_repos->aux : NULL;
	while (a && a->type != T_PAGE + on) a = a->next;
	return a;
}

static void idle(void)
{
	for (int i = 0; i < 1000; i++) {
		CHECK(loop_once(10) == 0);
		const Aux *a = scr();
		if (a && a->page && !a->reading && a->page->send.pid < 0 && !git_repos->busy) return;
	}
	CHECK(!"never read");
}

static char wrote[256];
static void keep(Editor *ed, Page *p, const char *text) { CHECK(ed == &e && p == scr()->page); snprintf(wrote, sizeof wrote, "%s", text); }

static void type(const char *keys) { while (*keys) CHECK(git_key(&e, *keys++)); }

static int windows(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; return n; }

/* a text below the page: ZZ gives it and keeps its file until the site has
   it, ZQ drops it, a page gone meanwhile leaves it to be sent later */
static void writing(void)
{
	Page *p = scr()->page;
	git_repos->own = git_repos->busy = 1;   /* a fetch runs: the page's keys do not wait for it */
	CHECK(!git_hold(&e, 's') && !git_hold(&e, 'j'));
	Aux *a = scr();
	int t = a->type;
	a->type = T_PREVIEW;   /* nor do the keys in a page's preview */
	CHECK(!git_hold(&e, 'j'));
	a->type = t;
	git_repos->own = git_repos->busy = 0;
	CHECK(!git_key(&e, 'z') && !git_key(&e, 'f') && git_key(&e, 's'));   /* Vim's, or no key here */
	CHECK(windows() == 2 && page_here(&e, &inbox_screen) == p && !page_write(&e, p, "comment-7", "Hello", keep));
	CHECK(!strcmp(e.msg, "Your text: Z Z to send, Z Q to drop"));
	CHECK(windows() == 3 && !page_here(&e, &inbox_screen) && page_writing() && page_write(&e, p, "x", "", keep) < 0);
	core_resize(&e, 0, 7, 1);          /* a height given it by hand is the next text's too (F1.10) */
	type("ZZ");
	CHECK(windows() == 2 && page_here(&e, &inbox_screen) == p && !strcmp(wrote, "Hello"));
	Str d = kept("repo/.git/homeros-comment-7.md");
	CHECK(!strcmp(d.s, "Hello\n") || !strcmp(d.s, "Hello"));
	str_free(&d);
	*wrote = 0;
	CHECK(!page_write(&e, p, "comment-7", "Another", keep));   /* the one not sent is there again */
	CHECK(strstr(e.msg, "not sent yet") && e.win->h == 7);
	type("ZZ");
	CHECK(!strcmp(wrote, "Hello"));
	page_draft_done(p, "comment-7");
	*wrote = 0;
	CHECK(!page_write(&e, p, "comment-7", "Third", keep));
	type("ZQ");
	sh("! ls repo/.git/homeros-* 2> /dev/null");
	CHECK(!*wrote && windows() == 2);
	CHECK(!page_write(&e, p, "comment-7", "Fourth", keep));
	p->id = 8;
	type("ZZ");
	p->id = 0;
	CHECK(!*wrote && strstr(e.msg, "Not sent"));
	page_draft_done(p, "comment-7");
}

static int count(const char *in, const char *what) { int n = 0; while ((in = strstr(in, what))) n++, in++; return n; }

/* a screen with one question of each kind */
static char got[512];
static const char *to;
static void one_ask(Page *p, int round)
{
	if (round) return;
	page_text_ask(p, 91, 0, "https://api.github.com/log");
	page_git(p, 92, 0, "printf 'a\\036200\\n%s' \"$1\"", "$(b)", NULL);
}
static void one_view(Page *p, View *v, int w)
{
	(void)w;
	putz(&p->r, 0, "one");
	page_line(p, v);
	snprintf(got, sizeof got, "%s|%s", page_raw(p, 91, 0)->s.s, page_raw(p, 92, 0)->s.s);
}
static void one_url(Page *p, const View *v, int i, Str *o) { (void)p; (void)v; (void)i; CHECK(!str_addz(o, to)); }
static const char *one_hint(Page *p, const View *v, int i) { (void)p; (void)v; (void)i; return ""; }

/* curl k takes the page's own mark, stays s seconds before its answer and z after */
static void slow(int k, const char *s, const char *z) { sh("echo %s > b%d; echo %s > w%d", s, k, z, k); }

static void kinds(int k)
{
	Screen one = inbox_screen;
	one.ask = one_ask; one.view = one_view; one.url = one_url; one.hint = one_hint; one.preview = NULL;
	answer(k, "log", 200);
	scr()->page->s = &one;
	page_again(&e, scr()->page);
	idle();
	CHECK(!strcmp(got, "log|a\x1e" "200\n$(b)"));
	Str c;
	char f[16];
	snprintf(f, sizeof f, "c%d", k);
	c = kept(f);
	CHECK(strstr(c.s, "\nlocation\nproto-redir = \"=https\"\n"));
	str_free(&c);
	/* Enter opens a page of the web, nothing else */
	to = "file:///etc/hosts";
	page_browse(&e, scr(), 0);
	CHECK(!strcmp(e.msg, "Cannot open file:///etc/hosts"));
	scr()->page->s = &inbox_screen;
}

/* item 0's answer is in the pipe when item 7 is opened in its place */
static void replaced(int k)
{
	sh("sed 's/Faster month close/OLD PAGE/' read > a%d && cp read a%d", k, k + 1);
	slow(k, "0", "5"); slow(k + 1, "0.5", "0");
	page_again(&e, scr()->page);
	usleep(300000);
	CHECK(!page_open(&e, git_repos, S_INBOX, 7, 0));
	idle();
	CHECK(scr()->page->id == 7 && strstr(scr()->v.text.s, "Faster month close") && !strstr(scr()->v.text.s, "OLD PAGE"));
}

/* origin moves to the other site: GitHub's login does not go there */
static void moved(void)
{
	sh("rm d* && cd repo && git remote set-url origin https://dev.azure.com/acme/web/_git/ledger");
	CHECK(!page_open(&e, git_repos, S_INBOX, 0, 0));
	idle();
	sh("! grep Bearer d* && grep -q '^user = \"sam:made-up-' d* && ! grep location d*");
}

static int curls(void) { Str s = kept("n"); int n = atoi(s.s); str_free(&s); return n; }
static void run(int ms) { for (long long z = loop_now() + ms * 1000000ll; loop_now() < z; ) CHECK(loop_once(10) == 0); }
/* what the screen says in a while, by itself */
static void says(const char *what)
{
	for (int i = 0; i < 500 && !strstr(scr()->v.text.s, what); i++) run(20);
	CHECK(strstr(scr()->v.text.s, what));
}

/* a running build is read again by itself (Every.tla): while a window shows
   it, the cursor there or not, and not beside a change being sent */
static void every(const char *seed)
{
	sh("tail -c +3 '%s/tests/fuzz_forge/build-running' > again; git -C repo remote set-url origin https://github.com/acme/ledger.git", seed);
	page_second = 10;
	CHECK(!page_open(&e, git_repos, S_BUILD, 405, 0));
	on = S_BUILD;
	/* the first reading ends with the cursor in another window */
	CHECK(!core_split(&e, 0, 0) && !core_edit_file(&e, "repo/f.txt", 0));
	int n = curls();
	says("Running on fix/a&b");
	for (int i = 0; i < 500 && curls() < n + 5; i++) run(20);
	CHECK(curls() >= n + 5);
	CHECK(!core_close(&e, 0));
	/* the site gone for a while: the page says so and comes back by itself */
	sh("mv again was; printf '{\"message\":\"Gone\"}\\036404\\n%%.0s' 1 2 > again");
	says("not read: Gone");
	sh("mv was again");
	says("Running on");
	/* a login turned down: Git, which may ask you, is asked no more */
	sh("mv again was; printf '{}\\036401\\n%%.0s' 1 2 > again");
	says("not read:");
	Str l = kept("logins");
	run(500);
	Str l2 = kept("logins");
	CHECK(strstr(scr()->v.text.s, "not read:") && !strcmp(l.s, l2.s));
	str_free(&l); str_free(&l2);
	sh("mv was again");
	page_again(&e, scr()->page);
	idle();
	while (scr()->reading) run(10);
	sh("touch slow");
	CHECK(!page_send(&e, scr()->page, then, "POST", NULL, "{}", "https://api.github.com/x/9"));
	run(500);
	CHECK(!scr()->reading && scr()->page->send.pid >= 0);
	sh("rm slow");
	idle();
	type("q");
	run(300);
	n = curls();
	run(500);
	CHECK(curls() == n);

	/* Azure DevOps runs the stages that failed again; none known, nothing is
	   said to run.  A build that ended is not read again by itself */
	sh("git -C repo remote set-url origin https://dev.azure.com/acme/web/_git/ledger");
	answer(n + 1, "{\"status\":\"completed\",\"result\":\"failed\"}\\0362" "00\\n{\"records\":[]}", 200);
	answer(n + 2, "{\"value\":[]}\\0362" "00\\n{\"value\":[]}", 200);
	CHECK(!page_open(&e, git_repos, S_BUILD, 90, 0));
	idle();
	run(300);
	CHECK(strstr(scr()->v.text.s, "Failed on") && curls() == n + 2);
	type("ry");
	CHECK(strstr(e.msg, "No stage of this build") && scr()->page->send.pid < 0 && !scr()->reading);
	/* one that passed has nothing to run again */
	answer(n + 3, "{\"status\":\"completed\",\"result\":\"succeeded\"}\\0362" "00\\n{\"records\":[]}", 200);
	page_again(&e, scr()->page);
	idle();
	*e.msg = 0;
	type("r");
	CHECK(strstr(scr()->v.text.s, "Passed on") && !*e.msg);
}

static void on_loop(void)
{
	setenv("GIT_CONFIG_GLOBAL", "/dev/null", 1); setenv("GIT_CONFIG_NOSYSTEM", "1", 1);
	unsetenv("GIT_TERMINAL_PROMPT");
	snprintf(tmp, sizeof tmp, "%s/hgforgeXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	CHECK(mkdtemp(tmp));
	char path[PATH_MAX * 2], seed[PATH_MAX];
	CHECK(getcwd(seed, sizeof seed));
	/* our curl: run k keeps its config as c<k> and answers with a<k>;
	   d<its process> is the same, as some run beside each other */
	sh("mkdir bin repo && echo 0 > n && echo 0 > logins && printf '%%s\\n' '#!/bin/sh' 'cd \"%s\"' 'k=$(($(cat n) + 1)); echo $k > n.$$; mv n.$$ n'"
	   " 'echo \"$@\" >> args; tee d$$ > c$k; m=$(sed -n \"s/^write-out = .\\x1e\\([0-9a-f]*\\)%%.*/\\1/p\" c$k)'"
	   " 'while [ -f slow ]; do sleep 0.01; done; f=a$k; [ -f $f ] || f=again'"
	   " '[ -f b$k ] && sleep $(cat b$k); sed \"s/\\x1e/&$m/\" $f; [ -f w$k ] && exec sleep $(cat w$k)' > bin/curl && chmod +x bin/curl", tmp);
	snprintf(path, sizeof path, "%s/bin:%s", tmp, getenv("PATH"));
	setenv("PATH", path, 1);
	sh("tail -c +3 '%s/tests/fuzz_forge/inbox-github' > read", seed);
	sh("cd repo && git init -q -b main && git remote add origin https://github.com/acme/ledger.git && git remote set-url --push origin https://dev.azure.com/acme/web/_git/ledger && echo x > f.txt"
	   " && git config credential.helper '!f() { cat > /dev/null; [ x$(git config credential.azreposUseLegacyClientId) = xtrue ] && [ x$GIT_TERMINAL_PROMPT = x0 ] || exit 1; k=$(($(cat ../logins) + 1)); echo $k > ../logins; echo username=sam; echo password=made-up-$k; }; f'");
	snprintf(path, sizeof path, "%s/repo/f.txt", tmp);
	CHECK(core_open(&e, path) == 0);
	e.rows = 40; e.cols = 100;
	git_editor(&e);

	sh("cp read a1");
	CHECK(git_leader(&e, 'g', 'i') == 0);
	idle();
	CHECK(strstr(scr()->v.text.s, "Faster month close"));
	Str c = kept("c1"), a = kept("args");
	CHECK(count(c.s, "header = \"Authorization: Bearer made-up-1\"\n") == 1 && !strcmp(a.s, "-K -\n"));
	str_free(&c); str_free(&a);

	writing();

	/* a change goes with the kept login, and the page is read after it */
	answer(2, "{\"ok\":\"yes\"}", 200);
	sh("cp read a3");
	Page *was = scr()->page;
	CHECK(!page_send(&e, was, then, "PATCH", "application/json-patch+json", "[\"a\"]", "https://api.github.com/x/%d", 5));
	CHECK(page_send(&e, was, then, "PATCH", NULL, NULL, "https://api.github.com/x/6") < 0);   /* one at a time */
	idle();
	CHECK(nthen == 1 && code == 200 && !renewed && scr()->page != was);
	c = kept("c2");
	CHECK(strstr(c.s, "Bearer made-up-1") && strstr(c.s, "url = \"https://api.github.com/x/5\"\nrequest = \"PATCH\"\n"
	      "header = \"Content-Type: application/json-patch+json\"\ndata-raw = \"[\\\"a\\\"]\"\n"));
	str_free(&c);

	/* a login that ended: the change once more with a new one, then the
	   site's word is final */
	answer(4, "{}", 401); answer(5, "{}", 200); sh("cp read a6");
	CHECK(!page_send(&e, scr()->page, then, "POST", NULL, "{}", "https://api.github.com/x/7"));
	idle();
	CHECK(nthen == 2 && code == 200 && renewed == 2);
	c = kept("c4"); a = kept("c5");
	CHECK(strstr(c.s, "Bearer made-up-1") && strstr(a.s, "Bearer made-up-2") && strstr(a.s, "x/7") && strstr(a.s, "request = \"POST\""));
	str_free(&c); str_free(&a);
	answer(7, "{}", 401); answer(8, "{}", 401); sh("cp read a9");
	CHECK(!page_send(&e, scr()->page, then, "POST", NULL, "{}", "https://api.github.com/x/8"));
	idle();
	CHECK(nthen == 3 && code == 401);

	/* the same on reading, once */
	answer(10, "{}", 401); sh("cp read a11");
	page_again(&e, scr()->page);
	idle();
	CHECK(strstr(scr()->v.text.s, "Faster month close"));
	answer(12, "{\"message\":\"No\"}", 401); answer(13, "{\"message\":\"No\"}", 401);
	page_again(&e, scr()->page);
	idle();
	CHECK(strstr(scr()->v.text.s, "The inbox was not read: No"));

	/* q closes the second window and goes back to the file, whose screen
	   opens again */
	type("q");
	CHECK(windows() == 1 && !strcmp(strrchr(e.buf->path, '/'), "/f.txt"));
	sh("cp read a14");
	CHECK(git_leader(&e, 'g', 'i') == 0 && windows() == 2);
	idle();

	kinds(15);
	replaced(16);

	/* closed while it reads and sends: the ends come to no page (ASan) */
	answer(18, "{}", 200);
	page_again(&e, scr()->page);
	page_gone(scr());
	for (int i = 0; i < 20; i++) CHECK(loop_once(5) == 0);
	c = kept("n");
	CHECK(atoi(c.s) <= 18);
	str_free(&c);
	moved();
	every(seed);

	/* a branch is checked out also when a file changed a moment ago: Git
	   itself keeps what would be lost */
	while (git_repos->busy || git_repos->dirty) CHECK(loop_once(10) == 0);
	sh("echo y > repo/new.txt");
	git_check_out(git_repos, "refs/heads/x", "-f");
	CHECK(git_repos->own);
	while (git_repos->own) CHECK(loop_once(10) == 0);
	CHECK(strstr(e.msg, "not a valid branch name"));
	/* the login is nowhere but in what our curl kept */
	sh("! grep -rq made-up- args repo/f.txt $(ls -d repo/.git/* | grep -v config)");
	git_free();
	core_free(&e);
	sh("rm -rf '%s'", tmp);
}

int main(void)
{
	alarm(60);   /* a planted loop that never ends fails instead of holding its shard */
	sites();
	answers();
	shows(&inbox_screen, "tests/fuzz_forge/inbox-github", 0, 0, (const char *const[]){ "Needs you  2\n",
		"  \xe2\x97\x8b Batch the ledger import", "#412\n", "  \xe2\x97\x8b Why twice?", "piet asks  #405\n", "You are working on  1\n", "  \xe2\x97\x90 Faster month close", "build running  #405\n",
		"Waits for others  1\n", "  \xe2\x97\x8b Retry on deadlock", "piet, build failed  #409\n", "Next up  1\n", "  \xe2\x97\x8b Import from the bank", "Builds\n",
		"  \xe2\x9c\x97 main", NULL });
	shows(&inbox_screen, "tests/fuzz_forge/inbox-azure", 0, 1, (const char *const[]){ "Needs you  3\n", "Anna waits ", "!412\n", "Why twice?", "Piet asks  !405\n", "Can we leave out", "Anna asks  #1799\n",
		"You are working on  3\n", "Faster month close", "!405\n", "Export per customer", "User Story  #1799\n", "    \xe2\x97\x90 Write the export view", "Task  #1801\n",
		"Bug  #1834\n", "Waits for others  1\n", "Piet, build failed  !409\n", "Next up  1\n", "User Story  #1790\n", "Builds\n", "\xe2\x9c\x97 main", NULL });
	pulls();
	shows(&story_screen, "tests/fuzz_forge/story-github", 399, 0, (const char *const[]){ "Import from the bank  #399", "\xe2\x97\x90 Open\n", "Feature, you, January", "Less typing  ",
		"#390\n\nEvery morning, before anyone starts.\n\nSub-issues  1 of 2 done\n",
		"  \xe2\x9c\x93 Parse the file", "anna  #400\n", "  \xe2\x97\x8b Match the invoices", "nobody yet  #401\n\nCode\n",
		"  \xe2\x97\x90 Faster month close", "\xe2\x97\x90 build   \xe2\x9c\x97 changes asked  #405\n", "@https://github.com/acme/ledger/pull/405", "  \xe2\x97\x90 Try the bank's test server", "\xe2\x9c\x93 build   draft  #406\n",
		"  \xe2\x9c\x93 Read the bank's file", "@", "merged  another repository\n",
		"\nComments  3\nanna  3 days ago\nCan you start this week?\n\nsam  1 day ago\nYes, with the *largest* bank.\n\nstale  1 hour ago\nNo news\n", NULL });
	shows(&story_screen, "tests/fuzz_forge/story-azure", 1799, 1, (const char *const[]){ "Export per customer  #1799", "\xe2\x97\x90 Active\n", "User Story, you, 5 points, Sprint 26", "Customer reporting  #1702\n",
		"\nAnna  asks you, 1 day ago\nCan we leave out closed customers?\n\nAs a bookkeeper I want one file per customer & month.\n\nAcceptance criteria\n"
		"- One file per customer\n- 10,000 rows in 5 seconds, `<b>` and all\n\nTasks  1 of 3 done\n",
		"  \xe2\x9c\x93 Add the export view", "@https://dev.azure.com/acme/web/_workitems/edit/1811", "Anna  #1811\n", "  \xe2\x97\x90 Write the export view", "you  #1801\n", "  \xe2\x97\x8b Test with 10,000 rows", "nobody yet  #1813\n\nCode\n",
		"  \xe2\x97\x90 Batch the ledger import", "\xe2\x9c\x93 build   \xe2\x9c\x93 1 approved  !412\n", "  \xe2\x97\x90 Export in one query", "@https://dev.azure.com/acme/web/_git/ledger/pullrequest/413", "\xe2\x9c\x97 changes asked  !413\n",
		"  \xe2\x9c\x93 Customer numbers", "@https://dev.azure.com/acme/web/_git/shared/pullrequest/77", "merged  !77\n", "Export by hand", "closed  !78\n",
		"\nHistory\n  Anna moved it to Active, gave it to Sam", "2 days ago\n  Piet planned it in Sprint 26", "3 days ago\n  Piet renamed it", "~moved it to New", "\n\nComments  2\nAnna  4 days ago\nWhich format?\n\nSam  3 days ago\nIt is **a CSV file**.\n", "@https://dev.azure.com/acme/web/_workitems/edit/1799", NULL });
	/* your own word is the last; the project's own iteration is no sprint */
	shows(&story_screen, "tests/fuzz_forge/story-azure-task", 1801, 1, (const char *const[]){ "Write the export view  #1801", "Task, you ", "~asks you", "Export per customer  #1799\n",
		"Comments  1\nSam  1 day ago\nThe view is there.\n", NULL });
	/* nobody asks you about what is not yours; a feature's parts are no tasks */
	shows(&story_screen, "tests/fuzz_forge/story-azure-feature", 1702, 1, (const char *const[]){ "Customer reporting  #1702", "Feature, nobody yet\n", "~asks you",
		"Parts  0 of 1 done\n  \xe2\x97\x90 Export per customer", "Comments  1\nAnna  1 day ago\nWho takes this?\n", NULL });
	/* a build: the commits, each error once with its code, the steps when they ran */
	shows(&build_screen, "tests/fuzz_forge/build-github", 405, 0, (const char *const[]){ "~Build the manual", "\xe2\x9c\x97 3 errors on fix/a&b ", "took 10 minutes",
		"Broke with  2 ", "last passed 4 weeks ago", "  0123456 Close the month faster ", "Anna, ", "  89abcde  ", "Piet, ", "Errors  3\n",
		"  \xe2\x9c\x97 error: 'totl' undeclared ", " src/git/forge.h:4\n", "        3  three;\n        4  four;\n", "  \xe2\x9c\x97 CHECK(total == 3) failed ", " src/git/build.c:12\n  \xe2\x9c\x97 error ", " Makefile:1\n        1  all: here\n",
		"Steps\n", "  \xe2\x9c\x93 docs ", "5:30", "  \xe2\x9c\x97 tests ", "    \xe2\x9c\x93 Check out ", " \xe2\x94\x81 ", "0:05\n",
		"    \xe2\x9c\x97 Run make test ", " \xe2\x94\x81\xe2\x94\x81", "5:15\n", "      Upload\n", NULL });
	shows(&build_screen, "tests/fuzz_forge/build-github-plain", 405, 0, (const char *const[]){ "~    one", "\xe2\x9c\x97 Failed on ", "No earlier build of this branch passed",
		"  \xe2\x9c\x97 Process completed with exit code 2.\n    two\n    three\n    four\n", "Steps\n  \xe2\x9c\x97 Run make test", NULL });
	shows(&build_screen, "tests/fuzz_forge/build-github-many", 405, 0, (const char *const[]){ "~no 41", "\xe2\x9c\x97 42 errors on ", "no 40", "The others are in the browser", NULL });
	shows(&build_screen, "tests/fuzz_forge/build-azure", 405, 1, (const char *const[]){ "~totl", "\xe2\x9c\x97 2 tests failed on !405 ", "nightly, ", "the same commit passed before", "Failed tests  2\n",
		"  \xe2\x9c\x97 Totals round up ", " src/git/forge.h:4\n", "        4  four;  ", "Expected 3, got 2\n", "  \xe2\x9c\x97 No place\n    Timed out\n",
		"  \xe2\x9c\x97 Test: Linux ", "9:40\n", "    \xe2\x9c\x93 Compile ", "3:00\n", "    \xe2\x9c\x97 Test the ledger ", "5:00\n", "    Test: Windows", NULL });
	shows(&build_screen, "tests/fuzz_forge/build-azure-many", 405, 1, (const char *const[]){ "\xe2\x9c\x97 40+ tests failed on !405 ", "T39", "The others are in the browser", NULL });
	shows(&build_screen, "tests/fuzz_forge/build-running", 405, 0, (const char *const[]){ "~took", "\xe2\x97\x90 Running on fix/a&b ", "Steps\n", "  \xe2\x97\x90 Run make test ", "  \xe2\x97\x8b Upload\n", NULL });
	shows(&log_screen, "tests/fuzz_forge/log-github", 405, 0, (const char *const[]){ "~2026-12-24T", "Run make test\nmake    test\n/home/runner/", "\nProcess completed with exit code 2.\n", NULL });
	view_free(&seen);
	on_loop();
	puts("test_forge: ok");
	return 0;
}
