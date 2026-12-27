/* A pull request (Enter on one in the inbox): what still blocks the merge,
   its text and comments, and the diff in its language's colours with each
   comment under its line.  The diff is Git's own (page_git): the commits
   are fetched, no branch or file of yours changes.  Both sites' answers
   become one Pr, which view shows.

   Reviewing: comments are drafts in a file of .git until R sends them, by
   the rules of design/specs/Review.tla. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "file.h"
#include "tools.h"
#include "syntax.h"
#include "gitint.h"
#include "forge.h"

enum { Q_GITHUB, Q_PR, Q_ROUNDS, Q_THREADS, Q_PLAIN, Q_RULES, Q_ME, Q_CHANGES, Q_DIFF, Q_MOVED };

/* what a question was about, for page_failed */
static const char *what(int kind)
{
	static const char *const w[] = { "The pull request was", "The pull request was", "Its pushes were", "Comments were",
		"Comments were", "The rules for a merge were", "Your name was", "The changed files were", "The diff was", "The drafts' lines were" };
	return w[kind];
}

/* its strings are offsets into Pr.s, each ending in a NUL */
typedef struct { size_t who, body; long at; int mine; } Said;
typedef struct {
	size_t key, path;          /* path "" : on the pull request itself */
	int open, old, left, talk; /* old: its line has changed since; left: on the old side;
	                              talk: nobody settles it (GitHub's on the whole pull request) */
	long line, born;           /* 0: on the file; born: as it was when the comment was made */
	size_t node;               /* GitHub's name for it */
	int draft;                 /* yours, not sent: the key is the thread it answers, or "" */
	size_t on, now;            /* its file's text in Git: the one its line born is of, the one line is of */
	int a, z;                  /* its comments, [a, z) of Pr.said */
	size_t at;                 /* the line of Pr.diff it stands under; a file's heading; 0 not in the diff */
} Thread;
typedef struct {
	int parsed, closed;
	Str s;
	size_t title, who, from, to, body;
	long at;
	Rich facts;                /* what blocks the merge, each ending in '\n' */
	Thread *th; int nth; size_t cth;
	Said *said; int nsaid; size_t csaid;
	View diff;                 /* parse_diff's sections */
	Str face, bg;              /* a face and a background for each byte of its pool */
	size_t coloured;           /* bytes that got their language's colours */
	int files, digits;         /* how many; the widest line number */
	size_t node, ref;          /* GitHub's name for it; the ref to check it out from */
	int own, vote, will;       /* it is yours; Azure DevOps' vote of yours, 0 none; the one that follows the comments */
	char head[65];             /* the commit read */
	char sent[65];             /* a request about that commit went out, its outcome not known yet */
	long known;                /* the newest comment on the site when it did: what it brought is newer */
	Str marks;                 /* the files read: "ID BLOB PATH\n" each, of every pull request; PATH as in JSON:
	                              a name may hold a line break */
} Pr;

/* --- the parts ------------------------------------------------------------------ */

static size_t keep(Page *p, const char *s)
{
	Pr *r = p->data;
	size_t at = r->s.n;
	if (str_add(&r->s, s, strlen(s) + 1)) { p->r.bad = 1; return 0; }
	return at;
}

static size_t keep_at(Page *p, const Doc *d, int o, const char *path) { return keep(p, page_str(p, d, doc_at(d, o, path))); }

/* room for one more of *v; NULL out of memory */
static void *more(Page *p, void **v, int *n, size_t *cap, size_t size)
{
	if (sec_grow(v, cap, (size_t)*n + 1, size)) { p->r.bad = 1; return NULL; }
	return memset((char *)*v + (size_t)(*n)++ * size, 0, size);
}

static Thread *thread(Page *p, const char *key, const char *path)
{
	Pr *r = p->data;
	size_t k = keep(p, key), f = keep(p, path);
	Thread *t = more(p, (void **)&r->th, &r->nth, &r->cth, sizeof *t);
	if (t) *t = (Thread){ .key = k, .path = f, .open = 1, .a = r->nsaid, .z = r->nsaid };
	return t;
}

static void say(Page *p, Thread *t, const Doc *d, int c, const char *who, const char *text, const char *when)
{
	Pr *r = p->data;
	size_t w = keep_at(p, d, c, who), b = keep_at(p, d, c, text);
	Said *s = t ? more(p, (void **)&r->said, &r->nsaid, &r->csaid, sizeof *s) : NULL;
	if (!s) return;
	*s = (Said){ w, b, page_time(p, d, doc_at(d, c, when)), p->site.az ? az_me(p, d, doc_at(d, c, "author")) : !strcmp(r->s.s + w, p->me) };
	t->z = r->nsaid;
}

static void fact(Page *p, int mark, const char *s)
{
	Rich *o = &((Pr *)p->data)->facts;
	put_mark(o, mark);
	putz(o, FACE_COMMENT, s);
	putz(o, FACE_NONE, "\n");
}

static void count_fact(Page *p, int mark, int n, const char *one, const char *many)
{
	char c[64];
	snprintf(c, sizeof c, "%d %s", n, n == 1 ? one : many);
	fact(p, mark, c);
}

/* unmet: the site still asks for a review, whatever the counts say (code
   owners, a rule whose count it does not tell) */
static void approvals(Page *p, int unmet, int need, int got)
{
	if (unmet && need > got) count_fact(p, M_WAIT, need - got, "approval to go", "approvals to go");
	else if (unmet) fact(p, M_WAIT, "a review is still required");
	else if (got) count_fact(p, M_OK, got, "approval", "approvals");
}

static void build_fact(Page *p, int mark)
{
	static const char *const w[] = { "", "build passed", "build running", "build waits", "build failed" };
	if (mark) fact(p, mark, w[mark]);
}

static void open_fact(Page *p)
{
	const Pr *r = p->data;
	int n = 0;
	for (int i = 0; i < r->nth; i++) n += r->th[i].open && !r->th[i].talk;
	if (n) count_fact(p, M_WAIT, n, "comment open", "comments open");
}

/* a commit's name: hexadecimal digits, so never an option of git's */
static const char *commit(Page *p, const Doc *d, int o, const char *path, char out[65])
{
	const char *s = page_str(p, d, doc_at(d, o, path));
	size_t n = strspn(s, "0123456789abcdef");
	snprintf(out, 65, "%s", n >= 40 && n <= 64 && !s[n] ? s : "");
	return out;
}

/* --- GitHub: one GraphQL question ------------------------------------------------- */

#define SAID "author{login} body createdAt"
#define QUERY "query($o:String!,$r:String!,$n:Int!){viewer{login} repository(owner:$o,name:$r){pullRequest(number:$n){" \
	"id isCrossRepository title body state isDraft createdAt author{login} headRefName baseRefName headRefOid baseRefOid mergeable reviewDecision" \
	" baseRef{refUpdateRule{requiredApprovingReviewCount}}" \
	" latestOpinionatedReviews(first:50){nodes{author{login} state}}" \
	" commits(last:1){nodes{commit{statusCheckRollup{state}}}}" \
	" comments(last:100){totalCount nodes{databaseId " SAID "}}" \
	" reviews(last:50){totalCount nodes{databaseId " SAID "}}" \
	" reviewThreads(last:100){totalCount nodes{id isResolved isOutdated path line originalLine diffSide comments(first:100){totalCount nodes{databaseId " SAID "}}}}}}}"

static void gh_ask(Page *p)
{
	Str b = { 0 };
	if (str_addf(&b, "{\"query\":\"" QUERY "\",\"variables\":{\"o\":\"%s\",\"r\":\"%s\",\"n\":%lld}}", p->site.org, p->site.repo, p->id)) p->r.bad = 1;
	else page_ask(p, Q_GITHUB, 0, b.s, GH_API);
	str_free(&b);
}

static int gh_pr(const Doc *d) { return d ? doc_at(d, 0, "data.repository.pullRequest") : -1; }

/* a list the site cut: it has more than it sent */
static int cut(const Doc *d, int o, const char *list)
{
	int l = doc_at(d, o, list), a = doc_at(d, l, "nodes");
	return a >= 0 && json_int(d->s.s, d->t, doc_at(d, l, "totalCount")) > d->t[a].n;
}

/* comments on the whole pull request: its talk, and what reviews say */
static void gh_talk(Page *p, const Doc *d, int a, const char *key)
{
	for (int k = 0, c; (c = json_at(d->t, a, k)) >= 0; k++) {
		char id[48];
		if (!*page_str(p, d, doc_at(d, c, "body"))) continue;
		snprintf(id, sizeof id, "%s%lld", key, page_id(p, d, doc_at(d, c, "databaseId")));
		Thread *t = thread(p, id, "");
		if (t) t->talk = 1;
		say(p, t, d, c, "author.login", "body", "createdAt");
	}
}

