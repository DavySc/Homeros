/* requirements (design/FEATURES.md): F4.7 F4.14 */
/* Package 17 against magit: every recorded trace (src/git/traces.txt, made
   by src/git/record/ from Emacs 31, magit 4402e97 and evil-collection) is
   replayed on a fresh scratch repository (src/git/mkrepo.sh): after each
   step the shown buffer's lines, the cursor's row, the echo area and the
   repository's state (status, refs, HEAD, log, stash list, both diffs) must
   be magit's.  Divergences are listed in div[] with why.  The views run
   without core buffers (git_headless: ref/core.c has one buffer), so this
   test moves the cursor for the Vim motions git leaves to keys (j k G) and
   types the commit message.  Then: a refresh runs at most 5 git processes,
   and reads take no index.lock (a refresh with index.lock held changes
   nothing and fails nowhere). */
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
/* Windows (src/git/check.sh, under Wine with MinGit): the traces and the
   checks that need no POSIX call; the process count, the lock watch and
   the sleepers stay on Linux. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define setenv(k, v, o) _putenv_s(k, v)
#else
#include <sys/inotify.h>
#include <unistd.h>
#endif
#include "check.h"
#include "core.h"
#include "git.h"
#include "grid.h"
#include "keyname.h"
#include "keys.h"
#include "loop.h"
#include "paste.h"
#include "../src/git/gitint.h"

static char tmp[PATH_MAX], repo[PATH_MAX + 8], gitlog[PATH_MAX + 8], realgit[PATH_MAX];
static int maxproc, skipped;
static Editor e;
static int fails;

static void fail(const char *sc, const char *keys, const char *fmt, ...)
{
	va_list ap;
	fprintf(stderr, "%s, after '%s': ", sc, keys);
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
	fputc('\n', stderr);
	fails++;
}

static char *unesc(char *s)
{
	char *o = s;
	for (char *p = s; *p; p++) {
		if (*p == '\\' && p[1]) { p++; *o++ = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p; }
		else *o++ = *p;
	}
	*o = 0;
	return s;
}

/* record.py's environment */
static const char *const ENV[][2] = {
	{ "GIT_CONFIG_GLOBAL", "/dev/null" }, { "GIT_CONFIG_NOSYSTEM", "1" },
	{ "GIT_AUTHOR_NAME", "Tester" }, { "GIT_AUTHOR_EMAIL", "t@example.com" },
	{ "GIT_COMMITTER_NAME", "Tester" }, { "GIT_COMMITTER_EMAIL", "t@example.com" },
	{ "GIT_AUTHOR_DATE", "2026-01-02T00:00:00Z" }, { "GIT_COMMITTER_DATE", "2026-01-02T00:00:00Z" },
	{ "LANG", "C.UTF-8" } };

static char *run(const char *fmt, ...)
{
	char cmd[8192];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(cmd, sizeof cmd, fmt, ap);
	va_end(ap);
#ifdef _WIN32
	/* src/git/check.sh's bridge runs it in a Unix shell: MinGit's cannot
	   start a second program under Wine (measured, 3 runs).  Every path
	   here is on Z:, the Unix root, so the Unix path is it without "Z:". */
	char req[PATH_MAX + 16], part[PATH_MAX + 16], out[PATH_MAX + 16];
	snprintf(req, sizeof req, "Z:%s/req.sh", getenv("TEST_BRIDGE"));
	snprintf(part, sizeof part, "%s.part", req);
	snprintf(out, sizeof out, "Z:%s/out", getenv("TEST_BRIDGE"));
	FILE *w = fopen(part, "wb");
	CHECK(w);
	for (size_t i = 0; i < sizeof ENV / sizeof *ENV; i++) fprintf(w, "export %s='%s'\n", ENV[i][0], ENV[i][1]);
	for (const char *c = cmd; *c; c++) if (strncmp(c, "Z:/", 3)) fputc(*c, w); else c++;
	fclose(w);
	CHECK(MoveFileA(part, req));
	while (GetFileAttributesA(out) == INVALID_FILE_ATTRIBUTES) Sleep(1);
	FILE *p = fopen(out, "rb");
#undef pclose
#define pclose(p) (fclose(p), DeleteFileA(out))
#else
	FILE *p = popen(cmd, "r");
#endif
	CHECK(p);
	size_t n = 0, cap = 4096;
	char *s = malloc(cap);
	CHECK(s);
	size_t k;
	while ((k = fread(s + n, 1, cap - n - 1, p)) > 0) {
		n += k;
		if (n + 1 == cap) { cap *= 2; s = realloc(s, cap); CHECK(s); }
	}
	s[n] = 0;
	pclose(p);
	return s;
}

/* a script run in the repository, as record.py runs it (sh -e); its exit code */
static char *shell(const char *script)
{
	char path[PATH_MAX + 16];
	snprintf(path, sizeof path, "%s/script", tmp);
	FILE *f = fopen(path, "w");
	CHECK(f);
	fputs(script, f);
	fclose(f);
	return run("cd '%s' && sh -e '%s' >/dev/null 2>&1; echo $?", repo, path);
}

static Repo *R(void) { return git_repos; }

/* Run the loop until nothing runs and nothing waits */
static void settle(void)
{
	for (int i = 0; i < 400; i++) {
		CHECK(loop_once(i < 2 ? 5 : 50) == 0);
		Repo *r = R();
		/* a commit waiting for its message is idle, as with-editor */
		int busy = r && r->editing != 2 && (r->busy || r->dirty || r->qn || r->editing == 1 || r->editing == 3);
		for (Aux *a = r ? r->aux : NULL; a; a = a->next) busy |= a->busy;
		if (!busy && i >= 2) return;
	}
	{ Repo *r = R(); fprintf(stderr, "busy %d dirty %d qn %d editing %d\n", r ? r->busy : -1, r ? r->dirty : -1, r ? r->qn : -1, r ? r->editing : -1); }
	CHECK(!"the repository never settled");
}

/* The view lines: text split at newlines */
static int vlines(const View *v, char ***out)
{
	int n = 0;
	char **l = malloc((v->nvis + 1) * sizeof *l);
	CHECK(l);
	const char *s = v->text.s ? v->text.s : "";
	for (size_t i = 0; i < v->nvis; i++) {
		const char *nl = strchr(s, '\n');
		size_t len = nl ? (size_t)(nl - s) : strlen(s);
		l[n] = malloc(len + 1);
		memcpy(l[n], s, len);
		l[n][len] = 0;
		while (len && l[n][len - 1] == ' ') l[n][--len] = 0;
		n++;
		s = nl ? nl + 1 : s + len;
	}
	*out = l;
	return n;
}

/* --- a scenario's expectations, as read from the trace ----------------------------------- */

enum { MAXW = 4, MAXL = 64 };
typedef struct { char buf[128]; int sel, row, n; char *line[MAXL]; } TWin;
typedef struct { char *keys; TWin w[MAXW]; int nw; char *echo; } Step;

/* the state's keys and the commands record.py ran for them */
static const char *const SKEY[] = { "cached", "head", "log", "refs", "stash", "status", "worktree" };
static const char *const SCMD[] = { "diff --cached", "symbolic-ref -q HEAD", "log --all --format='%h %p %s'",
	"for-each-ref --format='%(refname) %(objectname:short) %(upstream:short)'", "stash list",
	"status --porcelain=v2 --branch --untracked-files=all", "diff-files -p" };   /* diff-files: git diff would refresh the index */

/* magit's echo where ours says the same in other words (each a divergence) */
static const char *echo_of(const char *s)
{
	static const char *const div[][2] = {
		/* Emacs's start-up message */
		{ "For information about GNU Emacs and the GNU system, type C-h C-a.", "" },
		/* no older messages to recover: no log-edit comment ring */
		{ "Type Z Z to finish, Z Q to cancel, and g k and g j to recover older messages", "Type Z Z to finish, Z Q to cancel" },
		{ "Commit canceled.  Message saved to \xe2\x80\x98log-edit-comment-ring\xe2\x80\x99", "Commit canceled." },
		/* evil's state is shown by the core's mode, not as a message */
		{ "-- VISUAL --", "" }, { "-- VISUAL LINE --", "" },
	};
	for (size_t i = 0; i < sizeof div / sizeof *div; i++) if (!strcmp(s, div[i][0])) return div[i][1];
	return s;
}

/* The one list says what s, u and x did, where magit says nothing, and
   asks about the lines a hunk's x takes, where magit asks about the hunk */
static int one_echo(const char *got, const char *magit)
{
	int said = !strncmp(got, "Staged ", 7) || !strncmp(got, "Unstaged ", 9) || !strncmp(got, "Discarded ", 10);
	size_t n = strlen(magit);
	return (said && (!*magit || (n >= 10 && !strcmp(magit + n - 10, "(y or n) y"))))
		|| (!strncmp(magit, "Discard hunk?", 13) && !strncmp(got, "Discard ", 8) && strstr(got, " line"));
}

/* the commit message buffer, typed by hand: i text Esc, then ZZ or ZQ */
static struct { int insert, z; char text[256]; size_t n; } msg;

static void message_key(Repo *r, int k)
{
	if (msg.insert) {
		if (k == KEY_ESC) msg.insert = 0;
		else if (msg.n + 1 < sizeof msg.text) msg.text[msg.n++] = (char)k;
		return;
	}
	if (msg.z) {
		msg.z = 0;
		if (k == 'Z' && msg.n) {
			/* typed at the start of the first line (point is at 1,0) */
			char *old = run("cat '%s'", r->editmsg);
			FILE *f = fopen(r->editmsg, "w");
			CHECK(f);
			fwrite(msg.text, 1, msg.n, f);
			fputs(old, f);
			fclose(f);
			free(old);
		}
		git_editor_done(r, k == 'Z');
		msg.n = 0;
		return;
	}
	if (k == 'i') msg.insert = 1;
	else if (k == 'Z') msg.z = 1;
}

/* the Vim motions git passes to keys, on the headless cursor; keys runs
   them too (on the scratch buffer), so Visual mode is keys' own: v, V and
   Esc set it and every key reads it back, as in the editor */
static void motion(size_t *cur, const View *v, int k)
{
	int was = e.ks.visual;
	if (k == 'v' || k == 'V' || k == 'j' || k == 'k' || k == 'G' || k == KEY_ESC) keys_feed(&e, k, 0);
	if (!was && e.ks.visual) keys_visual(&e, e.ks.visual, *cur);   /* its other end on the view's line */
	if (k == 'j' && *cur + 1 < v->nvis) ++*cur;
	else if (k == 'k' && *cur) --*cur;
	else if (k == 'G' && v->nvis) *cur = v->nvis - 1;
}

static int top_row[2];             /* the window's first line (status, other), from the cursors */

/* The status buffer shows its changes as one list (Davy, 2026-12-11), not
   as magit's Untracked, Unstaged and Staged sections: the status is
   compared without them (tests of the one list: one_check) and without
   the Commit and Keys lines.  keep[i]: line i of magit's is compared. */
static int magit_change(const char *l)
{
	return !strncmp(l, "Untracked files", 15) || !strncmp(l, "Unstaged changes", 16) || !strncmp(l, "Staged changes", 14);
}

