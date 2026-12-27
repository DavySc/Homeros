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

/* --- on the loop --- */

/* the inbox's buffer */
static Aux *scr(void)
{
	Aux *a = git_repos ? git_repos->aux : NULL;
	while (a && a->type != T_PAGE + S_INBOX) a = a->next;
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

static void on_loop(void)
{
	setenv("GIT_CONFIG_GLOBAL", "/dev/null", 1); setenv("GIT_CONFIG_NOSYSTEM", "1", 1);
	snprintf(tmp, sizeof tmp, "%s/hgforgeXXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	CHECK(mkdtemp(tmp));
	char path[PATH_MAX * 2], seed[PATH_MAX];
	CHECK(getcwd(seed, sizeof seed));
	/* our curl: run k answers with a<k>, then waits w<k> seconds if that file is there */
	sh("mkdir bin repo && echo 0 > n && echo 0 > logins && printf '%%s\\n' '#!/bin/sh' 'cd \"%s\"' 'k=$(($(cat n) + 1)); echo $k > n'"
	   " 'cat > c$k; [ -f b$k ] && sleep $(cat b$k); cat a$k; [ -f w$k ] && exec sleep $(cat w$k)' > bin/curl && chmod +x bin/curl", tmp);
	snprintf(path, sizeof path, "%s/bin:%s", tmp, getenv("PATH"));
	setenv("PATH", path, 1);
	sh("tail -c +3 '%s/tests/fuzz_forge/inbox-github' > read", seed);
	sh("sed 's/Faster month close/OLD PAGE OLD PAGE/' read > old");
	sh("cd repo && git init -q -b main && git remote add origin https://github.com/acme/ledger.git && echo x > f.txt"
	   " && git config credential.helper '!f() { cat > /dev/null; [ 1 ]; echo username=sam; echo password=made-up; }; f'");
	snprintf(path, sizeof path, "%s/repo/f.txt", tmp);
	CHECK(core_open(&e, path) == 0);
	e.rows = 40; e.cols = 100;
	git_editor(&e);
	sh("cp read a1");
	CHECK(git_leader(&e, 'g', 'i') == 0);
	idle();
	CHECK(strstr(scr()->v.text.s, "Faster month close"));

	/* item 0 is read again: its curl (2) has answered, the loop has not
	   read the pipe yet.  Then another item's page is opened in the same
	   buffer, as Enter on another pull request will do: curl 3 answers
	   after a second */
	sh("cp old a2 && echo 5 > w2 && cp read a3 && echo 1 > b3");
	page_again(&e, scr()->page);
	usleep(300000);
	CHECK(page_open(&e, git_repos, S_INBOX, 7, 0) == 0);
	CHECK(scr()->page->id == 7);
	idle();
	Str n = kept("n");
	fprintf(stderr, "curls started: %d, item on screen: %lld\n", atoi(n.s), scr()->page->id);
	str_free(&n);
	fprintf(stderr, "old page's answer on screen: %s\n", strstr(scr()->v.text.s, "OLD PAGE") ? "YES" : "no");
	fprintf(stderr, "new page's answer on screen: %s\n", strstr(scr()->v.text.s, "Faster month close") ? "yes" : "NO");
	exit(strstr(scr()->v.text.s, "OLD PAGE") ? 1 : 0);
}

int main(void)
{
	on_loop();
	return 0;
}