static void github(Page *p, const Doc *d, int n)
{
	Pr *r = p->data;
	char c;
	snprintf(p->me, sizeof p->me, "%s", page_str(p, d, doc_at(d, 0, "data.viewer.login")));
	r->title = keep_at(p, d, n, "title"); r->who = keep_at(p, d, n, "author.login"); r->body = keep_at(p, d, n, "body");
	r->own = !strcmp(r->s.s + r->who, p->me);
	r->node = keep_at(p, d, n, "id");
	commit(p, d, n, "headRefOid", r->head);
	r->from = keep_at(p, d, n, "headRefName"); r->to = keep_at(p, d, n, "baseRefName");
	r->at = page_time(p, d, doc_at(d, n, "createdAt"));
	r->closed = *page_str(p, d, doc_at(d, n, "state")) != 'O';
	if (r->closed) fact(p, M_NONE, *page_str(p, d, doc_at(d, n, "state")) == 'M' ? "merged" : "closed");
	if (json_true(d->s.s, d->t, doc_at(d, n, "isDraft"))) fact(p, M_WAIT, "draft");
	if (!strcmp(page_str(p, d, doc_at(d, n, "mergeable")), "CONFLICTING")) fact(p, M_BAD, "conflicts with its target");
	build_fact(p, gh_mark(page_str(p, d, doc_at(d, n, "commits.nodes.0.commit.statusCheckRollup.state"))));
	int a = doc_at(d, n, "latestOpinionatedReviews.nodes"), v, got = 0;
	for (int k = 0; (v = json_at(d->t, a, k)) >= 0; k++) {
		c = *page_str(p, d, doc_at(d, v, "state"));
		got += c == 'A';
		if (c != 'C') continue;
		char t[128];
		snprintf(t, sizeof t, "%s wants changes", page_str(p, d, doc_at(d, v, "author.login")));
		fact(p, M_BAD, t);
	}
	/* no rule needs a review: reviewDecision is null */
	approvals(p, *page_str(p, d, doc_at(d, n, "reviewDecision")) == 'R',
	          (int)json_int(d->s.s, d->t, doc_at(d, n, "baseRef.refUpdateRule.requiredApprovingReviewCount")), got);
	gh_talk(p, d, doc_at(d, n, "comments.nodes"), "issuecomment-");
	gh_talk(p, d, doc_at(d, n, "reviews.nodes"), "pullrequestreview-");
	a = doc_at(d, n, "reviewThreads.nodes");
	int less = cut(d, n, "comments") | cut(d, n, "reviews") | cut(d, n, "reviewThreads");
	for (int k = 0, t; (t = json_at(d->t, a, k)) >= 0; k++) {
		char id[48];
		snprintf(id, sizeof id, "discussion_r%lld", page_id(p, d, doc_at(d, t, "comments.nodes.0.databaseId")));
		Thread *h = thread(p, id, page_str(p, d, doc_at(d, t, "path")));
		if (!h) return;
		h->open = !json_true(d->s.s, d->t, doc_at(d, t, "isResolved"));
		h->old = json_true(d->s.s, d->t, doc_at(d, t, "isOutdated"));
		h->left = *page_str(p, d, doc_at(d, t, "diffSide")) == 'L';
		h->line = json_int(d->s.s, d->t, doc_at(d, t, "line"));
		if (h->line < 0) h->line = 0;
		h->born = json_int(d->s.s, d->t, doc_at(d, t, "originalLine"));
		h->node = keep_at(p, d, t, "id");
		less |= cut(d, t, "comments");
		for (int i = 0, m; (m = json_at(d->t, doc_at(d, t, "comments.nodes"), i)) >= 0; i++) say(p, h, d, m, "author.login", "body", "createdAt");
	}
	if (less) fact(p, M_WAIT, "more comments on the site");
	open_fact(p);
}

/* --- Azure DevOps ------------------------------------------------------------------- */

#define PULL AZ_API "git/repositories/%s/pullRequests/%lld"

/* the newest push: its commits, which its comments' lines are asked for */
static int az_push(const Doc *d)
{
	int n = d ? doc_at(d, 0, "value") : -1;
	return n >= 0 && d->t[n].type == 'a' ? json_at(d->t, n, d->t[n].n - 1) : -1;
}

static void az_ask(Page *p, int round)
{
	const Site *s = &p->site;
	const Doc *d;
	int push;
	if (round == 0) {
		page_ask(p, Q_PR, 0, NULL, PULL "?api-version=7.1", s->org, s->proj, s->repo, p->id);
		page_ask(p, Q_ME, 0, NULL, "https://dev.azure.com/%s/_apis/connectionData", s->org);
		page_ask(p, Q_ROUNDS, 0, NULL, PULL "/iterations?api-version=7.1", s->org, s->proj, s->repo, p->id);
	} else if (round == 1 && (d = page_doc(p, Q_PR, 0))) {
		const char *proj = page_str(p, d, doc_at(d, 0, "repository.project.id"));
		page_ask(p, Q_RULES, 0, NULL, AZ_API "policy/evaluations?artifactId=vstfs:///CodeReview/CodeReviewId/%.*s/%lld&api-version=7.1-preview.1",
		         s->org, s->proj, (int)strspn(proj, "0123456789abcdefABCDEF-"), proj, p->id);
		if ((push = az_push(d = page_doc(p, Q_ROUNDS, 0))) >= 0) {
			page_ask(p, Q_CHANGES, 0, NULL, PULL "/iterations/%lld/changes?$top=2000&api-version=7.1", s->org, s->proj, s->repo, p->id,
			         page_id(p, d, doc_at(d, push, "id")));
			page_ask(p, Q_THREADS, 0, NULL, PULL "/threads?$iteration=%lld&api-version=7.1", s->org, s->proj, s->repo, p->id,
			         page_id(p, d, doc_at(d, push, "id")));
		}
	} else if (round == 2 && page_doc(p, Q_PR, 0) && !page_doc(p, Q_THREADS, 0))
		/* the lines as they were when each comment was made */
		page_ask(p, Q_PLAIN, 0, NULL, PULL "/threads?api-version=7.1", s->org, s->proj, s->repo, p->id);
}

/* the branch's rules (its policies; their types' ids are the same everywhere) */
static void az_rules(Page *p, const Doc *d, int got)
{
	int unmet = 0, need = 0, build = M_NONE, e, a = d ? doc_at(d, 0, "value") : -1;
	for (int k = 0; d && (e = json_at(d->t, a, k)) >= 0; k++) {
		int c = doc_at(d, e, "configuration");
		if (!json_true(d->s.s, d->t, doc_at(d, c, "isEnabled")) || !json_true(d->s.s, d->t, doc_at(d, c, "isBlocking"))) continue;
		char s = *page_str(p, d, doc_at(d, e, "status"));
		int m = s == 'a' ? M_OK : s == 'r' || s == 'b' ? M_BAD : M_WAIT;
		if (!strcmp(page_str(p, d, doc_at(d, e, "status")), "running")) m = M_RUN;
		const char *type = page_str(p, d, doc_at(d, c, "type.id"));
		if (s == 'n') continue;                    /* notApplicable */
		if (!strcmp(type, "fa4e907d-c16b-4a4c-9dfa-4906e5d171dd")) {
			int n = (int)json_int(d->s.s, d->t, doc_at(d, c, "settings.minimumApproverCount"));
			unmet |= m != M_OK;
			if (n > need) need = n;
		} else if (!strcmp(type, "0609b952-1397-4640-95ec-e00a01b2c241")) build = page_worse(build, m);
		else if (m != M_OK && strcmp(type, "c6a1889d-b943-4856-b76f-9e46bb6b0df2")) fact(p, m, page_str(p, d, doc_at(d, c, "type.displayName")));
	}
	build_fact(p, build);
	approvals(p, unmet, need, got);
}