static int magit_kept(const char *l)
{
	return !strncmp(l, "Stashes", 7) || !strncmp(l, "Recent commits", 14) || !strncmp(l, "Unmerged into", 13)
		|| !strncmp(l, "Unpulled from", 13) || !strncmp(l, "Merging", 7);
}

static void compare_view(const char *sc, const Step *st, const TWin *w, View *v, size_t cur, int log, int which)
{
	char **l;
	int n = vlines(v, &l);
	while (n && !l[n - 1][0]) free(l[--n]);
	if (w->row >= 0) top_row[which] = (int)cur - w->row;
	int top = top_row[which] < 0 ? 0 : top_row[which];
	/* the status: the lines both show, magit's from its first */
	const char *mine[256], *theirs[MAXL];
	int nm = 0, nt = 0, crow = -1, wrow = -1;
	for (int i = which ? top : 0; i < n && nm < 256; i++) {
		int t = which ? -1 : sec_at(v, v->vis[i]);
		while (t > 0 && v->sec[t].parent > 0) t = v->sec[t].parent;
		if (t > 0 && (v->sec[t].type == T_CHANGES || (v->sec[t].type == T_INFO && !strcmp(sec_value(v, t), "keys")))) continue;
		if ((size_t)i == cur) crow = nm;
		mine[nm++] = l[i];
	}
	for (int i = 0, drop = 0; i < w->n; i++) {
		if (!which && magit_change(w->line[i])) drop = 1;
		else if (!which && magit_kept(w->line[i])) drop = 0;
		if (drop) continue;
		if (i == w->row) wrow = nt;
		theirs[nt++] = w->line[i];
	}
	if (which) crow = (int)cur - top, wrow = w->row;
	if (wrow >= 0 && crow != wrow) fail(sc, st->keys, "cursor on row %d, magit's on %d", crow, wrow);
	for (int i = 0; i < nt || (i < nm && i < 58); i++) {
		const char *a = i < nm ? mine[i] : "", *b = i < nt ? theirs[i] : "";
		char x[512], y[512];
		snprintf(x, sizeof x, "%s", a);
		snprintf(y, sizeof y, "%s", b);
		if (log) {
			/* the age changes with the day the test runs: up to the author */
			if (strlen(x) > 89) x[89] = 0;
			if (strlen(y) > 89) y[89] = 0;
			for (size_t k = strlen(x); k && x[k - 1] == ' '; ) x[--k] = 0;
			for (size_t k = strlen(y); k && y[k - 1] == ' '; ) y[--k] = 0;
		}
		if (i >= nt && !x[0]) continue;
		/* magit shows a selection's hunk heading with the counts of the
		   lines selected (magit-diff-update-hunk-region); not copied */
		if (e.ks.visual && !strncmp(x, "@@", 2) && !strncmp(y, "@@", 2)) continue;
		if (strcmp(x, y)) { fail(sc, st->keys, "line %d is \"%s\", magit's \"%s\"", i, x, y); break; }
	}
	for (int i = 0; i < n; i++) free(l[i]);
	free(l);
}

/* the one list against git's own status after the step: each path a
   file of the list, and the Commit line */
static void commit_line(const char *sc, const Step *st, const char *status)
{
	const View *v = &R()->st;
	int n = 0, t = sec_top(v, T_CHANGES);
	for (const char *l = status; *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : l + strlen(l)) {
		n += (l[0] == '1' || l[0] == '2') && l[1] == ' ' && l[2] != '.';
		/* porcelain v2: the path after 8 fields ("1"), 9 ("2"), 10 ("u"),
		   1 ("?": or its directory, past 100 not listed); quoted ones quoted */
		const char *p = l;
		for (int k = *l == '1' ? 8 : *l == '2' ? 9 : *l == 'u' ? 10 : *l == '?' ? 1 : -1; k > 0 && p; k--) p = strchr(p, ' '), p = p ? p + 1 : p;
		if (!p || p == l || *p == '"' || (*l == '?' && strstr(v->text.s, "untracked files not listed"))) continue;
		char path[256];
		int found = 0, m = (int)strcspn(p, "\t\n");
		for (int k = 1; k <= m && !found; k++)
			if (k == m || (*l == '?' && p[k - 1] == '/')) {
				snprintf(path, sizeof path, "%.*s", k, p);
				found = sec_file(v, t, path) >= 0;
			}
		if (!found) fail(sc, st->keys, "%.*s not in the list", m, p);
	}
	char want[64];
	snprintf(want, sizeof want, n ? "Commit:   %d file%s staged" : "Commit:   nothing staged", n, n > 1 ? "s" : "");
	if (!R()->st.text.s || !strstr(R()->st.text.s, want)) fail(sc, st->keys, "no \"%s\" line in\n%s", want, R()->st.text.s);
	/* each file once; past 100 untracked, the rest counted */
	for (int i = t + 1; t >= 0 && i < v->sec[t].after; i = v->sec[i].after)
		for (int j = v->sec[i].after; j < v->sec[t].after; j = v->sec[j].after)
			if (v->sec[i].type == T_FILE && v->sec[j].type == T_FILE && !strcmp(sec_value(v, i), sec_value(v, j)))
				fail(sc, st->keys, "%s twice in the list", sec_value(v, i));
	int nq = 0;
	for (const char *l = status; *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : l + strlen(l)) nq += *l == '?';
	snprintf(want, sizeof want, "\n%d untracked files not listed", nq - 100);
	if (nq > 100 && !strstr(R()->st.text.s, want)) fail(sc, st->keys, "no \"%s\"", want + 1);
}

static void check_step(const char *sc, Step *st, const Step *next, char *state[7], int visit_ok, const char *visit_buf, size_t visit_row)
{
	Repo *r = R();
	TWin *w = NULL;
	for (int i = 0; i < st->nw; i++) if (st->w[i].sel) w = &st->w[i];
	int popup = 0, editmsg = 0;
	for (int i = 0; i < st->nw; i++) {
		popup |= !strcmp(st->w[i].buf, " *transient*");
		editmsg |= !strcmp(st->w[i].buf, "COMMIT_EDITMSG");
	}
	if (!w)
		for (int i = 0; i < st->nw; i++) if (strcmp(st->w[i].buf, " *transient*")) { w = &st->w[i]; break; }
	Aux *a = git_ha;
	if (popup) {
		if (git_prompt() != P_POP) fail(sc, st->keys, "no popup open, magit shows a transient");
	} else if (editmsg) {
		if (r->editing != 2) fail(sc, st->keys, "no commit message being edited");
	} else if (w && !strncmp(w->buf, "magit-log:", 10)) {
		if (!a || a->type != T_LOG) fail(sc, st->keys, "not in a log buffer");
		else compare_view(sc, st, w, &a->v, a->cur, 1, 1);
	} else if (w && (!strncmp(w->buf, "magit-diff:", 11) || !strncmp(w->buf, "magit-revision:", 15) || !strncmp(w->buf, "magit-stash:", 12))) {
		if (!a || a->type != T_DIFF) fail(sc, st->keys, "not in a diff buffer");
		else compare_view(sc, st, w, &a->v, a->cur, 0, 1);
	} else if (w && !strncmp(st->keys, "$ ", 2)) {
		/* magit shows the old status until g r; this editor reads it
		   again when the work tree changes (DESIGN.md, Git.tla Outside):
		   it shows now what magit shows after the g r that follows */
		if (next && !strcmp(next->keys, "gr")) {
			Step s2 = *next;
			s2.keys = st->keys;
			compare_view(sc, &s2, &next->w[0], &r->st, r->cur, 0, 0);
			commit_line(sc, st, state[5]);
		}
	} else if (w && !strncmp(w->buf, "magit:", 6)) {
		if (a) fail(sc, st->keys, "in a log or diff buffer, magit in the status buffer");
		else compare_view(sc, st, w, &r->st, r->cur, 0, 0);
		commit_line(sc, st, state[5]);
	} else if (w) {
		/* a visited file */
		if (!visit_ok || strcmp(visit_buf, w->buf) || (w->row >= 0 && (size_t)w->row != visit_row))
			fail(sc, st->keys, "visits %s line %zu, magit %s row %d", visit_ok ? visit_buf : "nothing", visit_row, w->buf, w->row);
	}
	if (!popup && !(w && !strncmp(w->buf, "magit", 5) ? 0 : !editmsg && w)) {
		const char *want = echo_of(st->echo);
		char got[sizeof e.msg];
		snprintf(got, sizeof got, "%s", e.msg);
		for (size_t k = strlen(got); k && got[k - 1] == ' '; ) got[--k] = 0;
		if (!one_echo(got, want) && strcmp(got, want)) fail(sc, st->keys, "echo \"%s\", magit's \"%s\"", e.msg, want);
	}
	for (int k = 0; k < 7; k++) {
		/* without optional locks, so the check itself changes nothing git watches */
		char *got = run("cd '%s' && '%s' --no-optional-locks %s 2>/dev/null", repo, realgit, SCMD[k]);
		if (strcmp(got, state[k])) fail(sc, st->keys, "%s is\n%s\nmagit's\n%s", SKEY[k], got, state[k]);
		free(got);
	}
}

#ifndef _WIN32
/* Reads take no index.lock: a refresh of a work tree whose index is out of
   date (git status would write it) creates no .git/index.lock; d.txt's
   stat is out of date and its content is not, where git diff writes the
   index (git_diff) */
static void lock_check(void)
{
	char *o = run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1 && cd '%s' && echo d > d.txt && git add d.txt "
	              "&& git commit -qm d && touch -d 2030-01-01 d.txt && touch a.txt b.txt", repo, repo, repo);
	free(o);
	git_free();
	char d[PATH_MAX + 16];
	snprintf(d, sizeof d, "%s/.git", repo);
	int fd = inotify_init1(IN_NONBLOCK);
	CHECK(fd >= 0 && inotify_add_watch(fd, d, IN_CREATE) >= 0);
	CHECK(git_status(&e, repo) == 0);
	settle();
	git_key(&e, 'g'); git_key(&e, 'r');
	settle();
	char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
	ssize_t n;
	int locks = 0;
	while ((n = read(fd, buf, sizeof buf)) > 0)
		for (char *p = buf; p < buf + n; ) {
			struct inotify_event *ev = (struct inotify_event *)p;
			p += sizeof *ev + ev->len;
			locks += ev->len && !strcmp(ev->name, "index.lock");
		}
	close(fd);
	if (locks) fail("index.lock", "g r", "the refresh took index.lock %d times", locks);
	/* the check sees one: plain git status takes it here */
	o = run("cd '%s' && touch a.txt && '%s' status >/dev/null", repo, realgit);
	free(o);
	git_free();
}
#endif

static int nowatch;                /* inotify off: a write's end alone reads the status again */

