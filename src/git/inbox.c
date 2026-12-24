/* The inbox (SPC g i): what the repository's site has for you, sorted by
   who has to act, and the item under the cursor in a second window.  The
   groups are the design document's; an item goes to the first that fits. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "tools.h"
#include "forge.h"

enum { G_NEEDS, G_WORK, G_WAITS, G_NEXT, G_BUILDS, NG };
enum { Q_GITHUB, Q_ME, Q_REPO, Q_PRS, Q_TYPES, Q_MINE, Q_BUILDS, Q_ITEMS, Q_THREADS, Q_TALK };

/* what a question was about, for page_failed */
static const char *what(int kind)
{
	static const char *const w[] = { "The inbox was", "Your name was", "The repository was", "Pull requests were",
		"Work item types were", "Your work items were", "Builds were", "Your work items were", "Comments were", "Comments were" };
	return w[kind];
}

/* its strings are offsets into In.r, each ending in a NUL */
typedef struct {
	int group, scr;            /* scr: the S_* screen it opens */
	long long id, up;               /* up: the story a task belongs to */
	size_t key;                /* names it across refreshes */
	size_t left, right;        /* its line */
	size_t body, url;
} Item;
typedef struct { Rich r; Item *it; int n, cap; char me[128]; } In;

/* --- making items --------------------------------------------------------------- */

/* the next string of an item starts here */
static size_t next(In *in) { put(&in->r, 0, "", 1); return in->r.t.n; }

static Item *item(Page *p, int group, int scr, long long id, const char *key)
{
	In *in = p->data;
	if (in->n == in->cap) {
		int c = in->cap ? in->cap * 2 : 64;
		Item *q = realloc(in->it, (size_t)c * sizeof *q);
		if (!q) { p->r.bad = 1; return NULL; }
		in->it = q; in->cap = c;
	}
	Item *x = &in->it[in->n++];
	*x = (Item){ .group = group, .scr = scr, .id = id, .key = next(in) };
	char k[32];
	snprintf(k, sizeof k, "%d.%lld.", scr, id);
	putz(&in->r, 0, k);
	putz(&in->r, 0, key);
	return x;
}

static void number(Rich *o, char sign, long long id)
{
	char t[32];
	snprintf(t, sizeof t, "  %c%lld", sign, id);
	putz(o, FACE_NONE, t);
}

static void heading(Rich *o, const char *s) { putz(o, FACE_NONE, "\n"); putz(o, FACE_MARKUP_HEADING, s); putz(o, FACE_NONE, "\n"); }

/* the builds of a pull request or a branch, worst first */
static int worse(int a, int b) { static const int rank[] = { 0, 1, 3, 2, 4 }; return rank[a] > rank[b] ? a : b; }

static int build_face(int mark) { return mark == M_BAD ? FACE_DIFF_MINUS : mark == M_RUN ? FACE_MARKUP_HEADING_3 : FACE_COMMENT; }

static void condition(Rich *o, int mark, const char *s) { put_mark(o, mark); putz(o, FACE_NONE, s); putz(o, FACE_NONE, "\n"); }

/* a title at the top of the preview */
static void open_body(Page *p, Item *x, const Doc *d, int title)
{
	In *in = p->data;
	x->body = next(in);
	putz(&in->r, FACE_FUNCTION, page_str(p, d, title));
	putz(&in->r, FACE_NONE, "\n");
}

static void set_url(Page *p, Item *x, const char *url) { In *in = p->data; x->url = next(in); putz(&in->r, 0, url); }

static void by(Page *p, const Doc *d, int who, long at)
{
	Rich *o = &((In *)p->data)->r;
	putz(o, FACE_COMMENT, page_str(p, d, who)); putz(o, FACE_COMMENT, ", ");
	put_ago(p, o, FACE_COMMENT, at); putz(o, FACE_COMMENT, " ago");
}

/* Pull request n, up to what its site alone knows of "Before it can merge".
   asked: you were asked to review it, else it is yours; f: where the site
   keeps its title, author, date, branches and text */