static void azure(Page *p, const Doc *d)
{
	Pr *r = p->data;
	const Doc *m = page_doc(p, Q_ME, 0), *g = page_doc(p, Q_ROUNDS, 0);
	if (m) snprintf(p->me, sizeof p->me, "%s", page_str(p, m, doc_at(m, 0, "authenticatedUser.id")));
	if (g) commit(p, g, az_push(g), "sourceRefCommit.commitId", r->head);
	r->title = keep_at(p, d, 0, "title"); r->who = keep_at(p, d, 0, "createdBy.displayName"); r->body = keep_at(p, d, 0, "description");
	r->from = keep(p, forge_branch(page_str(p, d, doc_at(d, 0, "sourceRefName"))));
	r->to = keep(p, forge_branch(page_str(p, d, doc_at(d, 0, "targetRefName"))));
	r->at = page_time(p, d, doc_at(d, 0, "creationDate"));
	const char *s = page_str(p, d, doc_at(d, 0, "status"));
	r->closed = strcmp(s, "active") != 0;
	if (r->closed) fact(p, M_NONE, *s == 'c' ? "merged" : s);
	if (json_true(d->s.s, d->t, doc_at(d, 0, "isDraft"))) fact(p, M_WAIT, "draft");
	if (!strcmp(page_str(p, d, doc_at(d, 0, "mergeStatus")), "conflicts")) fact(p, M_BAD, "conflicts with its target");
	int got = 0, v;
	char me[64], t[256];
	snprintf(me, sizeof me, "%s", page_str(p, d, doc_at(d, 0, "createdBy.id")));
	for (int k = 0; (v = json_at(d->t, doc_at(d, 0, "reviewers"), k)) >= 0; k++) {
		/* 10 approved, 5 with suggestions, -5 waits for the author, -10 rejected;
		   a group votes as its members do */
		char vote[8];
		snprintf(vote, sizeof vote, "%s", page_str(p, d, doc_at(d, v, "vote")));
		if (json_true(d->s.s, d->t, doc_at(d, v, "isContainer"))) continue;
		if (az_me(p, d, v)) r->vote = *vote && *vote != '0';
		if (*vote == '-') {
			int no = vote[1] == '1';
			snprintf(t, sizeof t, "%s %s", page_str(p, d, doc_at(d, v, "displayName")), no ? "rejects it" : "waits for changes");
			fact(p, M_BAD, t);
		} else if (*vote && *vote != '0') got += strcmp(page_str(p, d, doc_at(d, v, "id")), me) != 0;
	}
	az_rules(p, page_doc(p, Q_RULES, 0), got);
	if (!(d = page_doc(p, Q_THREADS, 0)) && !(d = page_doc(p, Q_PLAIN, 0))) return;
	for (int k = 0, h; (h = json_at(d->t, doc_at(d, 0, "value"), k)) >= 0; k++) {
		const char *f = page_str(p, d, doc_at(d, h, "threadContext.filePath"));
		Thread *q = NULL;
		char id[32];
		snprintf(id, sizeof id, "%ld", json_int(d->s.s, d->t, doc_at(d, h, "id")));
		if (json_true(d->s.s, d->t, doc_at(d, h, "isDeleted"))) continue;
		for (int i = 0, c; (c = json_at(d->t, doc_at(d, h, "comments"), i)) >= 0; i++) {
			if (json_true(d->s.s, d->t, doc_at(d, c, "isDeleted")) || !strcmp(page_str(p, d, doc_at(d, c, "commentType")), "system")) continue;
			if (!q) {
				f = page_str(p, d, doc_at(d, h, "threadContext.filePath"));
				if (!(q = thread(p, id, f + (*f == '/')))) return;
				s = page_str(p, d, doc_at(d, h, "status"));
				q->open = !strcmp(s, "active") || !strcmp(s, "pending");
				q->line = json_int(d->s.s, d->t, doc_at(d, h, "threadContext.rightFileEnd.line"));
				if (q->line < 1) {
					q->line = json_int(d->s.s, d->t, doc_at(d, h, "threadContext.leftFileEnd.line"));
					q->left = q->line > 0;
				}
				if (q->line < 1) q->line = 0;
				q->born = json_int(d->s.s, d->t, doc_at(d, h, q->left ? "pullRequestThreadContext.trackingCriteria.origLeftFileStart.line"
				                                                      : "pullRequestThreadContext.trackingCriteria.origRightFileStart.line"));
				if (q->born < 1) q->born = q->line;
			}
			say(p, q, d, c, "author.displayName", "content", "publishedDate");
		}
	}
	open_fact(p);
}

/* --- the diff ------------------------------------------------------------------------ */

/* .git/homeros-NAME, of the clone (a linked work tree's too) */
static int kept_path(const Page *p, const char *name, char *out)
{
	return p->repo && p->repo->common && snprintf(out, PATH_MAX, "%s/homeros-%s", p->repo->common, name) < PATH_MAX ? 0 : -1;
}

static const char *write_name(const Page *p, const char *what, char out[32]) { snprintf(out, 32, "%s-%lld", what, p->id); return out; }

/* Git's diff from where the two branches part to the newest commit.  The
   two are fetched when they are not here yet, into no branch of yours nor of
   origin's (--refmap=); a name Git would not take is refused: "a:b" writes b */
static void ask_diff(Page *p, const Doc *d, int o, const char *base, const char *head, const char *ref, const char *target)
{
	char a[65], b[65];
	if (!*commit(p, d, o, base, a) || !*commit(p, d, o, head, b)) return;
	page_git(p, Q_DIFF, 0,
	         "git cat-file -e \"$1^{commit}\" 2>/dev/null && git cat-file -e \"$2^{commit}\" 2>/dev/null"
	         " || { git check-ref-format \"$3\" && git check-ref-format \"$4\" || { echo 'It names a branch Git does not take' >&2; exit 1; }"
	         "; git fetch -q --no-tags --no-write-fetch-head --refmap= origin \"$3\" \"$4\" >&2; } || exit"
	         "; git diff --no-ext-diff --no-color --no-prefix --full-index -M \"$1...$2\"", a, b, ref, target, NULL);
}

/* Git's diff of each draft's file from the text its line is of to the newest
   one, for place(): only Git can tell a line from another with its text */
static void ask_moved(Page *p, const Doc *d, int o, const char *base, const char *head)
{
	char a[65], b[65], name[32], path[PATH_MAX];
	FileId id;
	if (!*commit(p, d, o, base, a) || !*commit(p, d, o, head, b) || kept_path(p, write_name(p, "drafts", name), path) || file_id(path, &id) || !id.exists) return;
	page_git(p, Q_MOVED, 0,
	         "m=$(git merge-base \"$1\" \"$2\"); while IFS=' ' read -r k n o f; do case $k in L) c=$m;; R) c=$2;; *) continue;; esac"
	         "; git diff --no-ext-diff --no-color --full-index -U0 \"$o\" \"$c:$f\" 2>/dev/null; done < \"$3\"; :", a, b, path, NULL);
}

/* where the site keeps the newest commit: its branch, or for a fork's, whose
   branch is not here, the pull request's own ref (Azure DevOps has only the
   merge it tried) */
static void ref_of(Page *p, const Doc *d, int n, char *ref, size_t size)
{
	const char *s = page_str(p, d, doc_at(d, n, p->site.az ? "sourceRefName" : "headRefName"));
	int fork = p->site.az ? doc_at(d, n, "forkSource") >= 0 : json_true(d->s.s, d->t, doc_at(d, n, "isCrossRepository"));
	if (fork || !*s) snprintf(ref, size, "refs/pull/%lld/%s", p->id, p->site.az ? "merge" : "head");
	else snprintf(ref, size, "refs/heads/%s", forge_branch(s));
}

static void ask(Page *p, int round)
{
	const Doc *d;
	int n;
	char ref[512], target[512];
	if (!p->data && !(p->data = calloc(1, sizeof(Pr)))) { p->r.bad = 1; return; }
	if (p->site.az) az_ask(p, round);
	else if (!round) gh_ask(p);
	if (round != 1 && round != 2) return;
	if ((n = gh_pr(d = page_doc(p, Q_GITHUB, 0))) >= 0) {
		if (round == 2) { ask_moved(p, d, n, "baseRefOid", "headRefOid"); return; }
		/* a merged one's branch can be gone: this ref stays */
		snprintf(ref, sizeof ref, "refs/pull/%lld/head", p->id);
		snprintf(target, sizeof target, "refs/heads/%s", page_str(p, d, doc_at(d, n, "baseRefName")));
		ask_diff(p, d, n, "baseRefOid", "headRefOid", ref, target);
	} else if ((n = az_push(d = page_doc(p, Q_ROUNDS, 0))) >= 0) {
		const Doc *h = page_doc(p, Q_PR, 0);
		if (round == 2) { ask_moved(p, d, n, "commonRefCommit.commitId", "sourceRefCommit.commitId"); return; }
		if (h) ref_of(p, h, 0, target, sizeof target);
		else snprintf(target, sizeof target, "refs/pull/%lld/merge", p->id);
		ask_diff(p, d, n, "commonRefCommit.commitId", "sourceRefCommit.commitId", target, target);
	}
}

/* '+', '-', ' ' or '\\' on a line of a hunk; 0 on any other, as a rename's */
static char sign(const Pr *r, size_t l)
{
	const View *v = &r->diff;
	if (l >= v->nln || !v->ln[l].len || v->sec[v->ln[l].sec].type != T_HUNK || v->sec[v->ln[l].sec].start == l) return 0;
	char c = v->pool.s[v->ln[l].off];
	return strchr("+- \\", c) ? c : 0;
}

/* the first line from l on that is on side's text of the file; its end if none */
static size_t line_of(const Pr *r, const Sec *file, size_t l, char side)
{
	while (l < file->end && sign(r, l) != ' ' && sign(r, l) != side) l++;
	return l;
}

/* The language's colours of one side of a file's lines, as its hunks have
   them (delta does the same): a hunk that starts inside a comment can come
   out wrong */
static void colour(Page *p, int file, char side)
{
	Pr *r = p->data;
	View *v = &r->diff;
	const Sec *s = &v->sec[file];
	Str t = { 0 };
	int any = 0;
	for (size_t l = s->start; (l = line_of(r, s, l + 1, side)) < s->end; ) {
		any |= sign(r, l) == side;
		if (str_add(&t, v->pool.s + v->ln[l].off + 1, v->ln[l].len - 1) || str_add(&t, "\n", 1)) { p->r.bad = 1; break; }
	}
	/* past 256 KB a side no colours, and none once 1 MB has them (0.4 s of
	   parsing), so that neither a generated file nor a huge change holds the page up */
	Text *x = any && t.n < 1 << 18 && r->coloured < 1 << 20 ? text_new(t.s, t.n) : NULL;
	Syntax *y = x ? syntax_open(sec_value(v, file), x) : NULL;
	char f[8192];
	if (y) {
		r->coloured += t.n;
		syntax_update(y, x, NULL, &(size_t){ 0 }, &(size_t){ 0 });
		size_t at = 0;
		for (size_t l = s->start; (l = line_of(r, s, l + 1, side)) < s->end; ) {
			for (size_t i = 0, n = v->ln[l].len - 1, k; i < n; i += k) {
				k = n - i < sizeof f ? n - i : sizeof f;
				syntax_faces(y, at + i, at + i + k, (unsigned char *)f);
				memcpy(r->face.s + v->ln[l].off + 1 + i, f, k);
			}
			at += v->ln[l].len;
		}
		syntax_free(y);
	}
	if (x) text_free(x);
	str_free(&t);
}

