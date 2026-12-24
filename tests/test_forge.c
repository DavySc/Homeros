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

static Page *page(int az)
{
	Page *p = calloc(1, sizeof *p);
	CHECK(p);
	*p = (Page){ .s = &inbox_screen, .now = 1800000000, .branch = "main" };
	CHECK(!forge_site(az ? "https://dev.azure.com/acme/web/_git/ledger" : "https://github.com/acme/ledger", &p->site));
	return p;
}

static const char *what(int kind) { (void)kind; return "It"; }

static void answers(void)
{
	Page *p = page(0);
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
	p = page(1);
	Ask html = { .n = 1, .q = { { .kind = 1 } } };
	CHECK(!str_addz(&html.out, "{\"t\":\"<style>p{a:b}</style>it&#8217;s&#x27; &#xD800;&#7;&#;<script>x()\"}\x1e" "200\n") && !page_answers(p, &html));
	const char *t = page_html(p, page_doc(p, 1, 0), 1 + 1);
	if (strcmp(t, "it\xe2\x80\x99s' \xef\xbf\xbd &#;")) { fprintf(stderr, "html as: %s\n", t); exit(1); }
	str_free(&html.out);
	page_free(p);
}

/* --- the screens from the two sites' answers --- */

/* the screen that file seed names shows want in this order, each after the
   one before; not a line with one of no */
static void screen(const char *seed, int az, const char *const *want, const char *no)
{
	Page *p = page(az);
	Str s = slurp(seed);
	CHECK(s.n > 2);
	p->s = forge_screens[(*s.s & 127) % NSCREEN];
	p->id = 405; p->sub = 7;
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
	View v = { 0 };
	view_clear(&v);
	CHECK(sec_open(&v, T_STATUS, NULL, 0, 0) == 0);
	p->s->view(p, &v, 80);
	sec_close(&v);
	CHECK(!sec_render(&v));
	const char *l = v.text.s;
	for (; *want; want++) {
		const char *f = strstr(l, *want);
		if (!f) { fprintf(stderr, "%s: no \"%s\" after what came before in\n%s", seed, *want, v.text.s); exit(1); }
		l = f;
	}
	if (no && strstr(v.text.s, no)) { fprintf(stderr, "%s: \"%s\" in\n%s", seed, no, v.text.s); exit(1); }
	view_free(&v);
	str_free(&s);
	page_free(p);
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
	CHECK(!git_key(&e, 'z') && !git_key(&e, 'f') && git_key(&e, 's'));   /* Vim's, or no key here */
	CHECK(windows() == 2 && page_here(&e, &inbox_screen) == p && !page_write(&e, p, "comment-7", "Hello", keep));
	CHECK(!strcmp(e.msg, "Your text: Z Z to send, Z Q to drop"));
	CHECK(windows() == 3 && !page_here(&e, &inbox_screen) && page_writing() && page_write(&e, p, "x", "", keep) < 0);
	type("ZZ");
	CHECK(windows() == 2 && page_here(&e, &inbox_screen) == p && !strcmp(wrote, "Hello"));
	Str d = kept("repo/.git/homeros-comment-7.md");
	CHECK(!strcmp(d.s, "Hello\n") || !strcmp(d.s, "Hello"));
	str_free(&d);
	*wrote = 0;
	CHECK(!page_write(&e, p, "comment-7", "Another", keep));   /* the one not sent is there again */
	CHECK(strstr(e.msg, "not sent yet"));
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
	/* the login is nowhere but in what our curl kept */
	sh("! grep -rq made-up- args repo/f.txt $(ls -d repo/.git/* | grep -v config)");
	git_free();
	core_free(&e);
	sh("rm -rf '%s'", tmp);
}