static int pr(Page *p, const Doc *d, int n, long long id, int asked, int build, const char *const f[6], const char *url)
{
	In *in = p->data;
	Rich *o = &in->r;
	Item *x = item(p, !asked ? G_WORK : build == M_BAD ? G_WAITS : G_NEEDS, S_PR, id, "");
	if (!x) return -1;
	int title = doc_at(d, n, f[0]), who = doc_at(d, n, f[1]);
	long at = page_time(p, d, doc_at(d, n, f[2]));
	x->left = next(in);
	put_mark(o, asked ? M_WAIT : build ? build : M_RUN);
	putz(o, FACE_NONE, page_str(p, d, title));
	x->right = next(in);
	if (asked) {
		putz(o, FACE_COMMENT, page_str(p, d, who));
		putz(o, FACE_COMMENT, build == M_BAD ? ", build failed" : " waits ");
		if (build != M_BAD) put_ago(p, o, FACE_COMMENT, at);
	} else putz(o, build_face(build), build == M_BAD ? "build failed" : build == M_RUN ? "build running" : build ? "build passed" : "");
	number(o, p->site.az ? '!' : '#', id);
	set_url(p, x, url);
	open_body(p, x, d, title);
	by(p, d, who, at);
	putz(o, FACE_NONE, "   ");
	for (int k = 3; k < 5; k++) {
		const char *s = page_str(p, d, doc_at(d, n, f[k]));
		putz(o, FACE_DASHBOARD_FROG, strncmp(s, "refs/heads/", 11) ? s : s + 11);
		putz(o, FACE_COMMENT, k == 3 ? " \xe2\x86\x92 " : "\n\n");
	}
	putz(o, FACE_NONE, page_str(p, d, doc_at(d, n, f[5])));
	putz(o, FACE_NONE, "\n");
	heading(o, "Before it can merge");
	if (json_true(d->s.s, d->t, doc_at(d, n, "isDraft"))) condition(o, M_WAIT, "It is a draft");
	return 0;
}

static void open_comments(Rich *o, int open)
{
	char c[64];
	snprintf(c, sizeof c, "%d comment%s open", open, open == 1 ? " is" : "s are");
	if (open) condition(o, M_WAIT, c);
}

/* the newest build of a branch, up to its parts; NULL when it has none */
static Item *branch(Page *p, int m, long long id, const char *name, long at)
{
	In *in = p->data;
	Rich *o = &in->r;
	Item *x = m ? item(p, G_BUILDS, S_BUILD, id, name) : NULL;
	if (!x) return NULL;
	x->left = next(in);
	put_mark(o, m); putz(o, FACE_NONE, name);
	x->right = next(in);
	if (m != M_OK) { putz(o, build_face(m), m == M_BAD ? "failed" : "running"); putz(o, FACE_COMMENT, "  "); }
	put_ago(p, o, FACE_COMMENT, at); putz(o, FACE_COMMENT, " ago");
	return x;
}

/* A comment by someone else that you have not answered: a line of its own.
   Its author and text in d, what it is on (a file, a story's title) in od */
static void question(Page *p, const Doc *d, int who, int text, const Doc *od, int on, long long id, int scr, const char *key, const char *url)
{
	In *in = p->data;
	Rich *o = &in->r;
	Item *x = item(p, G_NEEDS, scr, id, key);
	if (!x) return;
	const char *t = scr == S_STORY ? page_html(p, d, text) : page_str(p, d, text);
	x->left = next(in);
	put_mark(o, M_WAIT);
	put(o, FACE_NONE, t, strcspn(t, "\n"));
	x->right = next(in);
	putz(o, FACE_COMMENT, page_str(p, d, who)); putz(o, FACE_COMMENT, " asks");
	number(o, p->site.az && scr == S_PR ? '!' : '#', id);
	set_url(p, x, url);
	x->body = next(in);
	putz(o, FACE_DASHBOARD_FROG, page_str(p, d, who)); putz(o, FACE_COMMENT, "  ");
	putz(o, FACE_COMMENT, page_str(p, od, on)); putz(o, FACE_NONE, "\n\n");
	putz(o, FACE_NONE, scr == S_STORY ? page_html(p, d, text) : page_str(p, d, text));
}

/* --- GitHub: one GraphQL question ------------------------------------------------- */

#define CHECKS "fragment C on Commit{messageHeadline committedDate statusCheckRollup{state contexts(first:50){nodes{" \
	"...on CheckRun{name status conclusion checkSuite{workflowRun{databaseId}}} ...on StatusContext{context state createdAt}}}}}"
#define PRS "fragment P on PullRequest{number title url body isDraft createdAt headRefName baseRefName mergeable reviewDecision author{login}" \
	" files(first:30){totalCount nodes{path additions deletions}}" \
	" comments(last:1){nodes{author{__typename login} body}}" \
	" reviewThreads(first:50){nodes{isResolved path comments(last:1){nodes{author{__typename login} body}}}}" \
	" commits(last:1){nodes{commit{...C}}}}"
#define QUERY "query($o:String!,$r:String!,$b:String!,$asked:String!,$mine:String!,$todo:String!){viewer{login}" \
	" repository(owner:$o,name:$r){url defaultBranchRef{name target{...C}} ref(qualifiedName:$b){name target{...C}}}" \
	" asked:search(type:ISSUE,first:30,query:$asked){nodes{...P}}" \
	" mine:search(type:ISSUE,first:30,query:$mine){nodes{...P}}" \
	" todo:search(type:ISSUE,first:50,query:$todo){nodes{...on Issue{number title url body createdAt author{login}}}}}"