/* What changed within lines a and b: all but what they share at their
   start and end, in whole characters; nothing when they share only blanks
   (git's contrib/diff-highlight, highlight_pair) */
static void words(Pr *r, size_t a, size_t b)
{
	const Line *x = &r->diff.ln[a], *y = &r->diff.ln[b];
	const char *s = r->diff.pool.s + x->off, *t = r->diff.pool.s + y->off;
	size_t i = 1, n = x->len, m = y->len, shared = 0;
	while (i < n && i < m && s[i] == t[i]) shared |= s[i] != ' ' && s[i] != '\t', i++;
	while (i > 1 && ((i < n && (s[i] & 0xc0) == 0x80) || (i < m && (t[i] & 0xc0) == 0x80))) i--;
	while (n > i && m > i && s[n - 1] == t[m - 1]) shared |= s[n - 1] != ' ' && s[n - 1] != '\t', n--, m--;
	while (n < x->len && (s[n] & 0xc0) == 0x80) n++, m++;
	if (!shared) return;
	memset(r->bg.s + x->off + i, FACE_DIFF_DELETE_WORD, n - i);
	memset(r->bg.s + y->off + i, FACE_DIFF_ADD_WORD, m - i);
}

/* the diff's lines: their numbers (src the old side's, wl the new one's),
   faces and backgrounds, and the comments that stand under each */
static void wash(Page *p, const Doc *d)
{
	Pr *r = p->data;
	View *v = &r->diff;
	view_clear(v);
	if (sec_open(v, T_DIFF, NULL, 0, 0) < 0 || (r->files = parse_diff(v, d->s.s ? d->s.s : "", d->s.n, 0, NULL)) < 0
	    || str_add(&r->face, v->pool.s, v->pool.n) || str_add(&r->bg, v->pool.s, v->pool.n)) { p->r.bad = 1; return; }
	sec_close(v);
	memset(r->face.s, FACE_NONE, r->face.n);
	memset(r->bg.s, 0, r->bg.n);
	int file = 0;
	long at[4];
	size_t o = 0, n = 0, big = 0;
	for (size_t l = 0; l < v->nln; l++) {
		Line *q = &v->ln[l];
		const Sec *s = &v->sec[q->sec];
		if (s->type == T_FILE && s->start == l) {
			file = q->sec;
			colour(p, file, '-'); colour(p, file, '+');
		}
		if (s->type == T_HUNK && s->start == l) sec_counts(sec_value(v, q->sec), &at[0], &at[1], &at[2], &at[3]), o = (size_t)at[0], n = (size_t)at[2];
		char c = sign(r, l);
		if (c) {
			q->src = c == '+' ? 0 : o; q->wl = n;
			big = o > big ? o : big; big = n > big ? n : big;
			if (c == '-' || c == '+') memset(r->bg.s + q->off, c == '-' ? FACE_DIFF_DELETE_BG : FACE_DIFF_ADD_BG, q->len);
		}
		for (int i = 0; i < r->nth; i++) {
			Thread *h = &r->th[i];
			if (strcmp(r->s.s + h->path, sec_value(v, file)) || s->type != (c ? T_HUNK : T_FILE)) continue;
			if (!c || (h->line && (h->left ? c != '+' && o == (size_t)h->line : c != '-' && n == (size_t)h->line))) h->at = l + 1;
		}
		o += c == ' ' || c == '-'; n += c == ' ' || c == '+';
	}
	/* as many lines added as taken out: each is the other's new text */
	for (size_t l = 0, k, m; l < v->nln; l += k + m + !k) {
		for (k = m = 0; sign(r, l + k) == '-'; k++) {}
		while (k && sign(r, l + k + m) == '+') m++;
		for (size_t i = 0; k == m && i < k; i++) words(r, l + i, l + k + i);
	}
	for (r->digits = 4; big > 9999; big /= 10) r->digits++;
}

/* --- the files you have read ------------------------------------------------------------ */

/* its text into o; nothing when there is none */
static void kept_load(Page *p, const char *name, Str *o)
{
	char path[PATH_MAX], *s = NULL;
	size_t n = 0;
	FileId id;
	o->n = 0;
	if (kept_path(p, name, path) || file_load(path, &s, &n, &id)) return;
	if (str_add(o, s, n)) p->r.bad = 1;
	free(s);
}

static int kept_save(Editor *e, const Page *p, const char *name, const Str *o)
{
	char path[PATH_MAX], kept[PATH_MAX];
	if (kept_path(p, name, path)) return -1;
	if (!o->n) return file_remove(path), 0;
	Text *t = text_new(o->s, o->n);
	FileId now = { 0 };
	int r = !t || file_save(path, t, o->n, 0, &now, 1, kept, sizeof kept) == SAVE_ERR ? -1 : 0;
	text_free(t);
	if (r && e) core_msg(e, "Cannot write %s", path);
	return r;
}

/* the name in Git of a file's text on a side of the diff, "" none */
static const char *blob(const View *v, int file, int left, char out[65])
{
	const char *h = strstr(v->pool.s + v->sec[file].aux, "\nindex "), *b = h && !left ? strstr(h, "..") : NULL;
	b = b ? b + 2 : h && left ? h + 7 : "";
	snprintf(out, 65, "%.*s", (int)strspn(b, "0123456789abcdef"), b);
	return out;
}

/* a file's mark: its text's name in Git after the change, so that a push
   that changes the file makes it unread, and one that does not leaves it */
static int mark_of(Page *p, int file, Str *o)
{
	const View *v = &((Pr *)p->data)->diff;
	char b[65];
	const char *name = sec_value(v, file);
	return str_addf(o, "%lld %s ", p->id, blob(v, file, 0, b)) || str_addq(o, name, strlen(name)) < 0 || str_add(o, "\n", 1) ? -1 : 0;
}

static const char *marked(Page *p, int file)
{
	const Pr *r = p->data;
	Str m = { 0 };
	const char *s = r->marks.n && !mark_of(p, file, &m) ? r->marks.s : NULL;
	while (s && (s = strstr(s, m.s)) && s != r->marks.s && s[-1] != '\n') s++;
	str_free(&m);
	return s;
}

/* the marks without those of file (0: of this pull request), with it when
   add; read again first: another Homeros may have written them */
static void marks_put(Editor *e, Page *p, int file, int add)
{
	Pr *r = p->data;
	char id[32];
	Str o = { 0 }, m = { 0 };
	kept_load(p, "read", &r->marks);
	int n = snprintf(id, sizeof id, "%lld ", p->id), bad = file ? mark_of(p, file, &m) : 0, had = 0;
	const char *name = file && !bad ? strchr(m.s + n, ' ') : "";   /* " PATH\n" */
	for (const char *s = r->marks.n ? r->marks.s : "", *z; *s; s = z) {
		z = s + strcspn(s, "\n");
		z += *z == '\n';
		const char *f = strncmp(s, id, (size_t)n) ? NULL : strchr(s + n, ' ');
		int its = f && !strncmp(f, name, strlen(name));
		had |= its;
		if (!its) bad |= str_add(&o, s, (size_t)(z - s));
	}
	if (add && !bad) bad = str_add(&o, m.s, m.n);
	str_free(&m);
	if (!bad && (had || add)) {
		kept_save(e, p, "read", &o);
		str_free(&r->marks);
		r->marks = o;
	} else str_free(&o);
}

/* --- drafts: your comments that are not sent -------------------------------------------- */

/* .git/homeros-drafts-ID: "sent COMMIT TIME" while the outcome of a request
   is not known (Pr.sent, Pr.known); then for each draft "T thread", or "L"
   (the old side's) or "R" with the line, the name in Git of the text it is
   of and the path (ask_moved reads these); its text, each line after a tab */
static int drafts_save(Editor *e, Page *p)
{
	const Pr *r = p->data;
	const char *s = r->s.s;
	char name[32];
	Str o = { 0 };
	int bad = *r->sent ? str_addf(&o, "sent %s %ld\n", r->sent, r->known) : 0;
	for (const Thread *h = r->th; h < r->th + r->nth; h++) {
		if (!h->draft) continue;
		bad |= s[h->key] ? str_addf(&o, "T %s\n", s + h->key) : str_addf(&o, "%c %ld %s %s\n", h->left ? 'L' : 'R', h->line ? h->line : h->born,
		                                                                 s + (h->line ? h->now : h->on), s + h->path);
		for (const char *b = s + r->said[h->a].body, *z; ; b = z + 1) {
			z = b + strcspn(b, "\n");
			bad |= str_addf(&o, "\t%.*s\n", (int)(z - b), b);
			if (!*z) break;
		}
	}
	bad |= bad ? 1 : kept_save(e, p, write_name(p, "drafts", name), &o);
	str_free(&o);
	return bad;
}

static Thread *thread_of(Pr *r, const char *key)
{
	for (Thread *h = r->th; h < r->th + r->nth; h++) if (!h->draft && !strcmp(r->s.s + h->key, key)) return h;
	return NULL;
}

/* line n of the text on, in the text now, by Git's diffs of the drafts'
   files; 0: it is not there */