static void scenario(const char *name, const char *setup, Step *steps, int n, char *states[][7])
{
	char *o = run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1", repo, repo);
	free(o);
	if (setup) { o = shell(setup); CHECK(atoi(o) == 0); free(o); }
	git_free();
	e.msg[0] = 0;
	git_headless = 1;
	o = run(": > '%s'", gitlog);
	free(o);
	CHECK(git_status(&e, repo) == 0);
	if (nowatch) R()->watched = 1;   /* never starts watching */
	settle();
	/* the refresh that opened it: the git processes the shim saw */
	int nproc = 0;
	o = run("cat '%s' 2>/dev/null; : > '%s'", gitlog, gitlog);
	for (char *p = o; *p; p++) nproc += *p == '\n';
	free(o);
	if (nproc > 5) fail(name, "", "the refresh ran %d git processes", nproc);
	if (nproc > maxproc) maxproc = nproc;
	top_row[0] = top_row[1] = 0;
	memset(&msg, 0, sizeof msg);
	keys_visual(&e, 0, 0);
	for (int s = 0; s < n; s++) {
		Step *st = &steps[s];
		int visit_ok = 0;
		char visit_buf[PATH_MAX] = "";
		size_t visit_row = 0;
		if (!strncmp(st->keys, "$ ", 2)) {
			o = shell(st->keys + 2);
			CHECK(atoi(o) == 0);
			free(o);
		} else
			for (const char *p = st->keys; *p; ) {
				int k = test_key(&p);   /* (package 17's, agreed by thread 0) */
				Repo *r = R();
				if (!git_prompt()) e.msg[0] = 0;   /* Emacs clears the echo area on a key */
				if (r->editing == 2) { message_key(r, k); settle(); continue; }
				Aux *a = git_ha;
				View *v = a ? &a->v : &r->st;
				size_t *cur = a ? &a->cur : &r->cur;
				if (k == KEY_ENTER && !git_prompt())
					visit_ok = !git_visit_target(v, *cur, visit_buf, sizeof visit_buf, &visit_row);
				if (!git_key(&e, k)) motion(cur, v, k);
				settle();
			}
		settle();
		check_step(name, st, s + 1 < n ? &steps[s + 1] : NULL, states[s], visit_ok, visit_buf, visit_row);
		/* magit-refresh-buffer deactivates the mark after magit's own
		   command: a key that changed the repository ends Visual mode */
		int wrote = 0;
		for (int i = 0; s && i < 7; i++) wrote |= strcmp(states[s - 1][i], states[s][i]) != 0;
		if (wrote && e.ks.visual && strncmp(st->keys, "$ ", 2)) fail(name, st->keys, "Visual mode is still on after a write");
	}
	if (!strcmp(name, "discard-untracked")) {
#ifdef _WIN32
		/* the Recycle Bin: under Wine, files in TEST_TRASH (src/git/check.sh) */
		char kept[PATH_MAX + 16];
		snprintf(kept, sizeof kept, "Z:%s/c.txt", getenv("TEST_TRASH") ? getenv("TEST_TRASH") : "");
		if (GetFileAttributesA(kept) == INVALID_FILE_ATTRIBUTES) fail(name, "x y", "c.txt is not in the Recycle Bin");
		DeleteFileA(kept);
#else
		/* magit-delete-by-moving-to-trash: the freedesktop.org trash */
		const char *d = getenv("XDG_DATA_HOME");
		o = run("cat '%s/Trash/files/c.txt' '%s/Trash/info/c.txt.trashinfo' 2>&1", d, d);
		if (strncmp(o, "new\n[Trash Info]\nPath=/", 23)) fail(name, "x y", "c.txt is not in the trash: %s", o);
		free(o);
#endif
	}
	git_free();
}

/* Git.tla ActsOnSeen: a key pressed on a status the work tree has left
   behind does nothing and says so; the status is read again */
/* A question answered after the view was read again acts on nothing
   (Git.tla: the write is tagged when the user chooses).  hunk: the first
   hunk is reverted outside, the refresh moves the cursor onto the second;
   file: a line is appended outside after "Discard ... a.txt?" */
static void prompt_check(int hunk)
{
	const char *name = hunk ? "prompt-hunk" : "prompt-file";
	char *o = run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1", repo, repo);
	free(o);
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	git_key(&e, 'z'); git_key(&e, 'z');        /* a question for a text takes a paste's first line */
	paste(&e, "wip\nggdG");
	if (git_prompt() != P_TEXT || !strstr(e.msg, "): wip") || strstr(e.msg, "gg")) fail(name, "paste", "echo \"%s\"", e.msg);
	git_key(&e, KEY_ESC);
	git_key(&e, 10); git_key(&e, 10);          /* on "modified   a.txt" */
	if (hunk) { git_key(&e, KEY_TAB); git_key(&e, 10); }
	git_key(&e, 'x');
	if (git_prompt() != P_YN) fail(name, "x", "no question");
	o = run("cd '%s' && %s", repo, hunk ? "sed -i s/TWO/two/ a.txt" : "echo more >> a.txt");
	free(o);
	settle();                                  /* the view is read again, the question still open */
	git_key(&e, 'y');
	settle();
	if (strcmp(e.msg, "git: the repository changed since it was shown; nothing done"))
		fail(name, "y", "echo \"%s\"", e.msg);
	o = run("cd '%s' && grep -c '%s' a.txt", repo, hunk ? "ELEVEN" : "more");
	if (strcmp(o, "1\n")) fail(name, "y", "a.txt lost the change nobody was asked about");
	free(o);
	git_free();
}

/* with-editor: the message buffer deleted otherwise than by ZZ or ZQ (its
   number no longer names a buffer) cancels the commit at the next key */
static void gone_check(void)
{
	char *o = run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1", repo, repo);
	free(o);
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	char *head = run("cd '%s' && '%s' rev-parse HEAD", repo, realgit);
	git_key(&e, 'c'); git_key(&e, 'c');
	for (int i = 0; i < 400 && R()->editing != 2; i++) CHECK(loop_once(20) == 0);
	CHECK(R()->editing == 2);
	R()->msgnr = 1 << 30;
	git_key(&e, 'j');
	settle();
	if (R()->busy || strcmp(e.msg, "Commit canceled.")) fail("message-buffer-gone", "j", "busy %d, echo \"%s\"", R()->busy, e.msg);
	o = run("cd '%s' && '%s' rev-parse HEAD", repo, realgit);
	if (strcmp(o, head)) fail("message-buffer-gone", "j", "committed");
	free(o); free(head);
	git_free();
}

#ifndef _WIN32
/* git_free with git commit waiting: only git's children are killed (a
   child of another package's in loop slot 0 lives on), and their ends,
   arriving after, touch nothing freed (ASan) */
static int other_ended;
static void on_other(void *ctx, int stream, const char *b, size_t n) { (void)ctx; (void)b; (void)n; other_ended |= stream == 0; }
static void free_check(void)
{
	char *o = run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1", repo, repo);
	free(o);
	git_free();
	char *argv[] = { "sleep", "3", NULL };
	int other = proc_spawn(argv, "/", on_other, NULL);
	CHECK(other >= 0);
	CHECK(git_status(&e, repo) == 0);
	settle();
	git_key(&e, 'c'); git_key(&e, 'c');
	for (int i = 0; i < 400 && R()->editing != 2; i++) CHECK(loop_once(20) == 0);
	CHECK(R()->editing == 2);
	git_free();
	for (int i = 0; i < 25; i++) CHECK(loop_once(20) == 0);
	if (other_ended) fail("git-free", "", "a child that is not git's was killed");
	proc_kill(other);
	while (!other_ended) CHECK(loop_once(50) == 0);
	CHECK(git_status(&e, repo) == 0);         /* the rest runs on a fresh repository */
	git_free();
}
#endif

/* a linked work tree reads refs, tags and the stash from the common
   directory (gitrepository-layout's commondir) */
static void worktree_check(void)
{
	char wt[PATH_MAX + 16];
	snprintf(wt, sizeof wt, "%s/wt", tmp);
	char *o = run("rm -rf '%s' '%s' && sh src/git/mkrepo.sh '%s' >/dev/null 2>&1 && cd '%s' && git stash -q && git tag v1 && git worktree add -q '%s' -b side 2>&1",
	              repo, wt, repo, repo, wt);
	free(o);
	git_free();
	CHECK(git_status(&e, wt) == 0);
	settle();
	const View *v = &R()->st;
	int tag = 0, stashes = 0;
	for (size_t k = 0; k < v->nvis; k++) {
		const char *l = v->pool.s + v->ln[v->vis[k]].off;
		tag |= !strncmp(l, "Tag:      v1", 12);
		stashes |= !strncmp(l, "Stashes (1)", 11);
	}
	if (!tag || !stashes) fail("linked-work-tree", "", "Tag header %d, Stashes %d", tag, stashes);
	git_free();
	free(run("rm -rf '%s'", wt));
}

static void fresh(void)
{
	free(run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1", repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
}

/* a diff opened again (unstaged, then staged) before the first read's
   output is in: only the second read's files are shown (the first is
   waited for, not mixed in or shown) */
static void again_check(void)
{
	fresh();
	git_key(&e, 'd'); git_key(&e, 'u');
	git_key(&e, 'd'); git_key(&e, 's');
	settle();
	while (git_ha && git_ha->busy) CHECK(loop_once(20) == 0);
	Str files = { 0 };
	for (int i = 0; git_ha && i < git_ha->v.nsec; i++)
		if (git_ha->v.sec[i].type == T_FILE && git_ha->v.sec[git_ha->v.sec[i].parent].type != T_INFO)
			str_addz(&files, sec_value(&git_ha->v, i)), str_add(&files, " ", 1);
	str_add(&files, "", 1);
	if (strcmp(files.s, "b.txt ")) fail("diff-twice", "d u d s", "files shown: %s, git diff --cached has b.txt", files.s);
	str_free(&files);
	git_free();
}

/* the visible line of v whose text is t, or the last if none */
static size_t vis_line(const View *v, const char *t)
{
	size_t k = 0;
	while (k + 1 < v->nvis && (v->ln[v->vis[k]].len != strlen(t) || memcmp(v->pool.s + v->ln[v->vis[k]].off, t, strlen(t)))) k++;
	return k;
}

/* a buried log is not read again after a write, nor the status's own when
   only the index moved: git add, status and the two diffs */
static void bury_check(void)
{
	fresh();
	git_key(&e, 'l'); git_key(&e, 'l');
	settle();
	git_key(&e, 'q');
	git_key(&e, 10); git_key(&e, 10);          /* on "modified   a.txt" */
	static const char *const keys[] = { "s", "u", "s", "u", "Sy" };
	for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
		free(run(": > '%s'", gitlog));
		if (i == 2) R()->cur = vis_line(&R()->st, "\xe2\x97\x8b modified   a.txt");
		for (const char *k = keys[i]; *k; k++) git_key(&e, *k);
		settle();
		CHECK(R()->nproc == 3);                /* of them the refresh's */
#ifndef _WIN32
		char *o = run("grep -c . '%s'", gitlog);
		if (atoi(o) != 4) fail("buried-log", keys[i], "%d git processes for the write and its refresh, not 4", atoi(o));
		free(o);
#endif
	}
	git_key(&e, 'g'); git_key(&e, 'r');
	CHECK(R()->nproc == 3);                    /* the diffs do not wait for status */
	settle();
	git_free();
}

/* a file opened while Git's buffer is still empty gets a buffer of its own: in
   Git's, :w would write the log over the file.  And Git's buffers take no
   typing, which a crash would bring back as a text of the person's */