static void gh_ask(Page *p)
{
	const Site *s = &p->site;
	Str b = { 0 }, branch = { 0 };
	if (str_addz(&b, "{\"query\":\"" QUERY PRS CHECKS "\",\"variables\":{") || str_addq(&branch, p->branch, strlen(p->branch)) < 0
	    || str_addf(&b, "\"o\":\"%s\",\"r\":\"%s\",\"b\":\"refs/heads/%s\",", s->org, s->repo, branch.s ? branch.s : "")
	    || str_addf(&b, "\"asked\":\"repo:%s/%s is:pr is:open review-requested:@me\",", s->org, s->repo)
	    || str_addf(&b, "\"mine\":\"repo:%s/%s is:pr is:open author:@me\",", s->org, s->repo)
	    || str_addf(&b, "\"todo\":\"repo:%s/%s is:issue is:open assignee:@me\"}}", s->org, s->repo)) p->r.bad = 1;
	else page_ask(p, Q_GITHUB, 0, b.s, "https://api.github.com/graphql");
	str_free(&b); str_free(&branch);
}

/* a check's state; GitHub: status CheckStatusState and CheckConclusionState,
   StatusState */
static int gh_state(const char *s)
{
	static const struct { const char *s; int m; } t[] = { { "SUCCESS", M_OK }, { "NEUTRAL", M_OK }, { "SKIPPED", M_OK },
		{ "FAILURE", M_BAD }, { "ERROR", M_BAD }, { "TIMED_OUT", M_BAD }, { "CANCELLED", M_BAD }, { "ACTION_REQUIRED", M_BAD },
		{ "STARTUP_FAILURE", M_BAD } };
	for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (!strcmp(s, t[i].s)) return t[i].m;
	return *s ? M_RUN : M_NONE;
}

static int gh_build(Page *p, const Doc *d, int commit) { return gh_state(page_str(p, d, doc_at(d, commit, "statusCheckRollup.state"))); }

/* the checks that are not done or failed, else how many passed */
static void gh_checks(Page *p, Rich *o, const Doc *d, int commit)
{
	int a = doc_at(d, commit, "statusCheckRollup.contexts.nodes"), k = 0, ok = 0;
	for (int c; (c = json_at(d->t, a, k)) >= 0; k++) {
		int status = doc_at(d, c, "status"), run = status >= 0;
		int m = run && strcmp(page_str(p, d, status), "COMPLETED") ? M_RUN
			: gh_state(page_str(p, d, doc_at(d, c, run ? "conclusion" : "state")));
		if (m == M_OK) ok++;
		else condition(o, m, page_str(p, d, doc_at(d, c, run ? "name" : "context")));
	}
	char t[48];
	snprintf(t, sizeof t, "%d check%s passed", ok, ok == 1 ? "" : "s");
	if (ok) condition(o, M_OK, t);
}

static void gh_branch(Page *p, const Doc *d, int ref)
{
	In *in = p->data;
	char name[256], u[1100];
	int c = doc_at(d, ref, "target");
	snprintf(name, sizeof name, "%s", page_str(p, d, doc_at(d, ref, "name")));
	snprintf(u, sizeof u, "%s/commits/%s", p->site.web, name);
	/* the run to open: the first that failed, else the first */
	int m = c < 0 ? M_NONE : gh_build(p, d, c), k = 0, r;
	long long run = -1;
	for (; (r = json_at(d->t, doc_at(d, c, "statusCheckRollup.contexts.nodes"), k)) >= 0; k++) {
		int bad = gh_state(page_str(p, d, doc_at(d, r, "conclusion"))) == M_BAD;
		if (run < 0 || bad) run = page_id(p, d, doc_at(d, r, "checkSuite.workflowRun.databaseId"));
		if (bad) break;
	}
	Item *x = branch(p, m, run, name, page_time(p, d, doc_at(d, c, "committedDate")));
	if (!x) return;
	set_url(p, x, u);
	open_body(p, x, d, doc_at(d, ref, "name"));
	putz(&in->r, FACE_COMMENT, page_str(p, d, doc_at(d, c, "messageHeadline")));
	heading(&in->r, "\nChecks");
	gh_checks(p, &in->r, d, c);
}

/* the last comment of c's, if another person wrote it: its text's token */
static int gh_other(Page *p, const Doc *d, int c)
{
	In *in = p->data;
	int m = doc_at(d, c, "comments.nodes.0");
	if (m < 0 || !strcmp(page_str(p, d, doc_at(d, m, "author.login")), in->me)
	    || strcmp(page_str(p, d, doc_at(d, m, "author.__typename")), "User")) return -1;
	return m;
}