static long moved(Page *p, long n, const char *on, const char *now)
{
	char pair[140];
	long line = n, at[4];
	const Doc *d = page_raw(p, Q_MOVED, 0);
	if (!strcmp(on, now)) return n;
	snprintf(pair, sizeof pair, "\nindex %s..%s", on, now);
	const char *s = d && d->s.n ? strstr(d->s.s, pair) : NULL;
	if (!s || !*on) return 0;
	for (s++; (s = strchr(s, '\n')) && strncmp(++s, "diff ", 5); ) {
		if (strncmp(s, "@@ ", 3)) continue;
		sec_counts(s, &at[0], &at[1], &at[2], &at[3]);
		if (at[1] && n >= at[0] && n < at[0] + at[1]) return 0;
		if (n > at[0]) line += at[3] - at[1];
	}
	return line;
}

/* Where a draft stands now: under the thread it answers, or under its line,
   which a push may have moved; line 0 when that is not in the diff any more */
static void place(Page *p, Thread *h)
{
	Pr *r = p->data;
	const View *v = &r->diff;
	char now[65];
	h->at = 0;
	h->line = 0;
	if (r->s.s[h->key]) {
		const Thread *to = thread_of(r, r->s.s + h->key);
		if (to) h->at = to->at, h->line = to->line, h->path = to->path;
		return;
	}
	int f = r->files > 0 ? sec_file(v, 0, r->s.s + h->path) : -1;
	if (f < 0) return;
	h->at = v->sec[f].start + 1;
	h->now = keep(p, blob(v, f, h->left, now));
	long n = moved(p, h->born, r->s.s + h->on, now);
	for (size_t l = v->sec[f].start + 1; n && (l = line_of(r, &v->sec[f], l, h->left ? '-' : '+')) < v->sec[f].end; l++)
		if ((long)(h->left ? v->ln[l].src : v->ln[l].wl) == n) h->line = n, h->at = l + 1;
}

static void draft(Page *p, const char *key, int left, long line, const char *on, const char *path, const char *body)
{
	Pr *r = p->data;
	size_t b = keep(p, body), you = keep(p, "you"), o = keep(p, on);
	Thread *h = thread(p, key, path);
	Said *c = h ? more(p, (void **)&r->said, &r->nsaid, &r->csaid, sizeof *c) : NULL;
	if (!c) return;
	*c = (Said){ .who = you, .body = b };
	h->draft = 1; h->left = left; h->born = line; h->on = o; h->z = r->nsaid;
	place(p, h);
}

static void drop_draft(Pr *r, Thread *h)
{
	size_t i = (size_t)(h - r->th);
	memmove(h, h + 1, (size_t)--r->nth * sizeof *h - i * sizeof *h);
}

/* the site has draft h: the same words of yours at the same place, newer
   than all that was there before the request */
static int arrived(const Pr *r, const Thread *h)
{
	const char *s = r->s.s;
	for (const Thread *t = r->th; t < r->th + r->nth; t++) {
		int to = s[h->key] != 0;
		if (t->draft || (to ? strcmp(s + t->key, s + h->key) : strcmp(s + t->path, s + h->path) || t->left != h->left || t->born != h->born)) continue;
		for (int i = t->a + to; i < (to ? t->z : t->a + 1); i++) {
			const char *a = s + r->said[i].body, *b = s + r->said[h->a].body;
			for (; *a && (*a == *b || *a == '\r'); a++) b += *a == *b;
			if (r->said[i].mine && r->said[i].at > r->known && !*b && a[strspn(a, "\r\n ")] == 0) return 1;
		}
	}
	return 0;
}

static long newest(const Pr *r)
{
	long at = 0;
	for (int i = 0; i < r->nsaid; i++) if (r->said[i].at > at) at = r->said[i].at;
	return at;
}

/* The drafts from the file.  After a request whose outcome is not known
   (Review.tla's Look) those that the site has are drafts no more. */
static void drafts_load(Page *p)
{
	Pr *r = p->data;
	Str o = { 0 }, b = { 0 };
	char name[32], *z, *n;
	kept_load(p, write_name(p, "drafts", name), &o);
	for (char *s = o.n ? o.s : NULL; s && *s; s = z) {
		char *l = s, *on = "", *path = "";
		if ((z = strchr(s, '\n'))) *z++ = 0; else break;
		if (!strncmp(l, "sent ", 5)) {
			snprintf(r->sent, sizeof r->sent, "%.*s", (int)strcspn(l + 5, " "), l + 5);
			r->known = strtol(l + 5 + strcspn(l + 5, " "), NULL, 10);
			continue;
		}
		if (!strchr("TLR", *l) || l[1] != ' ') continue;
		long line = *l == 'T' ? 0 : strtol(l + 2, &on, 10);
		on += *on == ' ';
		path = on + strcspn(on, " ");
		if (*path) *path++ = 0;
		b.n = 0;
		for (; *z == '\t' && (n = strchr(z, '\n')); z = n + 1)
			if ((b.n && str_add(&b, "\n", 1)) || str_add(&b, z + 1, (size_t)(n - z - 1))) p->r.bad = 1;
		draft(p, *l == 'T' ? l + 2 : "", *l == 'L', line, on, path, b.n ? b.s : "");
	}
	str_free(&o); str_free(&b);
	if (!*r->sent) return;
	for (Thread *h = r->th; h < r->th + r->nth; ) if (h->draft && arrived(r, h)) drop_draft(r, h); else h++;
	/* your vote may stand on a commit you had not read: that stays said */
	if (r->vote && strcmp(r->sent, r->head)) {
		fact(p, M_BAD, "your vote may stand on commits you had not read: R votes again");
		r->known = newest(r);
	} else *r->sent = 0;
	drafts_save(NULL, p);
}

/* --- the page ------------------------------------------------------------------------- */

static void parse(Page *p)
{
	Pr *r = p->data;
	const Doc *d = page_doc(p, p->site.az ? Q_PR : Q_GITHUB, 0);
	int n = p->site.az ? d ? 0 : -1 : gh_pr(d);
	r->parsed = 1;
	keep(p, "");
	if (n < 0 || d->t[n].type != 'o') { r->title = 0; return; }
	char ref[512];
	ref_of(p, d, n, ref, sizeof ref);
	r->ref = keep(p, ref);
	if (p->site.az) azure(p, d);
	else github(p, d, n);
	if ((d = page_raw(p, Q_DIFF, 0)) && !p->r.bad) wash(p, d);
	kept_load(p, "read", &r->marks);
	if (r->closed) marks_put(NULL, p, 0, 0);
	drafts_load(p);
}

/* p->r as v's next line, on background bg from column x to column w */
static void tinted(Page *p, View *v, int bg, int x, int w)
{
	int c = p->r.t.n ? grid_width(p->r.t.s, p->r.t.n) : 0;
	size_t a = (size_t)x < p->r.t.n ? (size_t)x : p->r.t.n;
	for (; c < w; c++) putz(&p->r, FACE_NONE, " ");
	Str b = { 0 };
	for (size_t i = 0; i <= p->r.t.n; i++) if (str_add(&b, (const char[]){ i < a || i == p->r.t.n ? 0 : (char)bg }, 1)) p->r.bad = 1;
	page_line(p, v);
	if (p->r.bad || sec_bg(v, b.s)) p->r.bad = 1;
	str_free(&b);
}

static void indent(Rich *o, int n) { while (n-- > 0) putz(o, FACE_NONE, " "); }

/* the line in p->r with by at its right */
static void line(Page *p, View *v, Rich *by, int w)
{
	if (!by->bad) page_right(p, by->t.s, by->f.s, by->t.n, w);
	p->r.bad |= by->bad;
	rich_free(by);
	page_line(p, v);
}

/* a thread as a card under its line: who and when, the text, and whether
   it is open; settled ones are folded */
static void card(Page *p, View *v, const Thread *h, int x, int w)
{
	Pr *r = p->data;
	const char *s = r->s.s, *path = s + h->path;
	Rich *o = &p->r;
	if (w > x + 84) w = x + 84;
	/* a draft's name says so: it is no thread of the site's */
	char id[96];
	int k = h->draft ? snprintf(id, sizeof id, "draft %d", (int)(h - r->th)) : snprintf(id, sizeof id, "%s", s + h->key);
	if (sec_open(v, T_THREAD, id, (size_t)k, !h->open) < 0) { o->bad = 1; return; }
	for (int i = h->a; i < h->z; i++) {
		const Said *c = &r->said[i];
		const char *st = h->draft ? "draft" : i > h->a || h->talk ? "" : !h->open ? "resolved" : h->old ? "outdated" : "open";
		char f[16];
		indent(o, x + 1);
		putz(o, FACE_DASHBOARD_FROG, s + c->who); putz(o, FACE_COMMENT, "  ");
		if (!h->draft) { put_ago(p, o, FACE_COMMENT, c->at); putz(o, FACE_COMMENT, " ago"); }
		else if (s[h->key]) putz(o, FACE_COMMENT, "in answer");
		else if (!h->line) putz(o, FACE_COMMENT, "its line was not found again");
		long n = h->line ? h->line : h->born;
		if (!h->draft && i == h->a && *path && (!h->at || (n > 0 && !sign(r, h->at - 1)))) {
			char at[64];
			snprintf(at, sizeof at, n > 0 ? ", %son %sline %ld" : ", on the file", h->line ? "" : "was ", h->left ? "old " : "", n);
			putz(o, FACE_COMMENT, at);
			if (!h->at) { putz(o, FACE_COMMENT, " of "); putz(o, FACE_COMMENT, path); }
		}
		memset(f, h->open ? FACE_MARKUP_HEADING_3 : FACE_COMMENT, sizeof f);
		if (*st) page_right(p, st, f, strlen(st), w - 1);
		tinted(p, v, FACE_NORMAL_FLOAT, x, w);
		View t = { 0 };
		view_clear(&t);
		page_text(p, &t, FACE_NONE, s + c->body, w - x - 2);
		for (size_t l = 0; l < t.nln; l++) {
			indent(o, x + 1);
			put(o, FACE_NONE, t.pool.s + t.ln[l].off, t.ln[l].len);
			tinted(p, v, FACE_NORMAL_FLOAT, x, w);
		}
		view_free(&t);
	}
	sec_close(v);
}