static void loading_check(void)
{
	char file[PATH_MAX + 16];
	snprintf(file, sizeof file, "%s/b.txt", repo);
	git_headless = 0;   /* in windows, as the person sees it */
	for (int log = 0; log < 2; log++) {
		fresh();
		char *was = run("cat '%s'", file);
		if (log) git_key(&e, 'l'), git_key(&e, 'l');
		else {
			git_free();
			CHECK(!git_status(&e, repo));
		}
		Buf *git = e.buf;
		CHECK(!core_edit_file(&e, file, 0));
		settle();
		if (e.buf == git || !core_buf_find(&e, git->nr)) fail("opened-while-loading", log ? "l l" : "", "the file is in Git's buffer");
		CHECK(!core_write(&e, e.buf, 0));
		char *now = run("cat '%s'", file);
		if (strcmp(was, now)) fail("opened-while-loading", "", "saved over the file: %s", now);
		CHECK(!core_buf_goto(&e, git->nr) && core_edit(&e, 0, 0, "x", 1) && !core_modified(git));
		CHECK(!core_buf_delete(&e, core_buf_path(&e, file)->nr, 1));
		free(was); free(now);
		git_free();
	}
	git_headless = 1;
}

/* discarding a staged file while another is unmerged (a merge stopped on
   a conflict): magit discards it */