static void gh_pr(Page *p, const Doc *d, int n, int asked)
{
	static const char *const f[] = { "title", "author.login", "createdAt", "headRefName", "baseRefName", "body" };
	In *in = p->data;
	long long id = page_id(p, d, doc_at(d, n, "number"));
	int commit = doc_at(d, n, "commits.nodes.0.commit"), build = commit < 0 ? M_NONE : gh_build(p, d, commit), open = 0;
	if (id < 0) return;                /* not a pull request */
	int threads = doc_at(d, n, "reviewThreads.nodes"), t, m;
	char u[1100], key[16];
	snprintf(u, sizeof u, "%s/pull/%lld", p->site.web, id);
	/* the talk of the pull request itself, then the threads on its lines */
	for (int k = -1; (t = k < 0 ? n : json_at(d->t, threads, k)) >= 0; k++) {
		if (k >= 0 && json_true(d->s.s, d->t, doc_at(d, t, "isResolved"))) continue;
		open += k >= 0;
		snprintf(key, sizeof key, "t%d", k);
		if (!asked && (m = gh_other(p, d, t)) >= 0)
			question(p, d, doc_at(d, m, "author.login"), doc_at(d, m, "body"), d, doc_at(d, t, "path"), id, S_PR, key, u);
	}
	if (pr(p, d, n, id, asked, build, f, u)) return;
	Rich *o = &in->r;
	if (!strcmp(page_str(p, d, doc_at(d, n, "mergeable")), "CONFLICTING")) condition(o, M_BAD, "It conflicts with its target");
	char r = *page_str(p, d, doc_at(d, n, "reviewDecision"));
	if (r) condition(o, r == 'A' ? M_OK : r == 'C' ? M_BAD : M_WAIT,
	                 r == 'A' ? "It is approved" : r == 'C' ? "A reviewer wants changes" : "Someone must approve");
	open_comments(o, open);
	if (commit >= 0) gh_checks(p, o, d, commit);
	int files = doc_at(d, n, "files.nodes"), a;
	char c[64];
	snprintf(c, sizeof c, "Files  %ld", json_int(d->s.s, d->t, doc_at(d, n, "files.totalCount")));
	heading(o, c);
	for (int k = 0; (a = json_at(d->t, files, k)) >= 0; k++) {
		snprintf(c, sizeof c, "+%-5ld", json_int(d->s.s, d->t, doc_at(d, a, "additions")));
		putz(o, FACE_DIFF_PLUS, c);
		snprintf(c, sizeof c, "-%-5ld", json_int(d->s.s, d->t, doc_at(d, a, "deletions")));
		putz(o, FACE_DIFF_MINUS, c);
		putz(o, FACE_NONE, page_str(p, d, doc_at(d, a, "path"))); putz(o, FACE_NONE, "\n");
	}
}

static void github(Page *p, const Doc *d)
{
	In *in = p->data;
	int n, a = doc_at(d, 0, "data.asked.nodes"), b = doc_at(d, 0, "data.mine.nodes"), c = doc_at(d, 0, "data.todo.nodes");
	snprintf(in->me, sizeof in->me, "%s", page_str(p, d, doc_at(d, 0, "data.viewer.login")));
	for (int k = 0; (n = json_at(d->t, a, k)) >= 0; k++) gh_pr(p, d, n, 1);
	for (int k = 0; (n = json_at(d->t, b, k)) >= 0; k++) gh_pr(p, d, n, 0);
	for (int k = 0; (n = json_at(d->t, c, k)) >= 0; k++) {
		long long id = page_id(p, d, doc_at(d, n, "number"));
		Item *x = id < 0 ? NULL : item(p, G_NEXT, S_STORY, id, "");
		if (!x) continue;
		Rich *o = &in->r;
		x->left = next(in); put_mark(o, M_WAIT); putz(o, FACE_NONE, page_str(p, d, doc_at(d, n, "title")));
		x->right = next(in); putz(o, FACE_COMMENT, "issue"); number(o, '#', id);
		char u[1100];
		snprintf(u, sizeof u, "%s/issues/%lld", p->site.web, id);
		set_url(p, x, u);
		open_body(p, x, d, doc_at(d, n, "title"));
		by(p, d, doc_at(d, n, "author.login"), page_time(p, d, doc_at(d, n, "createdAt")));
		putz(o, FACE_NONE, "\n\n");
		putz(o, FACE_NONE, page_str(p, d, doc_at(d, n, "body")));
	}
	int main = doc_at(d, 0, "data.repository.defaultBranchRef"), ref = doc_at(d, 0, "data.repository.ref");
	gh_branch(p, d, main);
	/* the others are your pull requests', and stand with them */
	char name[256];
	snprintf(name, sizeof name, "%s", page_str(p, d, doc_at(d, main, "name")));
	if (strcmp(name, page_str(p, d, doc_at(d, ref, "name")))) gh_branch(p, d, ref);
}

/* --- Azure DevOps: who you are, then your items, then what was said on them ------------ */

#define API "https://dev.azure.com/%s/%s/_apis/"

static int me_in(Page *p, const Doc *d, int who)
{
	In *in = p->data;
	return *in->me && !strcmp(page_str(p, d, doc_at(d, who, "id")), in->me);
}