/* the threads that stand under line l of the diff */
static void cards(Page *p, View *v, size_t l, int w)
{
	const Pr *r = p->data;
	for (int i = 0; i < r->nth; i++) if (r->th[i].at == l + 1) card(p, v, &r->th[i], r->digits + 4, w - 1);
}

static void file(Page *p, View *v, int i, int w)
{
	Pr *r = p->data;
	const View *d = &r->diff;
	const Sec *s = &d->sec[i];
	const char *path = sec_value(d, i), *head = d->pool.s + d->ln[s->start].off;
	Rich *o = &p->r, n = { 0 };
	int read = marked(p, i) != NULL;
	long add = 0, del = 0;
	char c[32];
	for (size_t l = s->start; l < s->end; l++) add += sign(r, l) == '+', del += sign(r, l) == '-';
	if (sec_open(v, T_FILE, path, strlen(path), read || s->hidden) < 0) { o->bad = 1; return; }
	put_mark(o, read ? M_OK : M_WAIT);
	/* parse_diff's heading: what became of the file in 11 columns, its name */
	size_t k = d->ln[s->start].len;
	put(o, read ? FACE_COMMENT : FACE_BOLD_TEXT, head + 11, k > 11 ? k - 11 : 0);
	if (strncmp(head, "modified", 8)) { putz(o, FACE_COMMENT, "  "); put(o, FACE_COMMENT, head, strcspn(head, " ") + (*head == 'n' ? 5 : 0)); }
	snprintf(c, sizeof c, "+%ld", add); putz(&n, FACE_DIFF_PLUS, c); putz(&n, FACE_NONE, " ");
	snprintf(c, sizeof c, "-%ld", del); putz(&n, FACE_DIFF_MINUS, c);
	line(p, v, &n, w - 2);
	cards(p, v, s->start, w);
	for (size_t l = s->start + 1; l < s->end && !o->bad; l++) {
		const Line *q = &d->ln[l];
		const char *t = d->pool.s + q->off;
		int at = d->sec[q->sec].start == l;
		char g = sign(r, l), num[24];
		if (at) {
			if (v->nopen && v->sec[v->open[v->nopen - 1]].type == T_HUNK) sec_close(v);
			const char *h = sec_value(d, q->sec), *about = strstr(h + (strlen(h) > 2 ? 2 : 0), "@@");
			if (sec_open(v, T_HUNK, h, strlen(h), 0) < 0) { o->bad = 1; return; }
			indent(o, r->digits - 1);
			putz(o, FACE_COMMENT, "\xe2\x8b\xaf  ");
			if (about) putz(o, FACE_COMMENT, about + 2);
			else put(o, FACE_COMMENT, t, q->len);
			page_line(p, v);
			continue;
		}
		snprintf(num, sizeof num, "%*ld  ", r->digits, (long)(g == '-' ? q->src : q->wl));
		if (g && g != '\\') putz(o, FACE_COMMENT, num);
		else indent(o, r->digits + 2);
		put(o, g == '+' ? FACE_DIFF_PLUS : g == '-' ? FACE_DIFF_MINUS : FACE_COMMENT, t, g ? 1 : q->len);
		putz(o, FACE_NONE, " ");
		if (g) {
			size_t f0 = o->f.n;
			put(o, FACE_NONE, t + 1, q->len - 1);
			if (!o->bad) memcpy(o->f.s + f0, r->face.s + q->off + 1, q->len - 1);
			Str b = { 0 };
			for (int k2 = 0; k2 < r->digits + 4; k2++) if (str_add(&b, r->bg.s + q->off, 1)) o->bad = 1;
			if (str_add(&b, r->bg.s + q->off + 1, q->len - 1) || str_add(&b, r->bg.s + q->off, 1)) o->bad = 1;
			page_line(p, v);
			if (g != ' ' && g != '\\' && !o->bad && sec_bg(v, b.s)) o->bad = 1;
			str_free(&b);
		} else page_line(p, v);
		/* the line in your file, and in the diff (+ 1) */
		if (!o->bad) v->ln[v->nln - 1].wl = q->wl, v->ln[v->nln - 1].src = l + 1;
		cards(p, v, l, w);
	}
	if (v->sec[v->open[v->nopen - 1]].type == T_HUNK) sec_close(v);
	sec_close(v);
}

/* four blanks before what is n columns wide, or a new line when it would not fit */
static void room(Page *p, View *v, int n, int w)
{
	Rich *o = &p->r;
	if (o->t.n && grid_width(o->t.s, o->t.n) + 4 + n > w) page_line(p, v);
	else if (o->t.n) indent(o, 4);
}

static void view(Page *p, View *v, int w)
{
	Pr *r = p->data;
	Rich *o = &p->r;
	char n[48];
	if (!r) return;
	if (!r->parsed) parse(p);
	if (o->bad || r->facts.bad) { o->bad = 1; return; }
	const char *s = r->s.s;
	if (!r->title) { page_failed(p, v, what); return; }
	Rich by = { 0 };
	putz(o, FACE_BOLD_TEXT, s + r->title);
	snprintf(n, sizeof n, "  %c%lld", p->site.az ? '!' : '#', p->id);
	putz(o, FACE_COMMENT, n);
	putz(&by, FACE_COMMENT, s + r->who); putz(&by, FACE_COMMENT, ", "); put_ago(p, &by, FACE_COMMENT, r->at); putz(&by, FACE_COMMENT, " ago");
	line(p, v, &by, w - 1);
	putz(&by, FACE_DASHBOARD_FROG, s + r->from); putz(&by, FACE_COMMENT, " \xe2\x86\x92 "); putz(&by, FACE_DASHBOARD_FROG, s + r->to);
	/* as many facts on a line as fit: the names give way to them, not they to the names */
	for (size_t i = 0, k; i < r->facts.t.n; i += k + 1) {
		const char *t = r->facts.t.s + i;
		k = strcspn(t, "\n");
		room(p, v, grid_width(t, k), w);
		put_mixed(o, t, r->facts.f.s + i, k);
	}
	int drafts = 0;
	for (int i = 0; i < r->nth; i++) drafts += r->th[i].draft;
	if (drafts) {
		snprintf(n, sizeof n, drafts == 1 ? "1 draft, R sends it" : "%d drafts, R sends them", drafts);
		room(p, v, (int)strlen(n) + 2, w);
		put_mark(o, M_WAIT);
		putz(o, FACE_COMMENT, n);
	}
	room(p, v, grid_width(by.t.s ? by.t.s : "", by.t.n), w);
	line(p, v, &by, w - 1);
	page_line(p, v);
	if (s[r->body]) {
		if (sec_open(v, T_GROUP, "Description", 11, 0) < 0) { o->bad = 1; return; }
		page_heading(p, v, "Description", -1);
		page_text(p, v, FACE_NONE, s + r->body, w - 1);
		page_line(p, v);
		sec_close(v);
	}
	int talk = 0, read = 0;
	for (int i = 0; i < r->nth; i++) talk += !r->th[i].at;
	if (talk) {
		if (sec_open(v, T_GROUP, "Comments", 8, 0) < 0) { o->bad = 1; return; }
		page_heading(p, v, "Comments", talk);
		for (int i = 0; i < r->nth; i++) if (!r->th[i].at) { card(p, v, &r->th[i], 0, w - 1); page_line(p, v); }
		sec_close(v);
	}
	if (r->files > 0) {
		for (int i = 1; i < r->diff.nsec; i = r->diff.sec[i].after) read += marked(p, i) != NULL;
		/* T_CHANGES: Enter goes to a line's own file, as in the status buffer */
		if (sec_open(v, T_CHANGES, "Files", 5, 0) < 0) { o->bad = 1; return; }
		putz(o, FACE_MARKUP_HEADING, "Files");
		snprintf(n, sizeof n, "  %d of %d read", read, r->files);
		putz(o, FACE_COMMENT, n);
		page_line(p, v);
		for (int i = 1; i < r->diff.nsec && !o->bad; i = r->diff.sec[i].after) file(p, v, i, w);
		page_line(p, v);
		sec_close(v);
	}
	page_failed(p, v, what);
}

/* the thread or draft that section t shows (card) */
static Thread *thread_at(Pr *r, const View *v, int t)
{
	const char *id = sec_value(v, t);
	if (strncmp(id, "draft ", 6)) return thread_of(r, id);
	long k = strtol(id + 6, NULL, 10);
	return k < r->nth ? &r->th[k] : NULL;
}

static void url(Page *p, const View *v, int i, Str *o)
{
	int t = sec_up(v, i, T_THREAD);
	const Thread *h = t < 0 ? NULL : thread_at(p->data, v, t);
	const char *key = h ? ((Pr *)p->data)->s.s + h->key : "";
	if (str_addf(o, p->site.az ? "%s/pullrequest/%lld" : "%s/pull/%lld", p->site.web, p->id)
	    || (*key && str_addf(o, p->site.az ? "?discussionId=%s" : "#%s", key))) p->r.bad = 1;
}