static void unmerged_check(void)
{
	free(run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' >/dev/null 2>&1 && cd '%s' && git reset -q --hard && rm -f c.txt "
	         "&& git checkout -q -b side && sed -i s/one/ONE/ a.txt && git commit -qam side && git checkout -q main "
	         "&& sed -i s/one/uno/ a.txt && git commit -qam m2 && { git merge side >/dev/null 2>&1 || true; } "
	         "&& echo delta >> b.txt && git add b.txt", repo, repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	const View *v = &R()->st;
	/* a conflict is the work tree's to settle: unstaged (magit lists it there) */
	int a = sec_file(v, sec_top(v, T_CHANGES), "a.txt");
	if (a < 0 || strncmp(v->pool.s + v->ln[v->sec[a].start].off, "\xe2\x97\x8b unmerged   a.txt", 20))
		fail("discard-staged-unmerged", "", "a.txt not shown as an unstaged conflict");
	if (!strstr(v->text.s, "Commit:   1 file staged")) fail("discard-staged-unmerged", "", "the conflict counted as staged");
	for (size_t k = 0; k < v->nvis; k++)
		if (v->ln[v->vis[k]].len >= 16 && !strncmp(v->pool.s + v->ln[v->vis[k]].off + v->ln[v->vis[k]].len - 16, "modified   b.txt", 16)) R()->cur = k;
	git_key(&e, 'x'); git_key(&e, 'y');
	settle();
	char *o = run("cd '%s' && '%s' --no-optional-locks diff --cached --name-only", repo, realgit);
	if (strcmp(o, "a.txt\n")) fail("discard-staged-unmerged", "x y", "echo \"%s\", staged: %s", e.msg, o);
	free(o);
	git_free();
}
#ifndef _WIN32
/* a.txt with two changes in one hunk, b.txt with one, 0.txt clean; the
   unstaged diff buffer (d u) open, its other end and point on lines f and t */
static const View *diff_setup(const char *f, const char *t)
{
	free(run("rm -rf '%s' && mkdir -p '%s' && cd '%s' && git init -q -b main --template= . && git config user.name T "
	         "&& git config user.email t@e && seq 1 5 > a.txt && seq 1 5 > b.txt && echo 0 > 0.txt && git add . && git commit -qm five "
	         "&& sed -i 's/^2$/two/; s/^4$/four/' a.txt && sed -i 's/^3$/three/' b.txt", repo, repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	git_key(&e, 'd'); git_key(&e, 'u');
	settle();
	CHECK(git_ha);
	const View *v = &git_ha->v;
	keys_visual(&e, f ? 'V' : 0, f ? vis_line(v, f) : 0);
	git_ha->cur = vis_line(v, t);
	return v;
}

static void diff_staged(const char *what, const char *want)
{
	settle();
	keys_feed(&e, 'j', 0);
	if (e.ks.visual) fail("diff-region", what, "Visual mode is still on after a write");
	keys_visual(&e, 0, 0);
	char *o = run("cd '%s' && '%s' --no-optional-locks diff --cached -U0 | grep '^[-+][^-+]'", repo, realgit);
	if (strcmp(o, want)) fail("diff-region", what, "staged:\n%s", o);
	free(o);
	git_free();
}

/* s in the unstaged diff buffer (magit-apply-region; the status's one
   list: one_check): on one line of a hunk that line alone, the removal
   beside it not; on a selection from one file's heading to another's
   both; from a hunk of one file to a hunk of another (not siblings) the
   hunk at point.  An outside change reads it again with point on its line. */
static void diff_region_check(void)
{
	diff_setup("+two", "+two");
	git_key(&e, 's');
	diff_staged("V s on +two", "+two\n");
	diff_setup("modified   a.txt", "modified   b.txt");
	git_key(&e, 's');
	diff_staged("V s from a.txt to b.txt", "-2\n+two\n-4\n+four\n-3\n+three\n");
	diff_setup("@@ -1,5 +1,5 @@", "@@ -1,5 +1,5 @@ 2");
	const View *v = &git_ha->v;
	git_ha->cur = v->nvis - 1;
	while (git_ha->cur && v->ln[v->vis[git_ha->cur]].len < 2) git_ha->cur--;
	while (git_ha->cur && memcmp(v->pool.s + v->ln[v->vis[git_ha->cur]].off, "@@", 2)) git_ha->cur--;
	git_key(&e, 's');
	diff_staged("V s from a.txt's hunk to b.txt's", "-3\n+three\n");
	/* read again after a write (s on a.txt in the status), 0.txt changed
	   outside since: lines come and go above point */
	v = diff_setup(NULL, "+three");
	free(run("cd '%s' && echo changed > 0.txt", repo));
	settle();
	Aux *a = git_ha;
	git_ha = NULL;
	R()->cur = vis_line(&R()->st, "\xe2\x97\x8b modified   a.txt");
	git_key(&e, 's');
	git_ha = a;
	settle();
	if (git_ha->cur >= v->nvis || strncmp(v->pool.s + v->ln[v->vis[git_ha->cur]].off, "+three", 6))
		fail("diff-reread", "s on a.txt", "point left +three");
	git_free();
}

/* the heading of path's file in the one list, "" none */
static const char *heading(const char *path)
{
	const View *v = &R()->st;
	int f = sec_file(v, sec_top(v, T_CHANGES), path);
	return f < 0 ? "" : v->pool.s + v->ln[v->sec[f].start].off;
}

/* point on path's heading, or a selection from line a to line b, then key k */
static void key_on(const char *path, const char *a, const char *b, int k)
{
	View *v = &R()->st;
	int f = sec_file(v, sec_top(v, T_CHANGES), path);
	CHECK(f >= 0);
	R()->cur = sec_vis_of(v, v->sec[f].start);
	if (a) {
		size_t x = vis_line(v, a), y = vis_line(v, b);
		CHECK(!strncmp(v->pool.s + v->ln[v->vis[x]].off, a, strlen(a)) && !strncmp(v->pool.s + v->ln[v->vis[y]].off, b, strlen(b)));
		keys_visual(&e, 'V', x);
		R()->cur = y;
	}
	e.msg[0] = 0;
	git_key(&e, k);
	settle();
}

/* Each kind of change git status knows, in the one list: a file staged
   in part (f.txt), a mode change staged and an edit not (m.sh), a rename
   staged and an edit not (new.txt), a file added empty and written since
   (empty.txt), one staged whole (w.txt), a deletion (del.txt, folded), an
   intent to add (n.txt).  Their marks and the Commit line by git status;
   s on the file staged whole, u on the intent to add, a selection from
   a mode change's line, g u. */
static void kinds_check(void)
{
	free(run("rm -rf '%s' && mkdir -p '%s' && cd '%s' && git init -q -b main --template= . && git config user.name T "
	         "&& git config user.email t@e && seq 1 30 > f.txt && seq 1 5 > m.sh && seq 1 5 > old.txt && seq 1 3 > del.txt "
	         "&& seq 1 3 > w.txt && git add . && git commit -qm init && sed -i 's/^2$/two/' f.txt && git add f.txt "
	         "&& sed -i 's/^25$/twentyfive/' f.txt && chmod +x m.sh && git add m.sh && echo more >> m.sh "
	         "&& git mv old.txt new.txt && echo tail >> new.txt && touch empty.txt && git add empty.txt && echo x > empty.txt "
	         "&& rm del.txt && echo n > n.txt && git add -N n.txt && sed -i 's/^1$/one/' w.txt && git add w.txt", repo, repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	const View *v = &R()->st;
	int c = sec_top(v, T_CHANGES);
	if (R()->cur != sec_vis_of(v, v->sec[c + 1].start)) fail("kinds", "", "the first point not on the first file");
	char *o = run("cd '%s' && '%s' --no-optional-locks status --porcelain=v2", repo, realgit);
	Step st = { .keys = "" };
	commit_line("kinds", &st, o);
	free(o);
	const char *want[][2] = { { "f.txt", "\xe2\x97\x90 modified   f.txt  (2 of 4 staged)" }, { "m.sh", "\xe2\x97\x90 " },
	                          { "new.txt", "\xe2\x97\x90 " }, { "empty.txt", "\xe2\x97\x90 " }, { "w.txt", "\xe2\x9c\x93 " },
	                          { "del.txt", "\xe2\x97\x8b " }, { "n.txt", "\xe2\x97\x8b " } };
	for (size_t k = 0; k < sizeof want / sizeof *want; k++)
		if (strncmp(heading(want[k][0]), want[k][1], strlen(want[k][1]))) fail("kinds", "", "%s's heading: %s", want[k][0], heading(want[k][0]));
	int d = sec_file(v, c, "del.txt");
	if (d < 0 || !v->sec[d].hidden) fail("kinds", "", "del.txt's deletion shown open");
	git_key(&e, 'g'); git_key(&e, 'u');
	if (R()->cur != sec_vis_of(v, v->sec[c].start)) fail("kinds", "g u", "point not on Changes");
	key_on("w.txt", NULL, NULL, 's');
	if (strcmp(e.msg, "Already staged")) fail("kinds", "s on w.txt", "echo \"%s\"", e.msg);
	key_on("n.txt", NULL, NULL, 'u');
	o = run("cd '%s' && '%s' --no-optional-locks status --porcelain=v2 -- n.txt", repo, realgit);
	if (strcmp(e.msg, "Unstaged n.txt") || strcmp(o, "? n.txt\n")) fail("kinds", "u on n.txt", "echo \"%s\", status %s", e.msg, o);
	free(o);
	key_on("m.sh", "  \xe2\x9c\x93 old mode 100644", "    +more", 's');
	o = run("cd '%s' && '%s' --no-optional-locks diff --name-only -- m.sh", repo, realgit);
	if (strcmp(e.msg, "Staged m.sh") || *o) fail("kinds", "V s from m.sh's mode", "echo \"%s\", unstaged %s", e.msg, o);
	free(o);
	git_free();
}

/* a submodule is listed when its commit moved, not for edits inside it
   (which git reads every file of it to find: with an index it can't read
   it fails, and no untracked file is listed), and SPC g d on the work
   tree says the same */
static void submodule_check(void)
{
	for (int moved = 0; moved < 2; moved++) {
		free(run("rm -rf '%s' && mkdir -p '%s/lib' && cd '%s' && git init -q -b main --template= . && git config user.name T "
		         "&& git config user.email t@e && echo a > a.txt && cd lib && git init -q -b main --template= . && git config user.name T "
		         "&& git config user.email t@e && echo l > l.txt && git add . && git commit -qm l && cd .. && git add . 2>/dev/null "
		         "&& git commit -qm init && echo b >> a.txt && echo n > new.txt && cd lib && echo m >> l.txt && if [ %d = 1 ]; then git commit -qam m; else echo x > .git/index; fi",
		         repo, repo, repo, moved));
		git_free();
		CHECK(git_status(&e, repo) == 0);
		settle();
		if (!*heading("a.txt") || !*heading("new.txt") || !*heading("lib") != !moved)
			fail("submodule", moved ? "commit in it" : "edit in it", "new.txt's heading: %s, lib's: %s", heading("new.txt"), heading("lib"));
		git_key(&e, 'd'); git_key(&e, 'w');
		settle();
		while (git_ha && git_ha->busy) CHECK(loop_once(20) == 0);
		if (!git_ha || !strstr(git_ha->v.text.s, "a.txt") || !strstr(git_ha->v.text.s, "lib") != !moved)
			fail("submodule", "d w", "%s", moved ? "lib not in the diff" : "lib in the diff");
	}
	git_free();
}

/* a conflict whose file the other side deleted: listed, with who did what
   (the cached diff's "* Unmerged path", magit's note) */
static void conflict_check(void)
{
	free(run("rm -rf '%s' && mkdir -p '%s' && cd '%s' && git init -q -b main --template= . && git config user.name T "
	         "&& git config user.email t@e && seq 1 3 > a.txt && git add . && git commit -qm init && git checkout -qb side "
	         "&& git rm -q a.txt && git commit -qm gone && git checkout -q main && echo more >> a.txt && git commit -qam more "
	         "&& { git merge side >/dev/null 2>&1 || true; }", repo, repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	char *o = run("cd '%s' && '%s' --no-optional-locks status --porcelain=v2", repo, realgit);
	Step st = { .keys = "" };
	commit_line("conflict-deleted", &st, o);
	free(o);
	if (!strstr(heading("a.txt"), "unmerged   a.txt (deleted by them)")) fail("conflict-deleted", "", "a.txt's heading: %.40s", heading("a.txt"));
	git_free();
}

/* A selection in the one list through a change outside it (0.txt, above
   it in the list): on, its ends on their lines, in keys' own copy too
   (one more key through keys_feed); a write then ends it there too. */
static void visual_check(void)
{
	free(run("rm -rf '%s' && mkdir -p '%s' && cd '%s' && git init -q -b main --template= . && git config user.name T "
	         "&& git config user.email t@e && seq 1 5 > a.txt && echo 0 > 0.txt && git add . && git commit -qm five "
	         "&& sed -i 's/^2$/two/; s/^4$/four/' a.txt", repo, repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	View *v = &R()->st;
	keys_visual(&e, 'V', vis_line(v, "    +two"));
	R()->cur = vis_line(v, "    -4");
	free(run("cd '%s' && echo changed > 0.txt", repo));
	settle();
	keys_feed(&e, 'j', 0);
	const char *a = e.ks.vline < v->nvis ? v->pool.s + v->ln[v->vis[e.ks.vline]].off : "";
	if (!e.ks.visual || strncmp(a, "    +two", 8) || strncmp(v->pool.s + v->ln[v->vis[R()->cur]].off, "    -4", 6))
		fail("visual-outside", "$ echo changed > 0.txt", "Visual %d from \"%.8s\"", e.ks.visual, a);
	git_key(&e, 's');
	settle();
	keys_feed(&e, 'j', 0);
	if (e.ks.visual) fail("visual-outside", "s", "Visual mode is still on after a write");
	keys_visual(&e, 0, 0);
	git_free();
}

/* an event on the work tree's own directory (touch .) after one that does
   not count: the directory's change counts, as any other in the tree */
static void top_check(void)
{
	free(run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' >/dev/null 2>&1 && cd '%s' && echo '*.o' > .gitignore "
	         "&& git add .gitignore && git commit -qm ign && touch x.o", repo, repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	unsigned long v = R()->ver;
	free(run("cd '%s' && touch x.o && touch .", repo));
	settle();
	if (R()->ver == v) fail("touch-top", "", "touch . did not move the version");
	git_free();
}

/* reads that cannot start (a full process table) say so, never show a
   clean tree */
static void shows(const char *name, const char *keys, const char *t)
{
	const View *v = &R()->st;
	const Line *l = &v->ln[v->vis[vis_line(v, t)]];
	if (l->len != strlen(t) || memcmp(v->pool.s + l->off, t, l->len)) fail(name, keys, "no line \"%s\"", t);
}

static int sleeper_ended;
static void on_sleeper(void *ctx, int stream, const char *b, size_t n) { (void)ctx; (void)b; (void)n; sleeper_ended += stream == 0; }
static void full_check(void)
{
	fresh();
	int id[40], k = 0;
	char *argv[] = { "sleep", "5", NULL };
	while (k < 40 && (id[k] = proc_spawn(argv, "/", on_sleeper, NULL)) >= 0) k++;
	CHECK(k > 2);
	proc_kill(id[--k]);                        /* room for status, not for the reads after it */
	while (sleeper_ended < 1) CHECK(loop_once(50) == 0);
	free(run("cd '%s' && git commit -q --allow-empty -m Full", repo));
	R()->dirty = 1;
	git_schedule(R());
	for (int i = 0; i < 200 && (R()->busy || R()->dirty); i++) CHECK(loop_once(20) == 0);
	if (R()->busy || strcmp(e.msg, "git: cannot run git")) fail("full-process-table", "", "busy %d, echo \"%s\"", R()->busy, e.msg);
	for (int i = 0; i < k; i++) proc_kill(id[i]);
	while (sleeper_ended < k + 1) CHECK(loop_once(50) == 0);
	R()->dirty = 1;                            /* the log that could not be read is, the next time */
	git_schedule(R());
	settle();
	shows("full-process-table", "", "Head:     main Full");
	git_free();
}
#endif

static void stale_check(void)
{
	char *o = run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1", repo, repo);
	free(o);
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	git_key(&e, 10); git_key(&e, 10);          /* on "modified   a.txt" */
	o = run("cd '%s' && echo more >> a.txt", repo);
	free(o);
	CHECK(loop_once(50) == 0);                 /* the change is seen, its read not yet done */
	git_key(&e, 's');
	settle();
	if (strcmp(e.msg, "git: the repository changed since it was shown; nothing done"))
		fail("stale", "s", "echo \"%s\"", e.msg);
	o = run("cd '%s' && '%s' --no-optional-locks diff --cached --name-only", repo, realgit);
	if (strcmp(o, "b.txt\n")) fail("stale", "s", "staged: %s", o);
	free(o);
	git_free();
}

/* keys in one burst: each waits as long as main.c would keep it */
static void burst(const char *k, int slowly)
{
	for (; *k; k++) {
		for (int i = 0; i < 400 && git_hold(&e, *k); i++) CHECK(loop_once(50) == 0);
		git_key(&e, *k);
		if (slowly) settle();
	}
	settle();
}

static void staged_is(const char *name, const char *keys, const char *want)
{
	char *o = run("cd '%s' && '%s' --no-optional-locks diff --cached --name-only", repo, realgit);
	if (strcmp(o, want)) fail(name, keys, "staged: %s, echo \"%s\"", o, e.msg);
	free(o);
}

/* Git.tla Kept and Lands (Davy, 2026-12-23: "Stage, move down, stage again
   always stages both"), and what does not wait */
static void hold_check(void)
{
	for (int slowly = 1; slowly >= 0; slowly--) {
		free(run("rm -rf '%s' && sh src/git/mkrepo.sh '%s' 2>&1 && cd '%s' && printf 'x\n' > d.txt", repo, repo, repo));
		git_free();
		CHECK(git_status(&e, repo) == 0);
		settle();
		burst("\n\ns\n\n\n\ns", slowly);
		staged_is(slowly ? "slowly" : "hold", "s s", "a.txt\nb.txt\nd.txt\n");
	}
	/* the refresh after an outside change is not our command's: no wait */
	free(run("cd '%s' && echo more >> a.txt", repo));
	for (int i = 0; i < 400 && !R()->busy; i++) CHECK(loop_once(20) == 0);
	CHECK(R()->busy && !git_hold(&e, 10));
	settle();
	/* an outside change before the first: neither acts (ActsOnSeen) */
	free(run("sh src/git/mkrepo.sh '%s' 2>&1", repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	git_key(&e, 10); git_key(&e, 10);
	git_key(&e, 's');
	CHECK(git_hold(&e, 10) && git_hold(&e, 's') && !git_hold(&e, KEY_CTRL_C));
	/* a key that is not for the git window goes on: a : line's, a map's or
	   an operator's second */
	e.mode = MODE_CMDLINE; CHECK(!git_hold(&e, 's')); e.mode = MODE_NORMAL;
	e.ks.pending = 1; CHECK(!git_hold(&e, 's')); e.ks.pending = 0;
	git_key(&e, KEY_CTRL_C);                   /* git not heard of again: the way out */
	CHECK(R()->busy && !git_hold(&e, 10) && !git_hold(&e, 's'));
	settle();
	CHECK(!git_hold(&e, 10));
	git_key(&e, 'l'); git_key(&e, 'l');        /* the log, still being read: the same */
	CHECK(git_hold(&e, 10));
	git_key(&e, KEY_CTRL_C);
	settle();
	CHECK(!git_hold(&e, 10));
	git_key(&e, 'q');
	git_key(&e, 'u');
	settle();
	free(run("cd '%s' && echo more >> a.txt", repo));
	burst("sss", 0);                           /* nor a third, on the list as read again */
	staged_is("hold-outside", "s s s", "b.txt\n");
	free(run("cd '%s' && echo more >> a.txt", repo));
	burst("s\n\n\ns", 0);
	staged_is("hold-outside", "s s", "b.txt\n");
	/* chosen while the list is read again (g r), then an outside change: it
	   is dropped, and the keys after it do not wait to act on a list not seen */
	git_key(&e, 'g'), git_key(&e, 'r'), git_key(&e, 's');
	CHECK(R()->busy && R()->qn == 1);
	free(run("cd '%s' && echo more >> a.txt", repo));
	for (int i = 0; i < 400 && R()->qn; i++) CHECK(loop_once(20) == 0);
	CHECK(R()->busy && !git_hold(&e, 10));
	settle();
#ifndef _WIN32
	/* Ctrl-C ends a diff's git that hangs (the shim), or settle() waits a minute */
	free(run("touch '%s'.hang", gitlog));
	git_key(&e, 'd'); git_key(&e, 'u');
	for (int i = 0; i < 20; i++) CHECK(loop_once(20) == 0);
	CHECK(git_hold(&e, 10));
	git_key(&e, KEY_CTRL_C);
	settle();
	git_key(&e, 'q');
#endif
	/* a commit's message is being written: s is refused, movements and Ctrl-C pass */
	burst("cc", 0);
	for (int i = 0; i < 400 && R()->editing != 2; i++) CHECK(loop_once(20) == 0);
	CHECK(!git_hold(&e, 's') && !git_hold(&e, 10));
	git_key(&e, 's');
	if (strcmp(e.msg, "git: finish or cancel the commit message first")) fail("hold-commit", "s", "echo \"%s\"", e.msg);
	git_editor_done(R(), 0);
	CHECK(R()->editing == 3 && git_hold(&e, 's') && !git_hold(&e, 10) && !git_hold(&e, KEY_CTRL_C));
	git_key(&e, 'g'); CHECK(!git_hold(&e, 's')); git_key(&e, 's');   /* gs: a movement */
	settle();
	CHECK(!git_hold(&e, 's'));
	git_free();
}

#ifndef _WIN32
/* what s leaves unread is read again when it moved: a commit, a tag (one
   named as the index is), and all of it where nothing is watched; where
   the watch hears nothing of it (a network folder), what status says of the
   branch moved it, and g r reads the rest (GitLog.tla) */
static void refs_check(void)
{
	static const char *const cmd[] = { "git commit -qm Outside", "git tag index",
		/* more changes than inotify holds, then a tag among those lost: status tells of a commit, not of it */
		"seq -f n/%g 8000 | xargs touch && git tag -d index && git tag late",
		/* the same commit, no longer ahead */
		"git update-ref refs/remotes/origin/main HEAD" };
	static const char *const line[] = { "Head:     main Outside", "Tag:      index", "Tag:      late", "Recent commits" };
	static const char *const how[] = { "refs", "refs-blind", "refs-deaf" };
	for (int blind = 0; blind < 3; blind++) {
		free(run("sh src/git/mkrepo.sh '%s' 2>&1 && mkdir '%s/n' && touch '%s/n/0'", repo, repo, repo));
		git_free();
		CHECK(git_status(&e, repo) == 0);
		CHECK(R()->nproc == 1);        /* the first diffs wait for the watch, or a change before it is missed */
		if (blind) R()->watched = 1;   /* never starts watching */
		settle();
		for (int i = 0; i < 4; i++) {
			free(run("cd '%s' && %s", repo, cmd[i]));
			if (blind == 2) R()->blind = 0;
			if (blind == 2 && (i == 1 || i == 2)) { git_key(&e, 'g'); git_key(&e, 'r'); }
			else if (blind) { R()->dirty = 1; git_schedule(R()); }
			settle();
			shows(how[blind], cmd[i], line[i]);
		}
	}
	git_free();
}

/* a file made beside ignored ones, in a directory that holds no others */
static void ignored_check(void)
{
	free(run("sh src/git/mkrepo.sh '%s' 2>&1 && cd '%s' && echo '*.o' > .gitignore && mkdir o && touch o/x.o", repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	settle();
	free(run("touch '%s/o/new.c'", repo));
	settle();
	shows("ignored", "", "\xe2\x97\x8b untracked  o/");
	git_free();
}

/* c c with nothing staged asks, as magit-commit-assert (Davy, 2026-12-28:
   "Why do I get git failed when I try to commit my changes?"); and git's
   reason is said where it gave it on stdout */
static void commit_check(void)
{
	static const char *const setup[] = { "git reset -q", "git reset -q --hard", "git reset -q --hard && rm c.txt",
		/* a conflict: nothing is asked, git says what it lacks */
		"git reset -q --hard && git checkout -qb x HEAD~1 && echo x >> b.txt && git commit -qam x && git checkout -q main && { git cherry-pick x >/dev/null 2>&1 || true; }",
		/* unstaged since, unseen */
		"true" };
	static const char *const want[] = { "Nothing staged.  Commit all uncommitted changes? (y or n) ", "Nothing staged: s stages a new file",
		"Nothing staged", "fatal: Exiting because of an unresolved conflict.", "no changes added to commit (use \"git add\" and/or \"git commit -a\")" };
	for (size_t i = 0; i < sizeof setup / sizeof *setup; i++) {
		free(run("sh src/git/mkrepo.sh '%s' 2>&1 && cd '%s' && %s", repo, repo, setup[i]));
		git_free();
		CHECK(git_status(&e, repo) == 0);
		if (i == 4) R()->watched = 1;      /* never starts watching */
		settle();
		if (i == 4) free(run("cd '%s' && git reset -q", repo));
		git_key(&e, 'c'); git_key(&e, 'c');
		settle();
		if (strcmp(e.msg, want[i])) fail("commit", setup[i], "echo \"%s\"", e.msg);
		if (i) continue;
		git_key(&e, 'y');
		for (int k = 0; k < 400 && R()->editing != 2; k++) CHECK(loop_once(20) == 0);
		FILE *f = fopen(R()->editmsg, "w");
		CHECK(f);
		fputs("All\n", f);
		fclose(f);
		git_editor_done(R(), 1);
		settle();
		shows("commit", "c c y", "Head:     main All");
		staged_is("commit", "c c y", "");
		char *o = run("cd '%s' && '%s' --no-optional-locks diff --name-only", repo, realgit);
		if (*o) fail("commit", "c c y", "not committed: %s", o);
		free(o);
	}
	/* a merge that changes no file, begun where the watch hears nothing: git commits it unasked */
	free(run("sh src/git/mkrepo.sh '%s' 2>&1 && cd '%s' && git reset -q --hard && git checkout -qb x HEAD~1 && git commit -q --allow-empty -m x "
	         "&& git checkout -q main", repo, repo));
	git_free();
	CHECK(git_status(&e, repo) == 0);
	R()->watched = 1;
	settle();
	free(run("cd '%s' && git merge -q --no-commit -s ours x 2>/dev/null", repo));
	R()->blind = 0;
	R()->dirty = 1;
	git_schedule(R());
	settle();
	shows("commit", "a merge outside", "Merging x (1)");
	git_key(&e, 'c'); git_key(&e, 'c');
	for (int k = 0; k < 400 && R()->editing != 2; k++) CHECK(loop_once(20) == 0);
	if (R()->editing != 2) fail("commit", "c c in a merge", "echo \"%s\"", e.msg);
	git_free();
}

/* The one list (Davy, 2026-12-11) against git itself, on random files: a
   file's base (HEAD), index and work tree each edited from the one before;
   now and then a second file, staged whole or untracked.  After the
   refresh and after each of a few random s, u or x (y) on a line, a hunk's
   heading, a file's heading or a Visual selection:
   - every changed line of git diff --cached and git diff is shown exactly
     once, in its diff's order (build_changes);
   - the shown hunks are a diff from HEAD to the work tree: their lines,
     read as HEAD's (context, removed) and the work tree's (context, added,
     a staged addition the work tree kept), applied by git apply to HEAD's
     file give the work tree's (the headers' counts, each line's wl);
   - the key moved the marks it should: s marks what it selected, u
     unmarks it, x takes away the unstaged lines selected (the staged ones
     with none); a line and its undoing cancel; per mark and text, the
     added lines less the removed ones are what the key leaves.
   GIT_ONE_N cases (60), seed SEED (1). */

static void put(const char *name, const char *text)
{
	char p[PATH_MAX + 32];
	snprintf(p, sizeof p, "%s/%s", repo, name);
	FILE *f = fopen(p, "w");
	CHECK(f);
	fputs(text, f);
	fclose(f);
}

/* text edited at random: lines dropped, changed, added */
static void edit(const char *from, char *to, size_t n)
{
	to[0] = 0;
	for (const char *p = from; *p; ) {
		const char *nl = strchr(p, '\n');
		size_t len = nl ? (size_t)(nl - p) : strlen(p);
		int k = (int)rnd(10), w = (int)rnd(100);
		size_t o = strlen(to);
		if (k == 0) {}                                                         /* dropped */
		else if (k == 1) snprintf(to + o, n - o, "%.*sx\n", (int)len, p);      /* changed */
		else snprintf(to + o, n - o, "%.*s\n", (int)len, p);
		o = strlen(to);
		if (k == 2) snprintf(to + o, n - o, "n%d\n", w);                      /* added */
		p += len + (nl != NULL);
	}
}

typedef struct { char mark, sign; char text[64]; } Chg;

/* the changed lines shown for path: mark ('s' staged), sign, text */
static int changes(const View *v, const char *path, Chg *c, int max)
{
	int n = 0, t = sec_top(v, T_CHANGES), f = sec_file(v, t, path);
	for (size_t l = f < 0 ? 0 : v->sec[f].start + 1; f >= 0 && l < v->sec[f].end && n < max; l++) {
		char g = sec_sign(v, l);
		if (!v->ln[l].src || (g != '+' && g != '-')) continue;
		const char *s = v->pool.s + v->ln[l].off;
		size_t k = s[2] == ' ' ? 5 : 7;
		c[n].mark = s[2] == ' ' ? ' ' : 's';
		c[n].sign = g;
		snprintf(c[n].text, sizeof c[n].text, "%.*s", (int)(v->ln[l].len - k), s + k);
		n++;
	}
	return n;
}

/* per mark and text: added less removed */
static int net(const Chg *c, int n, char mark, const char *text)
{
	int k = 0;
	for (int i = 0; i < n; i++) if (c[i].mark == mark && !strcmp(c[i].text, text)) k += c[i].sign == '+' ? 1 : -1;
	return k;
}

static void one_views(const char *what, const char *head, const char *wt)
{
	Repo *r = R();
	const View *v = &r->st, *src = &r->src;
	/* every changed line of both diffs once, in its order */
	size_t last[2] = { 0, 0 }, seen = 0, all = 0;
	for (size_t l = 0; l < v->nln; l++) {
		size_t x = v->ln[l].src;
		if (!x--) continue;
		int k = sec_at(src, x);
		while (k >= 0 && src->sec[k].parent > 0) k = src->sec[k].parent;
		int s = src->sec[k].type == T_STAGED;
		if (x < last[s]) fail("one", what, "line %zu of the diff shown after line %zu", x, last[s]);
		last[s] = x;
		seen += sec_sign(src, x) == '+' || sec_sign(src, x) == '-';
	}
	for (size_t l = 0; l < src->nln; l++) {
		int k = sec_at(src, l);
		all += k >= 0 && src->sec[k].type == T_HUNK && (sec_sign(src, l) == '+' || sec_sign(src, l) == '-')
			&& src->pool.s[src->ln[src->sec[k].start].off] == '@';
	}
	if (seen != all) fail("one", what, "%zu changed lines shown, the diffs have %zu", seen, all);
	/* the faces (sec_render): a staged mark green, a sign its diff face */
	for (size_t i = 0, o = 0; i < v->nvis; o = (size_t)(strchr(v->text.s + o, '\n') - v->text.s) + 1, i++) {
		const Line *ln = &v->ln[v->vis[i]];
		char g = sec_sign(v, v->vis[i]);
		/* a file's mark, a hunk's heading, the list's heading */
		int k = sec_at(v, v->vis[i]), head = k >= 0 && v->sec[k].start == v->vis[i];
		const char *t = v->pool.s + ln->off;
		unsigned char fw = !head ? 0 : v->sec[k].type == T_CHANGES ? FACE_MARKUP_HEADING : v->sec[k].type == T_HUNK ? FACE_DIFF_DELTA
			: v->sec[k].type != T_FILE ? 0 : !memcmp(t, "\xe2\x9c\x93", 3) ? FACE_DIFF_PLUS
			: !memcmp(t, "\xe2\x97\x90", 3) ? FACE_MARKUP_HEADING_3 : FACE_COMMENT;
		if (fw && v->face.s[o + (v->sec[k].type == T_HUNK ? 2 : 0)] != fw) fail("one", what, "the face of heading %zu", i);
		if (!ln->src || (g != '+' && g != '-')) continue;
		int staged = v->pool.s[ln->off + 2] != ' ';
		if (v->face.s[o + (staged ? 6 : 4)] != (g == '+' ? FACE_DIFF_PLUS : FACE_DIFF_MINUS) || (staged && v->face.s[o + 2] != FACE_DIFF_PLUS))
			fail("one", what, "the faces of line %zu", i);
	}
	/* the shown hunks of f.txt as a diff from HEAD to the work tree */
	int f = sec_file(v, sec_top(v, T_CHANGES), "f.txt");
	if (f < 0) { if (strcmp(head, wt)) fail("one", what, "f.txt changed and not shown"); return; }
	/* its heading's mark: ✓ all staged, ◐ some (n of m), ○ none */
	Chg c[512];
	int nc = changes(v, "f.txt", c, 512), ns = 0;
	for (int i = 0; i < nc; i++) ns += c[i].mark == 's';
	char want[64];
	snprintf(want, sizeof want, ns == nc ? "\xe2\x9c\x93 " : ns ? "\xe2\x97\x90 " : "\xe2\x97\x8b ");
	if (strncmp(v->pool.s + v->ln[v->sec[f].start].off, want, strlen(want))) fail("one", what, "f.txt's mark, %d of %d lines staged", ns, nc);
	snprintf(want, sizeof want, "  (%d of %d staged)", ns, nc);
	if ((ns && ns < nc) != (strstr(v->pool.s + v->ln[v->sec[f].start].off, want) != NULL)) fail("one", what, "f.txt's count, %d of %d", ns, nc);
	Str p = { 0 };
	int any = 0;                           /* a + or - line: git apply refuses a hunk of context alone */
	str_addz(&p, "--- a/f.txt\n+++ b/f.txt\n");
	for (int h = f + 1; h < v->sec[f].after; h = v->sec[h].after) {
		long hs, hc = 1, ws, wc = 1;
		const char *hd = sec_value(v, h), *pl = strchr(hd, '+'), *cm;
		CHECK(sscanf(hd, "@@ -%ld", &hs) == 1 && pl && sscanf(pl, "+%ld", &ws) == 1);
		if ((cm = strchr(hd + 3, ',')) && cm < pl) hc = strtol(cm + 1, NULL, 10);
		if ((cm = strchr(pl, ',')) && cm < strstr(pl, " @@")) wc = strtol(cm + 1, NULL, 10);
		size_t b = v->sec[h].start + 1, z = v->sec[h].end, wend = v->ln[b].wl + (size_t)wc;
		long nh = 0, nw = 0;
		char hdr[96];
		snprintf(hdr, sizeof hdr, "@@ -%ld,%ld +%ld,%ld @@\n", hs, hc, ws, wc);
		str_addz(&p, hdr);
		for (size_t l = b, was = 0; l < z; l++) {
			const char *s = v->pool.s + v->ln[l].off;
			char g = sec_sign(v, l);
			int staged = s[2] != ' ';
			/* "\ No newline at end of file": the line before as shown */
			if (g == '\\') { if (was) str_addz(&p, "\\ No newline at end of file\n"); continue; }
			int inw = l + 1 < z ? v->ln[l + 1].wl > v->ln[l].wl : v->ln[l].wl < wend;
			size_t q = l - 1;                  /* the line before, past a "\ No newline" */
			while (q > b && sec_sign(v, q) == '\\') q--;
			int inh = g == ' ' || (g == '-' && staged)
				|| (g == '-' && !(l > b && sec_sign(v, q) == '+' && v->pool.s[v->ln[q].off + 2] != ' ' && v->ln[l].wl == v->ln[q].wl));
			if (g == '+' && !staged && !inw) fail("one", what, "an unstaged addition not in the work tree");
			/* as git diff: what went before what came */
			if (g == '-' && staged && l > b && sec_sign(v, q) == '+' && v->pool.s[v->ln[q].off + 2] == ' ')
				fail("one", what, "a staged removal after an unstaged addition");
			was = inh || inw;
			if (!was) continue;
			/* a work-tree line's wl is its number there (Enter visits it) */
			if (inw && v->ln[l].wl != (size_t)(ws + nw)) fail("one", what, "line %zu's work-tree line %zu, not %ld", l, v->ln[l].wl, ws + nw);
			nh += inh; nw += inw; any |= inh != inw;
			str_addz(&p, inh && inw ? " " : inh ? "-" : "+");
			size_t k = staged ? 7 : 5;
			str_add(&p, s + k, v->ln[l].len - k);
			str_add(&p, "\n", 1);
		}
		if (nh != hc || nw != wc) fail("one", what, "hunk %s holds %ld and %ld lines", hd, nh, nw);
	}
	char d[PATH_MAX + 16];
	snprintf(d, sizeof d, "%s/apply", tmp);
	free(run("rm -rf '%s' && mkdir -p '%s'", d, d));
	char fp[PATH_MAX + 32];
	snprintf(fp, sizeof fp, "%s/f.txt", d);
	FILE *o = fopen(fp, "w");
	CHECK(o);
	fputs(head, o);
	fclose(o);
	snprintf(fp, sizeof fp, "%s/p.diff", d);
	o = fopen(fp, "w");
	CHECK(o);
	fwrite(p.s, 1, p.n, o);
	fclose(o);
	char *got = any ? run("cd '%s' && '%s' apply p.diff 2>&1 && cat f.txt", d, realgit) : strdup(head);
	if (strcmp(got, wt)) fail("one", what, "the shown diff makes\n%s\nthe work tree is\n%s\ndiff\n%s", got, wt, p.s);
	free(got);
	str_free(&p);
}

static void one_case(int i)
{
	static char base[4096], idx[4096], wt[4096];
	base[0] = 0;
	int n = 3 + (int)rnd(25);
	for (int k = 0; k < n; k++) snprintf(base + strlen(base), sizeof base - strlen(base), "%c%d\n", "abcdef"[rnd(6)], k);
	edit(base, idx, sizeof idx);
	edit(idx, wt, sizeof wt);
	/* now and then a text without its final newline ("\ No newline") */
	for (char *t[] = { base, idx, wt }, **x = t; x < t + 3; x++)
		if (!rnd(4) && **x) (*x)[strlen(*x) - 1] = 0;
	if (!strcmp(base, wt)) return;
	free(run("rm -rf '%s' && mkdir -p '%s'", repo, repo));
	free(run("cd '%s' && git init -q -b main --template= . && git config user.name T && git config user.email t@e", repo));
	put("f.txt", base);
	put("g.txt", "g\n");
	free(run("cd '%s' && git add f.txt g.txt && git commit -qm base", repo));
	put("f.txt", idx);
	free(run("cd '%s' && git add f.txt", repo));
	put("f.txt", wt);
	int extra = (int)rnd(3);
	if (extra == 1) { put("g.txt", "g\nh\n"); free(run("cd '%s' && git add g.txt", repo)); }
	if (extra == 2) put("u.txt", "u\n");
	git_free();
	git_headless = 1;
	keys_visual(&e, 0, 0);
	CHECK(git_status(&e, repo) == 0);
	settle();
	char what[64];
	snprintf(what, sizeof what, "case %d", i);
	one_views(what, base, wt);
	/* g.txt folded stays folded through the refreshes (magit-section-cache-visibility) */
	int g = sec_file(&R()->st, sec_top(&R()->st, T_CHANGES), "g.txt");
	if (g >= 0) { R()->cur = sec_vis_of(&R()->st, R()->st.sec[g].start); git_key(&e, KEY_TAB); settle(); }
	for (int step = 0, f0 = fails; step < 3 && fails == f0; step++) {
		Repo *r = R();
		View *v = &r->st;
		if (g >= 0 && ((g = sec_file(v, sec_top(v, T_CHANGES), "g.txt")) < 0 || !v->sec[g].hidden)) fail("one", what, "g.txt unfolded");
		Chg before[512], after[512];
		int nb = changes(v, "f.txt", before, 512);
		int f = sec_file(v, sec_top(v, T_CHANGES), "f.txt");
		if (f < 0) break;
		/* where: 0 a line, 1 a hunk's heading, 2 the file's heading, 3 a selection */
		int where = (int)rnd(4), key = "sux"[rnd(3)];
		size_t b = v->sec[f].start, z = v->sec[f].end - 1;
		if (where != 2) {
			int h = f + 1 + 0, nh = 0, hs[64];
			for (h = f + 1; h < v->sec[f].after && nh < 64; h = v->sec[h].after) hs[nh++] = h;
			if (!nh) break;
			h = hs[rnd((unsigned)nh)];
			b = v->sec[h].start; z = v->sec[h].end - 1;
			if (where != 1) {
				b = v->sec[h].start + 1 + rnd((unsigned)(v->sec[h].end - v->sec[h].start - 1));
				z = where == 0 ? b : b + rnd((unsigned)(v->sec[h].end - b));
			}
		}
		/* the lines it selects, by their place among the changed lines */
		int sel[512] = { 0 }, ci = 0, any = 0;
		for (size_t l = v->sec[f].start; l < v->sec[f].end; l++) {
			char g = sec_sign(v, l);
			if (!v->ln[l].src || (g != '+' && g != '-')) continue;
			sel[ci] = l >= b && l <= z && (where != 0 || l == b);
			any |= sel[ci];
			ci++;
		}
		r->cur = sec_vis_of(v, where == 3 ? z : b);
		keys_visual(&e, where == 3 ? 'V' : 0, where == 3 ? sec_vis_of(v, b) : 0);
		snprintf(what, sizeof what, "case %d step %d %c %s", i, step, key, (const char *[]){ "line", "hunk", "file", "lines" }[where]);
		char *was = run("cd '%s' && '%s' --no-optional-locks diff --cached", repo, realgit), *wwas = run("cat '%s/f.txt'", repo);
		char *vwas = strdup(v->text.s ? v->text.s : "");
		e.msg[0] = 0;
		git_key(&e, key);
		if (git_prompt() == P_YN) git_key(&e, 'y');
		settle();
		char *now = run("cat '%s/f.txt'", repo), *idxnow = run("cd '%s' && '%s' --no-optional-locks diff --cached", repo, realgit);
		/* magit-refresh-buffer deactivates the mark after a write; a key
		   that did nothing leaves the selection to be changed */
		if (e.ks.visual && (strcmp(was, idxnow) || strcmp(now, wwas))) fail("one", what, "Visual mode is still on after a write");
		one_views(what, base, now);
		int na = changes(&r->st, "f.txt", after, 512);
		/* what each selected line becomes: x takes the unstaged ones
		   away, or with none the staged ones */
		int unst = 0, mixed = 0;
		for (int k = 0; k < nb; k++) { unst |= sel[k] && before[k].mark == ' '; mixed |= before[k].mark == ' '; }
		/* x on staged lines of a file with unstaged ones: magit-discard-apply
		   reverts the index, then the work tree with --reject, which may
		   keep it (a .rej beside): only the staged lines are known */
		int loose = key == 'x' && !unst && mixed;
		Chg want[512];
		int nw = 0;
		for (int k = 0; k < nb; k++) {
			Chg c = before[k];
			if (sel[k] || where == 2) {
				if (key == 's') c.mark = 's';
				else if (key == 'u') c.mark = ' ';
				else if ((c.mark == ' ') == (unst != 0)) continue;
			}
			want[nw++] = c;
		}
		for (int k = 0; k < nw; k++)
			for (const char *m = loose ? "s" : " s"; *m; m++)
				if (net(want, nw, *m, want[k].text) != net(after, na, *m, want[k].text))
					fail("one", what, "\"%s\" %s: %d net, the key should leave %d", want[k].text, *m == 's' ? "staged" : "unstaged",
					     net(after, na, *m, want[k].text), net(want, nw, *m, want[k].text));
		/* a line that only gains or loses its final newline shows as -X
		   and +X (git diff): net nothing, so not new */
		for (int k = 0; k < na && !loose; k++) {
			int ok = !net(after, na, 's', after[k].text) && !net(after, na, ' ', after[k].text);
			for (int j = 0; j < nw && !ok; j++) ok = !strcmp(want[j].text, after[k].text);
			if (!ok) fail("one", what, "\"%s\" is new", after[k].text);
		}
		if (!any && where != 2 && strcmp(was, idxnow) && key != 'x') fail("one", what, "nothing selected, the index changed");
		if (!e.msg[0]) fail("one", what, "no message");
		free(was); free(wwas); free(now); free(idxnow);
		if (fails != f0)
			fprintf(stderr, "base\n%s\nindex\n%s\nwork tree\n%s\nselected lines %zu-%zu of the view\n%s\nafter\n%s\n", base, idx, wt, b, z, vwas, r->st.text.s);
		free(vwas);
		if (fails != f0) break;
	}
	git_free();
}

static void one_check(void)
{
	const char *sn = getenv("SEED"), *nn = getenv("GIT_ONE_N");
	rng += sn ? strtoull(sn, NULL, 10) : 1;
	int n = nn ? atoi(nn) : 60, f0 = fails;
	for (int i = 0; i < n && fails - f0 < 5; i++) one_case(i);
}
#endif

int main(void)
{
#ifdef _WIN32
	/* on Z:, which the bridge's shell sees too (run) */
	snprintf(tmp, sizeof tmp, "Z:%s", getenv("TEST_TMP"));
#else
	snprintf(tmp, sizeof tmp, "/tmp/homeros-git-XXXXXX");
	CHECK(mkdtemp(tmp));
#endif
	snprintf(repo, sizeof repo, "%s/repo", tmp);
	char trash[PATH_MAX + 8], scratch[PATH_MAX + 16];
	snprintf(trash, sizeof trash, "%s/data", tmp);
	snprintf(scratch, sizeof scratch, "%s/scratch", tmp);
	FILE *sf = fopen(scratch, "w");
	CHECK(sf);
	fclose(sf);
	/* record.py's environment */
	for (size_t i = 0; i < sizeof ENV / sizeof *ENV; i++) setenv(ENV[i][0], ENV[i][1], 1);
	setenv("XDG_DATA_HOME", trash, 1);
#ifdef _WIN32
	snprintf(realgit, sizeof realgit, "git");
	snprintf(gitlog, sizeof gitlog, "%s/gitlog", tmp);
#else
	/* git as the editor runs it, through a shim that logs each run */
	char *g = run("command -v git");
	g[strcspn(g, "\n")] = 0;
	snprintf(realgit, sizeof realgit, "%s", g);
	free(g);
	snprintf(gitlog, sizeof gitlog, "%s/gitlog", tmp);
	char bin[PATH_MAX + 8], shim[PATH_MAX + 16], path[8192];
	snprintf(bin, sizeof bin, "%s/bin", tmp);
	CHECK(!mkdir(bin, 0700));
	snprintf(shim, sizeof shim, "%s/git", bin);
	FILE *sh = fopen(shim, "w");
	CHECK(sh);
	fprintf(sh, "#!/bin/sh\necho \"$*\" >> '%s'\nrm '%s'.hang 2>&- && exec sleep 60\nexec '%s' \"$@\"\n", gitlog, gitlog, realgit);
	fclose(sh);
	CHECK(!chmod(shim, 0700));
	snprintf(path, sizeof path, "%s:%s", bin, getenv("PATH") ? getenv("PATH") : "/usr/bin:/bin");
	setenv("PATH", path, 1);
#endif
	CHECK(core_open(&e, scratch) == 0);
	e.msg[0] = 0;
	e.rows = 60; e.cols = 100;
	git_editor(&e);

	FILE *f = fopen("src/git/traces.txt", "r");
	CHECK(f);
	static char line[1 << 16];
	static Step steps[32];
	static char *states[32][7];
	char *name = NULL, *setup = NULL, *only = getenv("GIT_SCENARIO");
	int n = 0, done = 0;
	char *cur[7] = { 0 };
	for (;;) {
		char *l = fgets(line, sizeof line, f);
		if (l) l[strcspn(l, "\n")] = 0;
		if (!l || l[0] == '@') {
#ifdef _WIN32
			/* not under Wine: MinGit's shell cannot start a second program
			   there (show_open's and stash_go's scripts; measured, 3 runs),
			   and Windows has no executable bit (modechange) */
			static const char *const wine_not[] = { "show-commit", "stash-show", "stash", "stash-msg", "modechange" };
			for (size_t i = 0; name && i < sizeof wine_not / sizeof *wine_not; i++)
				if (!strcmp(name, wine_not[i])) { free(name); name = NULL; skipped++; }
#endif
			if (name && (!only || !strcmp(only, name))) { scenario(name, setup, steps, n, states); done++; }
#ifndef _WIN32
			struct stat a, b;
			if (name && !only && !strcmp(name, "discard-untracked") && !stat("/dev/shm", &a) && !stat(tmp, &b) && a.st_dev != b.st_dev) {
				/* the trash on another file system: copied, then deleted (rename-file) */
				char shm[] = "/dev/shm/hgtrashXXXXXX", *old = strdup(getenv("XDG_DATA_HOME"));
				CHECK(mkdtemp(shm) && old);
				setenv("XDG_DATA_HOME", shm, 1);
				scenario(name, setup, steps, n, states);
				setenv("XDG_DATA_HOME", old, 1);
				free(old);
				free(run("rm -rf '%s'", shm));
			}
#endif
			if (name && !only && !strcmp(name, "discard-staged-hunk")) {
				/* b.txt's stat out of date in the index, its content not:
				   apply --index refuses it unless the write refreshes first */
				char t[4096];
				snprintf(t, sizeof t, "%s%stouch -d 2030-01-01 b.txt", setup ? setup : "", setup ? "; " : "");
				scenario(name, t, steps, n, states);
			}
			if (name && !only && !strcmp(name, "stage-file")) {
				/* Git.tla Truthful without the watches (the "nowatch" variant) */
				nowatch = 1;
				scenario(name, setup, steps, n, states);
				nowatch = 0;
			}
			for (int s = 0; s < n; s++) {
				free(steps[s].keys); free(steps[s].echo);
				for (int i = 0; i < steps[s].nw; i++) for (int j = 0; j < steps[s].w[i].n; j++) free(steps[s].w[i].line[j]);
				for (int k = 0; k < 7; k++) free(states[s][k]);
			}
			memset(steps, 0, sizeof steps);
			free(name); free(setup);
			name = setup = NULL;
			n = 0;
			for (int k = 0; k < 7; k++) { free(cur[k]); cur[k] = strdup(""); }
			if (!l) break;
			name = strdup(l + 2);
			continue;
		}
		if (l[0] == '$') setup = strdup(unesc(l + 2));
		else if (l[0] == '>') {
			CHECK(n < 32);
			steps[n++].keys = strdup(unesc(l + 2));
			for (int k = 0; k < 7; k++) states[n - 1][k] = strdup(cur[k]);
		} else if (l[0] == 'w') {
			Step *st = &steps[n - 1];
			CHECK(st->nw < MAXW);
			TWin *w = &st->w[st->nw++];
			char *b1 = strchr(l + 2, '|'), *b2 = b1 ? strchr(b1 + 1, '|') : NULL;
			CHECK(b2);
			*b1 = *b2 = 0;
			snprintf(w->buf, sizeof w->buf, "%s", l + 2);
			w->sel = atoi(b1 + 1);
			w->row = b2[1] == '-' ? -1 : atoi(b2 + 1);
		} else if (l[0] == '|') {
			Step *st = &steps[n - 1];
			TWin *w = &st->w[st->nw - 1];
			if (w->n < MAXL) w->line[w->n++] = strdup(unesc(l + 2));
		} else if (l[0] == 'e') steps[n - 1].echo = strdup(unesc(l + 2));
		else if (l[0] == 's') {
			char *k = l + 2, *v = strchr(k, ' ');
			CHECK(v);
			*v++ = 0;
			for (int i = 0; i < 7; i++)
				if (!strcmp(k, SKEY[i])) { free(states[n - 1][i]); states[n - 1][i] = strdup(unesc(v)); free(cur[i]); cur[i] = strdup(v); }
		}
	}
	fclose(f);
	free(name); free(setup);
	for (int k = 0; k < 7; k++) free(cur[k]);
	CHECK(done > 0);
	/* the checks' repositories have no a.txt: a buffer a scenario left on it
	   would say so (E211) over the echo a check reads */
	for (Buf *b = e.bufs, *nx; b; b = nx) {
		nx = b->next;
		if (strcmp(b->path, scratch)) CHECK(!core_buf_delete(&e, b->nr, 1));
	}
	if (!only) {
#ifndef _WIN32
		/* the tags trace needs describe: 5 is reached, never passed */
		CHECK(maxproc == 5);
		lock_check();
#endif
		stale_check();
		hold_check();
		prompt_check(1);
		prompt_check(0);
		gone_check();
#ifndef _WIN32
		free_check();
#endif
		worktree_check();
		again_check();
		bury_check();
	loading_check();
#ifndef _WIN32
		full_check();
		top_check();
		one_check();
		diff_region_check();
		visual_check();
		kinds_check();
		submodule_check();
		conflict_check();
		refs_check();
		ignored_check();
		commit_check();
#endif
		unmerged_check();
	}
	core_free(&e);
	char *o = run("rm -rf '%s'", tmp);
	free(o);
	if (fails) { fprintf(stderr, "%d differences from magit\n", fails); return 1; }
	printf("test_git: %d scenarios as magit", done);
	if (skipped) printf(" (%d not under Wine)", skipped);
	putchar('\n');
	return 0;
}