/* you as a reviewer who has yet to answer */
static int az_asked(Page *p, const Doc *d, int pr)
{
	int a = doc_at(d, pr, "reviewers"), r;
	for (int k = 0; (r = json_at(d->t, a, k)) >= 0; k++)
		if (me_in(p, d, r)) return !json_int(d->s.s, d->t, doc_at(d, r, "vote")) && !json_true(d->s.s, d->t, doc_at(d, r, "hasDeclined"));
	return 0;
}

static int field(const Doc *d, int item, const char *name) { return json_get(d->s.s, d->t, doc_at(d, item, "fields"), name); }

/* G_WORK or G_NEXT, by what the project's own types say their states mean; -1 done */
static int az_group(Page *p, const Doc *d, int item)
{
	const Doc *y = page_doc(p, Q_TYPES, 0);
	char type[128], state[128];
	int a = y ? doc_at(y, 0, "value") : -1, t, s;
	snprintf(type, sizeof type, "%s", page_str(p, d, field(d, item, "System.WorkItemType")));
	snprintf(state, sizeof state, "%s", page_str(p, d, field(d, item, "System.State")));
	for (int k = 0; y && (t = json_at(y->t, a, k)) >= 0; k++) {
		if (strcmp(page_str(p, y, doc_at(y, t, "name")), type)) continue;
		for (int i = 0; (s = json_at(y->t, doc_at(y, t, "states"), i)) >= 0; i++) {
			if (strcmp(page_str(p, y, doc_at(y, s, "name")), state)) continue;
			const char *c = page_str(p, y, doc_at(y, s, "category"));
			return !strcmp(c, "Proposed") ? G_NEXT : !strcmp(c, "Completed") || !strcmp(c, "Removed") ? -1 : G_WORK;
		}
	}
	return G_WORK;
}

static void az_ask(Page *p, int round)
{
	const Site *s = &p->site;
	const Doc *d;
	int k, n;
	if (round == 0) {
		page_ask(p, Q_ME, 0, NULL, "https://dev.azure.com/%s/_apis/connectionData", s->org);
		page_ask(p, Q_REPO, 0, NULL, API "git/repositories/%s?api-version=7.1", s->org, s->proj, s->repo);
		page_ask(p, Q_PRS, 0, NULL, API "git/repositories/%s/pullrequests?searchCriteria.status=active&$top=100&api-version=7.1", s->org, s->proj, s->repo);
		page_ask(p, Q_TYPES, 0, NULL, API "wit/workitemtypes?api-version=7.1", s->org, s->proj);
		page_ask(p, Q_MINE, 0, "{\"query\":\"SELECT [System.Id] FROM WorkItems WHERE [System.TeamProject] = @project AND [System.AssignedTo] = @Me"
		         " ORDER BY [System.ChangedDate] DESC\"}", API "wit/wiql?$top=200&api-version=7.1", s->org, s->proj);
	} else if (round == 1) {
		In *in = p->data;
		if ((d = page_doc(p, Q_ME, 0))) snprintf(in->me, sizeof in->me, "%s", page_str(p, d, doc_at(d, 0, "authenticatedUser.id")));
		if ((d = page_doc(p, Q_REPO, 0)))
			page_ask(p, Q_BUILDS, 0, NULL, API "build/builds?repositoryType=TfsGit&repositoryId=%s&queryOrder=queueTimeDescending&$top=100&api-version=7.1",
			         s->org, s->proj, page_str(p, d, doc_at(d, 0, "id")));
		d = page_doc(p, Q_PRS, 0);
		for (k = 0; d && (n = json_at(d->t, doc_at(d, 0, "value"), k)) >= 0; k++)
			if (me_in(p, d, doc_at(d, n, "createdBy"))) {
				long long id = page_id(p, d, doc_at(d, n, "pullRequestId"));
				page_ask(p, Q_THREADS, id, NULL, API "git/repositories/%s/pullRequests/%lld/threads?api-version=7.1", s->org, s->proj, s->repo, id);
			}
		Str b = { 0 };
		d = page_doc(p, Q_MINE, 0);
		for (k = 0; d && (n = json_at(d->t, doc_at(d, 0, "workItems"), k)) >= 0; k++)
			if (str_addf(&b, "%s%lld", b.n ? "," : "{\"errorPolicy\":\"omit\",\"ids\":[", page_id(p, d, doc_at(d, n, "id")))) p->r.bad = 1;
		if (b.n && str_addz(&b, "],\"fields\":[\"System.Id\",\"System.Title\",\"System.WorkItemType\",\"System.State\",\"System.Parent\","
		                    "\"System.CommentCount\",\"System.CreatedDate\",\"System.Description\",\"Microsoft.VSTS.Common.AcceptanceCriteria\"]}")) p->r.bad = 1;
		if (b.n) page_ask(p, Q_ITEMS, 0, b.s, API "wit/workitemsbatch?api-version=7.1", s->org, s->proj);
		str_free(&b);
	} else if (round == 2 && (d = page_doc(p, Q_ITEMS, 0)))
		for (k = 0; (n = json_at(d->t, doc_at(d, 0, "value"), k)) >= 0; k++)
			if (json_int(d->s.s, d->t, field(d, n, "System.CommentCount")) > 0 && az_group(p, d, n) >= 0) {
				long long id = page_id(p, d, doc_at(d, n, "id"));
				page_ask(p, Q_TALK, id, NULL, API "wit/workItems/%lld/comments?$top=1&order=desc&api-version=7.1-preview.4", s->org, s->proj, id);
			}
}