/* b: the branch as the site has it, checked out, to try it */
static void check_out(Page *p)
{
	const Pr *r = p->data;
	char name[64];
	const char *ref = r->s.s + r->ref;
	snprintf(name, sizeof name, "pr-%lld", p->id);
	git_check_out(p->repo, ref, forge_branch(ref) == ref ? name : forge_branch(ref));
}

/* --- reviewing ---------------------------------------------------------------------------- */

/* what the text being written is for: a line of the diff or a thread */
typedef struct { char key[64], on[65], path[PATH_MAX]; int left; long line; } Spot;
static Spot C;

/* the first draft at a place: one a place; born tells those with line 0 apart */
static Thread *draft_at(Pr *r, const Spot *c, long line, long born)
{
	const char *s = r->s.s;
	for (Thread *h = r->th; h < r->th + r->nth; h++)
		if (h->draft && !strcmp(s + h->key, c->key) && (*c->key || (!strcmp(s + h->path, c->path) && h->left == c->left && h->line == line && (line || h->born == born)))) return h;
	return NULL;
}

static void commented(Editor *e, Page *p, const char *text)
{
	Pr *r = p->data;
	char name[32];
	/* the answer takes away the drafts that were there when it was asked */
	if (p->send.pid >= 0) { core_msg(e, "Still sending: c opens your text again"); return; }
	draft(p, C.key, C.left, C.line, C.on, C.path, text);
	if (p->r.bad) return;
	/* the page can have been read again since c: only now its line is known */
	const Thread *n = &r->th[r->nth - 1];
	Thread *h = draft_at(r, &C, n->line, n->born);
	if (h != n) drop_draft(r, h);
	if (!drafts_save(e, p)) page_draft_done(p, write_name(p, "comment", name));
	page_redraw(e, p);
}

/* c: a comment on the diff's line under the cursor, an answer to the
   comment there, or the draft that is there already */
static void comment(Editor *e, Page *p, View *v, int i)
{
	Pr *r = p->data;
	int t = sec_up(v, i, T_THREAD);
	size_t l = e->win->line < v->nvis ? v->ln[v->vis[e->win->line]].src : 0;
	const Thread *h = NULL;
	char name[32];
	Spot c = { 0 };
	if (t >= 0) {
		if (!(h = thread_at(r, v, t))) return;
		if (h->talk) { core_msg(e, "GitHub has no answers to this one: comment on a line, or say it with R"); return; }
		snprintf(c.key, sizeof c.key, "%s", r->s.s + h->key);
		if (h->draft) {
			snprintf(c.path, sizeof c.path, "%s", r->s.s + h->path);
			snprintf(c.on, sizeof c.on, "%s", r->s.s + (h->line ? h->now : h->on));
			c.left = h->left; c.line = h->line ? h->line : h->born;
		}
	} else {
		char is = l ? sign(r, l - 1) : 0;
		const Line *q = is ? &r->diff.ln[l - 1] : NULL;
		const char *path = is ? sec_value(v, sec_up(v, i, T_FILE)) : "";
		/* a name with a line's end would not come back from the file */
		if (!q || is == '\\' || strlen(path) >= sizeof c.path || strchr(path, '\n')) {
			core_msg(e, "Put the cursor on a line of the diff or on a comment");
			return;
		}
		strcpy(c.path, path);
		c.left = is == '-';
		blob(&r->diff, sec_file(&r->diff, 0, path), c.left, c.on);
		c.line = (long)(c.left ? q->src : q->wl);
	}
	if (!h || !h->draft) h = draft_at(r, &c, c.line, 0);
	/* a text that is open keeps its own place */
	if (!page_write(e, p, write_name(p, "comment", name), h ? r->s.s + r->said[h->a].body : "", commented)) C = c;
}

/* What the site said to a change it did not take, and the page read again:
   with "sent" in the drafts' file that shows what did arrive (Review.tla) */
static void not_sent(Editor *e, Page *p, const Doc *d)
{
	const char *m = !d->nt ? "" : page_str(p, d, doc_at(d, 0, doc_at(d, 0, "errors") >= 0 ? "errors.0.message" : "message"));
	if (d->code) core_msg(e, "Not sent: %s", *m ? m : "the site did not take it");
	else core_msg(e, "No answer came: reading what arrived");
	page_again(e, p);
}

static int took(const Doc *d) { return d->code >= 200 && d->code < 300 && (!d->nt || doc_at(d, 0, "errors") < 0); }

static void all_sent(Editor *e, Page *p, const char *msg)
{
	Pr *r = p->data;
	*r->sent = 0;
	drafts_save(e, p);
	core_msg(e, "%s", msg);
	page_again(e, p);
}

/* "name":"text", */
static int member(Str *o, const char *name, const char *text) { return str_addf(o, "\"%s\":\"", name) || str_addq(o, text, strlen(text)) < 0 || str_addz(o, "\","); }

static void gh_sent(Editor *e, Page *p, const Doc *d)
{
	Pr *r = p->data;
	char name[32];
	if (!took(d)) { not_sent(e, p, d); return; }
	for (Thread *h = r->th; h < r->th + r->nth; ) if (h->draft) drop_draft(r, h); else h++;
	page_draft_done(p, write_name(p, "review", name));
	all_sent(e, p, "Review sent");
}

/* the whole review in one request, on the commit that was read: the answers,
   which a review's own list cannot hold, then the review */
static void gh_send(Editor *e, Page *p, const char *event, const char *text)
{
	Pr *r = p->data;
	const char *s = r->s.s;
	Str q = { 0 }, v = { 0 }, b = { 0 };
	int n = 0, bad = str_addz(&q, "mutation($p:ID!,$c:GitObjectID!,$e:PullRequestReviewEvent!,$b:String,$t:[DraftPullRequestReviewThread]");
	bad |= str_addz(&v, "{") || member(&v, "p", s + r->node) || member(&v, "c", r->head) || member(&v, "e", event) || (*text && member(&v, "b", text)) || str_addz(&v, "\"t\":[");
	for (const Thread *h = r->th; h < r->th + r->nth; h++)
		if (h->draft && !s[h->key]) bad |= str_addz(&v, n++ ? ",{" : "{") || member(&v, "path", s + h->path) || member(&v, "body", s + r->said[h->a].body)
			|| str_addf(&v, "\"line\":%ld,\"side\":\"%s\"}", h->line, h->left ? "LEFT" : "RIGHT");
	bad |= str_addz(&v, "]");
	n = 0;
	for (const Thread *h = r->th; h < r->th + r->nth; h++) {
		const Thread *to = h->draft && s[h->key] ? thread_of(r, s + h->key) : NULL;
		if (!to) continue;
		char i[24], a[24];
		snprintf(i, sizeof i, "i%d", n); snprintf(a, sizeof a, "a%d", n);
		bad |= str_addf(&q, ",$%s:ID!,$%s:String!", i, a) || str_addz(&v, ",") || member(&v, i, s + to->node) || member(&v, a, s + r->said[h->a].body);
		v.n--;
		n++;
	}
	bad |= str_addz(&q, "){");
	for (int i = 0; i < n; i++)
		bad |= str_addf(&q, "r%d:addPullRequestReviewThreadReply(input:{pullRequestReviewThreadId:$i%d,body:$a%d}){clientMutationId} ", i, i, i);
	bad |= str_addz(&q, "addPullRequestReview(input:{pullRequestId:$p,commitOID:$c,event:$e,body:$b,threads:$t}){clientMutationId}}");
	bad |= !bad && str_addf(&b, "{\"query\":\"%s\",\"variables\":%.*s}}", q.s, (int)v.n, v.s);
	if (bad) core_msg(e, "git: out of memory");
	else page_send(e, p, gh_sent, "POST", NULL, b.s, GH_API);
	str_free(&q); str_free(&v); str_free(&b);
}

#define SITE p->site.org, p->site.proj, p->site.repo, p->id

static void vote(Editor *e, Page *p, void (*then)(Editor *, Page *, const Doc *), int n)
{
	char b[32];
	snprintf(b, sizeof b, "{\"vote\":%d}", n);
	page_send(e, p, then, "PUT", NULL, b, PULL "/reviewers/%s?api-version=7.1", SITE, p->me);
}

static void az_back(Editor *e, Page *p, const Doc *d)
{
	if (took(d)) all_sent(e, p, "New commits came while you voted: your vote is taken back.  Read them, then R");
	else not_sent(e, p, d);
}

/* Azure DevOps' vote names no commit: the newest one is read again after
   it, and a vote on a commit that you had not read is taken back */
static void az_checked(Editor *e, Page *p, const Doc *d)
{
	Pr *r = p->data;
	char now[65];
	if (!took(d) || !d->nt || !*commit(p, d, az_push(d), "sourceRefCommit.commitId", now)) not_sent(e, p, d);
	else if (strcmp(now, r->sent)) vote(e, p, az_back, 0);
	else all_sent(e, p, "Review sent");
}

static void az_voted(Editor *e, Page *p, const Doc *d)
{
	if (d->code && !took(d)) not_sent(e, p, d);
	else page_send(e, p, az_checked, "GET", NULL, NULL, PULL "/iterations?api-version=7.1", SITE);
}