int main(void)
{
	sites();
	answers();
	screen("tests/fuzz_forge/inbox-github", 0, (const char *const[]){ "Needs you  2\n",
		"  \xe2\x97\x8b Batch the ledger import", "#412\n", "  \xe2\x97\x8b Why twice?", "piet asks  #405\n", "You are working on  1\n", "  \xe2\x97\x90 Faster month close", "build running  #405\n",
		"Waits for others  1\n", "  \xe2\x97\x8b Retry on deadlock", "piet, build failed  #409\n", "Next up  1\n", "  \xe2\x97\x8b Import from the bank", "Builds\n",
		"  \xe2\x9c\x97 main", NULL }, NULL);
	screen("tests/fuzz_forge/inbox-azure", 1, (const char *const[]){ "Needs you  3\n", "Anna waits ", "!412\n", "Why twice?", "Piet asks  !405\n", "Can we leave out", "Anna asks  #1799\n",
		"You are working on  3\n", "Faster month close", "!405\n", "Export per customer", "User Story  #1799\n", "    \xe2\x97\x90 Write the export view", "Task  #1801\n",
		"Bug  #1834\n", "Waits for others  1\n", "Piet, build failed  !409\n", "Next up  1\n", "User Story  #1790\n", "Builds\n", "\xe2\x9c\x97 main", NULL }, NULL);
	/* a build: the commits, each error once with its code, the steps when they ran */
	screen("tests/fuzz_forge/build-github", 0, (const char *const[]){ "\xe2\x9c\x97 3 errors on fix/a&b ", "took 10 minutes",
		"Broke with  2 ", "last passed 4 weeks ago", "  0123456 Close the month faster ", "Anna, ", "  89abcde  ", "Piet, ", "Errors  3\n",
		"  \xe2\x9c\x97 error: 'totl' undeclared ", " src/git/forge.h:4\n", "        3  three;\n        4  four;\n", "  \xe2\x9c\x97 CHECK(total == 3) failed ", " src/git/build.c:12\n  \xe2\x9c\x97 error ", " Makefile:1\n        1  all: here\n",
		"Steps\n", "  \xe2\x9c\x93 docs ", "5:30", "  \xe2\x9c\x97 tests ", "    \xe2\x9c\x93 Check out ", " \xe2\x94\x81 ", "0:05\n",
		"    \xe2\x9c\x97 Run make test ", " \xe2\x94\x81\xe2\x94\x81", "5:15\n", "      Upload\n", NULL }, "Build the manual");
	screen("tests/fuzz_forge/build-github-plain", 0, (const char *const[]){ "\xe2\x9c\x97 Failed on ", "No earlier build of this branch passed",
		"  \xe2\x9c\x97 Process completed with exit code 2.\n    two\n    three\n    four\n", "Steps\n  \xe2\x9c\x97 Run make test", NULL }, "    one");
	screen("tests/fuzz_forge/build-github-many", 0, (const char *const[]){ "\xe2\x9c\x97 42 errors on ", "no 40", "The others are in the browser", NULL }, "no 41");
	screen("tests/fuzz_forge/build-azure", 1, (const char *const[]){ "\xe2\x9c\x97 2 tests failed on !405 ", "nightly, ", "the same commit passed before", "Failed tests  2\n",
		"  \xe2\x9c\x97 Totals round up ", " src/git/forge.h:4\n", "        4  four;  ", "Expected 3, got 2\n", "  \xe2\x9c\x97 No place\n    Timed out\n",
		"  \xe2\x9c\x97 Test: Linux ", "9:40\n", "    \xe2\x9c\x93 Compile ", "3:00\n", "    \xe2\x9c\x97 Test the ledger ", "5:00\n", "    Test: Windows", NULL }, "totl");
	screen("tests/fuzz_forge/build-azure-many", 1, (const char *const[]){ "\xe2\x9c\x97 40+ tests failed on !405 ", "T39", "The others are in the browser", NULL }, NULL);
	screen("tests/fuzz_forge/build-running", 0, (const char *const[]){ "\xe2\x97\x90 Running on fix/a&b ", "Steps\n", "  \xe2\x97\x90 Run make test ", "  \xe2\x97\x8b Upload\n", NULL }, "took");
	screen("tests/fuzz_forge/log-github", 0, (const char *const[]){ "Run make test\nmake    test\n/home/runner/", "\nProcess completed with exit code 2.\n", NULL }, "2026-12-24T");
	on_loop();
	puts("test_forge: ok");
	return 0;
}