static int az_mark(Page *p, const Doc *d, int b)
{
	if (strcmp(page_str(p, d, doc_at(d, b, "status")), "completed")) return M_RUN;
	return !strcmp(page_str(p, d, doc_at(d, b, "result")), "succeeded") ? M_OK : M_BAD;
}

/* the newest build of each pipeline on a branch (a full ref), into o when
   not NULL; the worst of them, and the newest one's id and time */
static int az_builds(Page *p, Rich *o, const char *ref, long long *id, long *at)
{
	const Doc *d = page_doc(p, Q_BUILDS, 0);
	int a = d ? doc_at(d, 0, "value") : -1, b, m = M_NONE;
	long seen[16];
	int ns = 0;
	for (int k = 0; d && ns < 16 && (b = json_at(d->t, a, k)) >= 0; k++) {
		if (strcmp(page_str(p, d, doc_at(d, b, "sourceBranch")), ref)) continue;
		long def = json_int(d->s.s, d->t, doc_at(d, b, "definition.id"));
		int i = 0, x = az_mark(p, d, b);
		while (i < ns && seen[i] != def) i++;
		if (i < ns) continue;
		if (!ns) {
			if (id) *id = page_id(p, d, doc_at(d, b, "id"));
			if (at) *at = page_time(p, d, doc_at(d, b, "queueTime"));
		}
		seen[ns++] = def;
		m = worse(x, m);
		if (o) condition(o, x, page_str(p, d, doc_at(d, b, "definition.name")));
	}
	return m;
}

static void az_branch(Page *p, const char *ref)
{
	In *in = p->data;
	Rich *o = &in->r;
	long long id = 0;
	long at = 0;
	int m = az_builds(p, NULL, ref, &id, &at);
	const char *name = strncmp(ref, "refs/heads/", 11) ? ref : ref + 11;
	Item *x = branch(p, m, id, name, at);
	if (!x) return;
	char u[900];
	snprintf(u, sizeof u, "https://dev.azure.com/%s/%s/_build/results?buildId=%lld", p->site.org, p->site.proj, id);
	set_url(p, x, u);
	x->body = next(in);
	putz(o, FACE_FUNCTION, name); putz(o, FACE_NONE, "\n");
	heading(o, "Pipelines");
	az_builds(p, o, ref, NULL, NULL);
}

static void az_pr(Page *p, const Doc *d, int n)
{
	static const char *const f[] = { "title", "createdBy.displayName", "creationDate", "sourceRefName", "targetRefName", "description" };
	In *in = p->data;
	long long id = page_id(p, d, doc_at(d, n, "pullRequestId"));
	int mine = me_in(p, d, doc_at(d, n, "createdBy")), open = 0, t, r;
	if (id < 0 || (!mine && !az_asked(p, d, n))) return;
	char ref[64], u[1100], key[32];
	snprintf(ref, sizeof ref, "refs/pull/%lld/merge", id);
	snprintf(u, sizeof u, "%s/pullrequest/%lld", p->site.web, id);
	const Doc *h = page_doc(p, Q_THREADS, id);
	for (int k = 0; h && (t = json_at(h->t, doc_at(h, 0, "value"), k)) >= 0; k++) {
		const char *st = page_str(p, h, doc_at(h, t, "status"));
		if (strcmp(st, "active") && strcmp(st, "pending")) continue;
		int c, last = -1;
		for (int i = 0; (c = json_at(h->t, doc_at(h, t, "comments"), i)) >= 0; i++)
			if (!json_true(h->s.s, h->t, doc_at(h, c, "isDeleted")) && !strcmp(page_str(p, h, doc_at(h, c, "commentType")), "text")) last = c;
		if (last < 0) continue;
		open++;
		snprintf(key, sizeof key, "t%ld", json_int(h->s.s, h->t, doc_at(h, t, "id")));
		if (!me_in(p, h, doc_at(h, last, "author")))
			question(p, h, doc_at(h, last, "author.displayName"), doc_at(h, last, "content"), h, doc_at(h, t, "threadContext.filePath"), id, S_PR, key, u);
	}
	if (pr(p, d, n, id, !mine, az_builds(p, NULL, ref, NULL, NULL), f, u)) return;
	Rich *o = &in->r;
	if (!strcmp(page_str(p, d, doc_at(d, n, "mergeStatus")), "conflicts")) condition(o, M_BAD, "It conflicts with its target");
	az_builds(p, o, ref, NULL, NULL);
	for (int k = 0; (r = json_at(d->t, doc_at(d, n, "reviewers"), k)) >= 0; k++) {
		int v = doc_at(d, r, "vote"), no = v >= 0 && d->s.s[d->t[v].a] == '-', yes = json_int(d->s.s, d->t, v) > 0;
		put_mark(o, yes ? M_OK : no ? M_BAD : M_WAIT);
		putz(o, FACE_NONE, page_str(p, d, doc_at(d, r, "displayName")));
		putz(o, FACE_NONE, yes ? " approved\n" : no ? " wants changes\n" : " has yet to review\n");
	}
	open_comments(o, open);
}