static void az_sent(Editor *e, Page *p, const Doc *d);

/* the next draft, a request each; after the last one the vote */
static void az_next(Editor *e, Page *p)
{
	Pr *r = p->data;
	const char *s = r->s.s;
	Thread *h = r->th;
	while (h < r->th + r->nth && !h->draft) h++;
	if (h == r->th + r->nth) {
		if (r->will) vote(e, p, az_voted, r->will);
		else all_sent(e, p, "Comments sent");
		return;
	}
	Str b = { 0 };
	int bad = str_addz(&b, s[h->key] ? "{" : "{\"comments\":[{") || member(&b, "content", s + r->said[h->a].body)
		|| str_addf(&b, "\"parentCommentId\":%d,\"commentType\":1}", s[h->key] != 0);
	if (!s[h->key]) {
		const Doc *d = page_doc(p, Q_CHANGES, 0), *it = page_doc(p, Q_ROUNDS, 0);
		const char *side = h->left ? "left" : "right";
		const Line *q = &r->diff.ln[h->at - 1];
		int a = d ? doc_at(d, 0, "changeEntries") : -1, c = -1;
		for (int k = 0; d && (c = json_at(d->t, a, k)) >= 0; k++) {
			const char *f = page_str(p, d, doc_at(d, c, "item.path"));
			if (!strcmp(f + (*f == '/'), s + h->path)) break;
		}
		bad |= str_addz(&b, "],\"status\":1,\"threadContext\":{\"filePath\":\"/") || str_addq(&b, s + h->path, strlen(s + h->path)) < 0
			|| str_addf(&b, "\",\"%sFileStart\":{\"line\":%ld,\"offset\":1},\"%sFileEnd\":{\"line\":%ld,\"offset\":%zu}}", side, h->line, side, h->line,
			            sec_cols(r->diff.pool.s + q->off + 1, q->len - 1) + 1);
		if (c >= 0 && it) bad |= str_addf(&b, ",\"pullRequestThreadContext\":{\"changeTrackingId\":%ld,\"iterationContext\":{\"firstComparingIteration\":1,"
		                                  "\"secondComparingIteration\":%lld}}", json_int(d->s.s, d->t, doc_at(d, c, "changeTrackingId")),
		                                  page_id(p, it, doc_at(it, az_push(it), "id")));
		bad |= str_addz(&b, "}");
	}
	if (bad) core_msg(e, "git: out of memory");
	else page_send(e, p, az_sent, "POST", NULL, b.s, s[h->key] ? PULL "/threads/%s/comments?api-version=7.1" : PULL "/threads%s?api-version=7.1", SITE, s + h->key);
	str_free(&b);
}

static void az_sent(Editor *e, Page *p, const Doc *d)
{
	Pr *r = p->data;
	if (!took(d)) { not_sent(e, p, d); return; }
	Thread *h = r->th;
	while (h < r->th + r->nth && !h->draft) h++;
	if (h < r->th + r->nth) drop_draft(r, h);
	drafts_save(e, p);
	az_next(e, p);
}

/* what R offers: its words, GitHub's event, Azure DevOps' vote */
static const struct { const char *name, *event; int vote; } verdict[] = {
	{ "Comments only", "COMMENT", 0 }, { "Approve", "APPROVE", 10 }, { "Ask for changes", "REQUEST_CHANGES", -10 },
	{ "Approve with suggestions", NULL, 5 }, { "Wait for the author", NULL, -5 } };
static int event;                  /* that the text being written goes with */

/* a draft with no place to send it to, said */
static int lost(Editor *e, Page *p)
{
	Pr *r = p->data;
	for (const Thread *h = r->th; h < r->th + r->nth; h++)
		if (h->draft && !h->line && !(r->s.s[h->key] && thread_of(r, r->s.s + h->key))) {
			core_msg(e, "The line of a draft was not found again: write it at another line, then x this one");
			return 1;
		}
	return 0;
}

static void send_as(Editor *e, Page *p, int i, const char *text)
{
	Pr *r = p->data;
	if (lost(e, p)) return;   /* the page can have been read again since R */
	/* before the request: an editor that ends now looks when it is back */
	snprintf(r->sent, sizeof r->sent, "%s", r->head);
	r->known = newest(r);
	if (drafts_save(e, p)) return;
	r->will = verdict[i].vote;
	if (p->site.az) az_next(e, p);
	else gh_send(e, p, verdict[i].event, text);
}

static void send_it(Editor *e, Page *p, const char *text) { send_as(e, p, event, text); }

static void chosen(Editor *e, int i)
{
	Page *p = page_here(e, &pr_screen);
	const Pr *r = p ? p->data : NULL;
	int lines = 0, drafts = 0;
	char name[32];
	if (!r) return;
	for (int k = 0; k < r->nth; k++) drafts += r->th[k].draft, lines += r->th[k].draft && !r->s.s[r->th[k].key];
	/* GitHub takes a request for changes, and a review with no comment on a line, only with a text of its own */
	if (!p->site.az && i != 1 && (i == 2 || !lines)) {
		if (!page_write(e, p, write_name(p, "review", name), "", send_it)) event = i;
	} else if (!i && !drafts) core_msg(e, "There is no draft to send: c writes one");
	else send_as(e, p, i, "");
}

/* R: the review: what you say of it as a whole, and all drafts */
static void review(Editor *e, Page *p)
{
	const Pr *r = p->data;
	const char *names[5];
	int n = p->site.az ? 5 : r->own ? 1 : 3;
	if (r->closed) { core_msg(e, "This pull request is closed"); return; }
	if (!*r->head || !*p->me) { core_msg(e, "Not all of it could be read: g r reads it again"); return; }
	if (lost(e, p)) return;
	for (int i = 0; i < n; i++) names[i] = verdict[i].name;
	if (n == 1) chosen(e, 0);
	else tools_select(e, "Review", names, n, chosen);
}

static void settled(Editor *e, Page *p, const Doc *d)
{
	if (took(d)) page_again(e, p);
	else not_sent(e, p, d);
}

/* x: a draft is dropped; a thread is resolved, or open again */
static void settle(Editor *e, Page *p, Thread *h)
{
	Pr *r = p->data;
	const char *s = r->s.s;
	if (h->draft) {
		drop_draft(r, h);
		drafts_save(e, p);
		page_redraw(e, p);
	} else if (h->talk) core_msg(e, "GitHub does not resolve these");
	else if (p->site.az)
		page_send(e, p, settled, "PATCH", NULL, h->open ? "{\"status\":\"fixed\"}" : "{\"status\":\"active\"}", PULL "/threads/%s?api-version=7.1", SITE, s + h->key);
	else {
		Str b = { 0 };
		if (str_addf(&b, "{\"query\":\"mutation($i:ID!){%s(input:{threadId:$i}){clientMutationId}}\",\"variables\":{\"i\":\"", h->open ? "resolveReviewThread" : "unresolveReviewThread")
		    || str_addq(&b, s + h->node, strlen(s + h->node)) < 0 || str_addz(&b, "\"}}")) core_msg(e, "git: out of memory");
		else page_send(e, p, settled, "POST", NULL, b.s, GH_API);
		str_free(&b);
	}
}

static int key(Editor *e, Page *p, View *v, int i, int k)
{
	Pr *r = p->data;
	if (!r || !r->title) return 0;
	int f = sec_up(v, i, T_FILE), t = sec_up(v, i, T_THREAD);
	Thread *h = t < 0 ? NULL : thread_at(r, v, t);
	/* the drafts and the vote on their way stay what they are (Review.tla) */
	if ((k == 'c' || k == 'x' || k == 'R') && p->send.pid >= 0) { core_msg(e, "Still sending"); return 1; }
	switch (k) {
	case 'c': comment(e, p, v, i); return 1;
	case 'x': if (h) settle(e, p, h); return 1;
	case 'R': review(e, p); return 1;
	case 'b': check_out(p); return 1;
	case 's': {
		int d = f < 0 ? -1 : sec_file(&r->diff, 0, sec_value(v, f));
		if (d < 0) return 1;
		int read = !marked(p, d);
		marks_put(e, p, d, read);
		v->sec[f].hidden = read;
		if (sec_cache_set(v, f)) p->r.bad = 1;
		page_redraw(e, p);
		return 1;
	}
	case KEY_ENTER:
		if (f < 0 || h) return 0;
		git_visit(e);
		return 1;
	}
	return 0;
}

static const char *hint(Page *p, const View *v, int i)
{
	int t = sec_up(v, i, T_THREAD);
	const Thread *h = t < 0 ? NULL : thread_at(p->data, v, t);
	if (h) return h->draft ? "c change it   x drop   R send" : h->talk ? "Tab fold   Enter open in the browser" : h->open ? "c answer   x resolve   Tab fold" : "c answer   x open again   Tab fold";
	return sec_up(v, i, T_FILE) < 0 ? "R review   b check out   g r refresh   q close" : "c comment   s mark read   Enter your file";
}

static void data_free(Page *p)
{
	Pr *r = p->data;
	if (!r) return;
	str_free(&r->s); rich_free(&r->facts); view_free(&r->diff);
	str_free(&r->face); str_free(&r->bg); str_free(&r->marks);
	free(r->th); free(r->said); free(r);
}

const Screen pr_screen = { "pull request", ask, view, NULL, url, key, hint, data_free };