static void az_item(Page *p, const Doc *d, int n)
{
	In *in = p->data;
	long long id = page_id(p, d, doc_at(d, n, "id"));
	int g = az_group(p, d, n), title = field(d, n, "System.Title"), c;
	if (id < 0 || g < 0) return;
	char u[900], num[96], type[128];
	snprintf(u, sizeof u, "https://dev.azure.com/%s/%s/_workitems/edit/%lld", p->site.org, p->site.proj, id);
	snprintf(type, sizeof type, "%s", page_str(p, d, field(d, n, "System.WorkItemType")));
	const Doc *h = page_doc(p, Q_TALK, id);
	if (h && (c = doc_at(h, 0, "comments.0")) >= 0 && !me_in(p, h, doc_at(h, c, "createdBy")))
		question(p, h, doc_at(h, c, "createdBy.displayName"), doc_at(h, c, "text"), d, title, id, S_STORY, "c", u);
	Item *x = item(p, g, S_STORY, id, "");
	if (!x) return;
	Rich *o = &in->r;
	x->up = page_id(p, d, field(d, n, "System.Parent"));
	x->left = next(in);
	put_mark(o, g == G_NEXT ? M_WAIT : M_RUN);
	putz(o, FACE_NONE, page_str(p, d, title));
	x->right = next(in);
	putz(o, !strcmp(type, "Bug") ? FACE_DIFF_MINUS : FACE_COMMENT, type);
	number(o, '#', id);
	set_url(p, x, u);
	open_body(p, x, d, title);
	snprintf(num, sizeof num, " #%lld, ", id);
	putz(o, FACE_COMMENT, type); putz(o, FACE_COMMENT, num);
	putz(o, FACE_COMMENT, page_str(p, d, field(d, n, "System.State"))); putz(o, FACE_NONE, "\n\n");
	putz(o, FACE_NONE, page_html(p, d, field(d, n, "System.Description")));
	putz(o, FACE_NONE, "\n");
	c = field(d, n, "Microsoft.VSTS.Common.AcceptanceCriteria");
	if (!*page_html(p, d, c)) return;
	heading(o, "Acceptance criteria");
	putz(o, FACE_NONE, page_html(p, d, c));
}

static void azure(Page *p)
{
	const Doc *d = page_doc(p, Q_PRS, 0);
	int n;
	for (int k = 0; d && (n = json_at(d->t, doc_at(d, 0, "value"), k)) >= 0; k++) az_pr(p, d, n);
	d = page_doc(p, Q_ITEMS, 0);
	for (int k = 0; d && (n = json_at(d->t, doc_at(d, 0, "value"), k)) >= 0; k++) az_item(p, d, n);
	/* a pull request's builds stand with it; here the main branch's and yours */
	char main[256] = "", mine[300];
	if ((d = page_doc(p, Q_REPO, 0))) snprintf(main, sizeof main, "%s", page_str(p, d, doc_at(d, 0, "defaultBranch")));
	snprintf(mine, sizeof mine, "refs/heads/%s", p->branch);
	az_branch(p, main);
	if (strcmp(main, mine)) az_branch(p, mine);
}

/* --- the screen ------------------------------------------------------------------------ */

static void ask(Page *p, int round)
{
	if (!p->data && !(p->data = calloc(1, sizeof(In)))) { p->r.bad = 1; return; }
	if (p->site.az) az_ask(p, round);
	else if (!round) gh_ask(p);
}

static const Item *of(const Page *p, const View *v, int i)
{
	const In *in = p->data;
	for (; i >= 0 && v->sec[i].type != T_ITEM; i = v->sec[i].parent) {}
	for (int k = 0; in && i >= 0 && k < in->n; k++) if (!strcmp(in->r.t.s + in->it[k].key, sec_value(v, i))) return &in->it[k];
	return NULL;
}

/* x is inside y: a story's task, in the same group */
static int inside(const Item *x, const Item *y) { return x != y && x->up == y->id && y->scr == S_STORY && x->group == y->group; }

static int nested(const In *in, const Item *x)
{
	int i = 0;
	while (i < in->n && !(x->up > 0 && inside(x, &in->it[i]))) i++;
	return i < in->n;
}

static void line(Page *p, View *v, const Item *x, int w, int deep)
{
	const In *in = p->data;
	const char *t = in->r.t.s, *f = in->r.f.s, *k = t + x->key;
	/* epic, feature, story, task and one more: View.open's room */
	if (deep > 4 || sec_open(v, T_ITEM, k, strlen(k), 0) < 0) { p->r.bad = 1; return; }
	for (int i = 0; i <= deep; i++) putz(&p->r, FACE_NONE, "  ");
	/* the mark has a face of its own, the title the other one */
	for (size_t i = x->left; t[i]; i++) put(&p->r, (unsigned char)f[i], t + i, 1);
	page_right(p, t + x->right, f + x->right, strlen(t + x->right), w);
	page_line(p, v);
	for (int i = 0; deep < 4 && i < in->n; i++)
		if (in->it[i].up > 0 && inside(&in->it[i], x)) line(p, v, &in->it[i], w, deep + 1);
	sec_close(v);
}

static void view(Page *p, View *v, int w)
{
	static const char *const name[NG] = { "Needs you", "You are working on", "Waits for others", "Next up", "Builds" };
	In *in = p->data;
	if (!in) return;
	if (!in->n) {
		const Doc *d = page_doc(p, Q_GITHUB, 0);
		if (p->site.az) azure(p);
		else if (d) github(p, d);
	}
	if (in->r.bad || p->r.bad) { p->r.bad = 1; return; }
	int n[NG] = { 0 };
	for (int i = 0; i < in->n; i++) n[in->it[i].group] += !nested(in, &in->it[i]);
	if (!n[G_NEEDS] && !n[G_WORK] && !n[G_WAITS] && p->ndoc) {
		char t[256];
		unsigned char f[256];
		for (size_t row = 0, k; (k = tools_asleep((int)row, t, f)); row++) {
			for (int i = 0; i < (w - 41) / 2; i++) putz(&p->r, FACE_NONE, " ");
			for (size_t i = 0; i < k; i++) put(&p->r, f[i], t + i, 1);
			page_line(p, v);
		}
		page_line(p, v);
		for (int i = 0; i < (w - 23) / 2; i++) putz(&p->r, FACE_NONE, " ");
		putz(&p->r, FACE_NONE, "Nothing waits for you.");
		page_line(p, v);
		page_line(p, v);
	}
	for (int g = 0; g < NG; g++) {
		if (!n[g]) continue;
		if (sec_open(v, T_GROUP, name[g], strlen(name[g]), 0) < 0) { p->r.bad = 1; return; }
		page_heading(p, v, name[g], g == G_BUILDS ? -1 : n[g]);
		for (int i = 0; i < in->n; i++) if (in->it[i].group == g && !nested(in, &in->it[i])) line(p, v, &in->it[i], w, 0);
		page_line(p, v);
		sec_close(v);
	}
	page_failed(p, v, what);
}

static void preview(Page *p, const View *v, int i, View *out, int w)
{
	const In *in = p->data;
	const Item *x = of(p, v, i);
	if (!x) return;
	const char *t = in->r.t.s, *f = in->r.f.s;
	for (size_t a = x->body, z; ; a = z + 1) {
		z = a + strcspn(t + a, "\n");
		/* a line of one face is text, to be wrapped; one with a mark or a name is not */
		size_t k = a;
		while (k < z && f[k] == f[a]) k++;
		if (k < z) for (k = a; k < z; k++) put(&p->r, (unsigned char)f[k], t + k, 1);
		else if (z > a) {
			Str s = { 0 };
			if (str_add(&s, t + a, z - a)) p->r.bad = 1;
			else page_text(p, out, (unsigned char)f[a], s.s, w);
			str_free(&s);
			if (!t[z]) break;
			continue;
		}
		page_line(p, out);
		if (!t[z]) break;
	}
}

static void url(Page *p, const View *v, int i, Str *o)
{
	const In *in = p->data;
	const Item *x = of(p, v, i);
	if (str_addz(o, x ? in->r.t.s + x->url : p->site.web)) p->r.bad = 1;
}

static int key(Editor *e, Page *p, const View *v, int i, int k)
{
	const Item *x = k == KEY_ENTER ? of(p, v, i) : NULL;
	return x && forge_screens[x->scr] && !page_open(e, p->repo, x->scr, x->id, 0);
}

static const char *hint(Page *p, const View *v, int i)
{
	const Item *x = of(p, v, i);
	return !x ? "Tab fold   g r refresh   q close" : forge_screens[x->scr] ? "Enter open   SPC g B browser" : "Enter open in the browser";
}

static void data_free(Page *p)
{
	In *in = p->data;
	if (in) { rich_free(&in->r); free(in->it); }
	free(in);
}

const Screen inbox_screen = { "inbox", ask, view, preview, url, key, hint, data_free };
