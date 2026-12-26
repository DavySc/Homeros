/* A User Story, bug, task or other work item of Azure DevOps, or a GitHub
   issue, on one page: what is asked of you, its texts, its tasks, its pull
   requests, its history and what was said.  Opened by Enter in the inbox.
   A line that is an item of its own is a section whose value names it: "w"
   and a work item's number, "p" and a pull request's, or a page's address. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "core.h"
#include "forge.h"
#include "tools.h"

enum { Q_ISSUE, Q_ME, Q_ITEM, Q_TYPES, Q_TALK, Q_KIN, Q_LOG, Q_PR, Q_BUILD, Q_PROJ, Q_TEAM };

static const char *what(int kind)
{
	static const char *const w[] = { "The issue was", "Your name was", "The item was", "Work item types were", "Comments were",
		"Tasks were", "The history was", "A pull request was", "A build was", "The project was", "The team was" };
	return w[kind];
}

static Rich right;   /* the right end of the line being made; empty but while view runs */

static int is(Page *p, const Doc *d, int i, const char *s) { return !strcmp(page_str(p, d, i), s); }

/* --- lines, the same for both sites ----------------------------------------------------- */

static void end_line(Page *p, View *v, int w)
{
	Rich *o = &right;
	if (o->bad) p->r.bad = 1;
	else if (o->t.n) page_right(p, o->t.s, o->f.s, o->t.n, w);
	page_line(p, v);
	o->t.n = o->f.n = 0;
}

static void section(Page *p, View *v, int type, const char *value) { if (sec_open(v, type, value, strlen(value), 0) < 0) p->r.bad = 1; }

/* an item's line: its mark and title; its right end stands ready but for
   its number.  id -1: an item of another repository, which opens nowhere */
static void row(Page *p, View *v, int kind, long long id, const char *url, int mark, const char *title, int w)
{
	Rich *y = &right;
	char k[32];
	snprintf(k, sizeof k, "%c%lld", kind, id);
	section(p, v, T_ITEM, id < 0 ? "" : url ? url : k);
	putz(&p->r, FACE_NONE, "  ");
	put_mark(&p->r, mark);
	putz(&p->r, mark == M_OK ? FACE_COMMENT : FACE_NONE, title);
	snprintf(k, sizeof k, "  %c%lld", kind == 'p' && p->site.az ? '!' : '#', id);
	putz(y, id < 0 ? FACE_COMMENT : FACE_NONE, id < 0 ? "  another repository" : k);
	end_line(p, v, w);
	sec_close(v);
}

static void group(Page *p, View *v, const char *name, int n) { section(p, v, T_GROUP, name); page_heading(p, v, name, n); }
static void group_end(Page *p, View *v) { page_line(p, v); sec_close(v); }

/* a text under its heading ("": none) */
static void text(Page *p, View *v, const char *name, const char *s, int w)
{
	if (!*s) return;
	if (*name) group(p, v, name, -1);
	else section(p, v, T_GROUP, name);
	page_text(p, v, FACE_NONE, s, w);
	group_end(p, v);
}

/* the page's own item: its title; its state stands ready at the right end */
static void head(Page *p, View *v, const Doc *d, int title, int w)
{
	char k[32];
	snprintf(k, sizeof k, "w%lld", p->id);
	section(p, v, T_ITEM, k);
	putz(&p->r, FACE_FUNCTION, page_str(p, d, title));
	snprintf(k, sizeof k, "  #%lld", p->id);
	putz(&p->r, FACE_NONE, k);
	end_line(p, v, w);
	sec_close(v);
}

/* the line below, made so far, with the item this one is part of at its right end (up -1: none) */
static void part_of(Page *p, View *v, const Doc *d, int title, long long up, int w)
{
	Rich *y = &right;
	char k[32];
	snprintf(k, sizeof k, "w%lld", up < 0 ? p->id : up);
	section(p, v, T_ITEM, k);
	putz(y, FACE_COMMENT, page_str(p, d, title));
	snprintf(k, sizeof k, "  #%lld", up);
	if (up >= 0) putz(y, FACE_NONE, k);
	end_line(p, v, w);
	sec_close(v);
	page_line(p, v);
}

/* ", " and s on that line */
static void also(Page *p, const char *s)
{
	if (!*s) return;
	putz(&p->r, FACE_COMMENT, ", ");
	putz(&p->r, FACE_COMMENT, s);
}

/* the start of the tasks: how many there are and are done */
static void tasks(Page *p, View *v, const char *name, int done, int n)
{
	char c[48];
	snprintf(c, sizeof c, "  %d of %d done", done, n);
	section(p, v, T_GROUP, name);
	putz(&p->r, FACE_MARKUP_HEADING, name);
	putz(&p->r, FACE_COMMENT, c);
	page_line(p, v);
}

/* who has a task, at its line's right end */
static void owner(Page *p, const Doc *d, int name, int you)
{
	Rich *o = &right;
	if (you) putz(o, FACE_COMMENT, "you");
	else if (*page_str(p, d, name)) putz(o, FACE_COMMENT, page_str(p, d, name));
	else putz(o, FACE_MARKUP_HEADING_3, "nobody yet");
}

/* a pull request's state at its line's right end: its builds together, its review */
static void review(int build, int mark, const char *s)
{
	Rich *o = &right;
	if (build) { put_mark(o, build); putz(o, FACE_COMMENT, "build   "); }
	if (mark) put_mark(o, mark);
	putz(o, FACE_COMMENT, s);
}

/* how many comments there are; those before the last read ones are not shown */
static void comments(Page *p, View *v, long total, int read)
{
	group(p, v, "Comments", (int)total);
	if (total <= read) return;
	putz(&p->r, FACE_COMMENT, "The older ones are on the site");
	page_line(p, v);
}

/* A comment of d, by who at when: asks: it stands on top, you have not answered it */
static void comment(Page *p, View *v, const Doc *d, int who, int when, int body, int html, int asks, int w)
{
	Rich *o = &p->r;
	section(p, v, T_GROUP, page_str(p, d, when));
	putz(o, FACE_DASHBOARD_FROG, page_str(p, d, who));
	putz(o, FACE_COMMENT, asks ? "  asks you, " : "  ");
	put_ago(p, o, FACE_COMMENT, page_time(p, d, when));
	putz(o, FACE_COMMENT, " ago");
	page_line(p, v);
	page_text(p, v, FACE_NONE, html ? page_html(p, d, body) : page_str(p, d, body), w);
	group_end(p, v);
}

/* --- GitHub ------------------------------------------------------------------------------ */

#define ISSUE "data.repository.issue"
#define QUERY "query($o:String!,$r:String!,$n:Int!){viewer{login} repository(owner:$o,name:$r){id assignableUsers(first:100){nodes{login}} issue(number:$n){" \
	"id number title body state assignees(first:10){nodes{login}} milestone{title} issueType{name} parent{number title url}" \
	" subIssues(first:100){totalCount nodes{number title url state assignees(first:10){nodes{login}}}} subIssuesSummary{completed}" \
	" closedByPullRequestsReferences(first:20,includeClosedPrs:true){nodes{number title url state isDraft reviewDecision" \
	" commits(last:1){nodes{commit{statusCheckRollup{state}}}}}}" \
	" comments(last:100){totalCount nodes{author{__typename login} body createdAt}}}}}"

static void gh_ask(Page *p)
{
	const Site *s = &p->site;
	Str b = { 0 };
	if (str_addf(&b, "{\"query\":\"%s\",\"variables\":{\"o\":\"%s\",\"r\":\"%s\",\"n\":%lld}}", QUERY, s->org, s->repo, p->id)) p->r.bad = 1;
	else page_ask(p, Q_ISSUE, p->id, b.s, "https://api.github.com/graphql");
	str_free(&b);
}

/* the number of issue or pull request n if it is one of this repository's, else -1 */
static long long gh_ours(Page *p, const Doc *d, int n, const char *kind)
{
	char u[900];
	long long id = page_id(p, d, doc_at(d, n, "number"));
	snprintf(u, sizeof u, "%s/%s/%lld", p->site.web, kind, id);
	return strcasecmp(page_str(p, d, doc_at(d, n, "url")), u) ? -1 : id;
}

/* an open issue is not started while nobody has it */
static int gh_issue(Page *p, const Doc *d, int n)
{
	return is(p, d, doc_at(d, n, "state"), "CLOSED") ? M_OK : doc_at(d, n, "assignees.nodes.0") < 0 ? M_WAIT : M_RUN;
}

static void gh_pr(Page *p, View *v, const Doc *d, int n, int w)
{
	long long id = gh_ours(p, d, n, "pull");
	int open = is(p, d, doc_at(d, n, "state"), "OPEN"), merged = is(p, d, doc_at(d, n, "state"), "MERGED");
	int build = gh_mark(page_str(p, d, doc_at(d, n, "commits.nodes.0.commit.statusCheckRollup.state")));
	char r = *page_str(p, d, doc_at(d, n, "reviewDecision"));
	if (!open) review(M_NONE, M_NONE, merged ? "merged" : "closed");
	else if (json_true(d->s.s, d->t, doc_at(d, n, "isDraft"))) review(build, M_NONE, "draft");
	else if (r) review(build, r == 'A' ? M_OK : r == 'C' ? M_BAD : M_WAIT, r == 'A' ? "approved" : r == 'C' ? "changes asked" : "to be reviewed");
	else review(build, M_NONE, "");
	row(p, v, 'p', id, NULL, merged ? M_OK : open ? M_RUN : M_NONE, page_str(p, d, doc_at(d, n, "title")), w);
}

static void gh_comment(Page *p, View *v, const Doc *d, int n, int asks, int w)
{
	comment(p, v, d, doc_at(d, n, "author.login"), doc_at(d, n, "createdAt"), doc_at(d, n, "body"), 0, asks, w);
}

static void github(Page *p, View *v, const Doc *d, int w)
{
	int i = doc_at(d, 0, ISSUE), a, n, k, mine = 0, asks = -1, m = gh_issue(p, d, i);
	if (page_id(p, d, doc_at(d, i, "number")) < 0) return;   /* page_failed says why */
	snprintf(p->me, sizeof p->me, "%s", page_str(p, d, doc_at(d, 0, "data.viewer.login")));
	put_mark(&right, m);
	putz(&right, FACE_NONE, m == M_OK ? "Closed" : "Open");
	head(p, v, d, doc_at(d, i, "title"), w);
	const char *type = page_str(p, d, doc_at(d, i, "issueType.name"));
	putz(&p->r, FACE_COMMENT, *type ? type : "Issue");
	a = doc_at(d, i, "assignees.nodes");
	for (k = 0; (n = json_at(d->t, a, k)) >= 0; k++) {
		int you = is(p, d, doc_at(d, n, "login"), p->me);
		mine |= you;
		also(p, you ? "you" : page_str(p, d, doc_at(d, n, "login")));
	}
	if (!k) also(p, "nobody yet");
	also(p, page_str(p, d, doc_at(d, i, "milestone.title")));
	n = doc_at(d, i, "parent");
	part_of(p, v, d, doc_at(d, n, "title"), gh_ours(p, d, n, "issues"), w);

	/* the last word, if it is another person's: a program's does not count */
	int talk = doc_at(d, i, "comments.nodes"), read = 0;
	for (; (n = json_at(d->t, talk, read)) >= 0; read++)
		if (mine && is(p, d, doc_at(d, n, "author.__typename"), "User")) asks = is(p, d, doc_at(d, n, "author.login"), p->me) ? -1 : read;
	if (asks >= 0) gh_comment(p, v, d, json_at(d->t, talk, asks), 1, w);
	text(p, v, "", page_str(p, d, doc_at(d, i, "body")), w);

	a = doc_at(d, i, "subIssues.nodes");
	if (json_at(d->t, a, 0) >= 0) tasks(p, v, "Sub-issues", (int)json_int(d->s.s, d->t, doc_at(d, i, "subIssuesSummary.completed")),
	                                    (int)json_int(d->s.s, d->t, doc_at(d, i, "subIssues.totalCount")));
	for (k = 0; (n = json_at(d->t, a, k)) >= 0; k++) {
		int who = doc_at(d, n, "assignees.nodes.0.login");
		long long id = gh_ours(p, d, n, "issues");
		m = gh_issue(p, d, n);
		owner(p, d, who, is(p, d, who, p->me));
		row(p, v, 'w', id, NULL, m, page_str(p, d, doc_at(d, n, "title")), w);
	}
	if (k) group_end(p, v);

	a = doc_at(d, i, "closedByPullRequestsReferences.nodes");
	if (json_at(d->t, a, 0) >= 0) group(p, v, "Code", -1);
	for (k = 0; (n = json_at(d->t, a, k)) >= 0; k++) gh_pr(p, v, d, n, w);
	if (k) group_end(p, v);

	if (read > (asks >= 0)) comments(p, v, json_int(d->s.s, d->t, doc_at(d, i, "comments.totalCount")) - (asks >= 0), read - (asks >= 0));
	for (k = 0; k < read; k++) if (k != asks) gh_comment(p, v, d, json_at(d->t, talk, k), 0, w);
	if (read > (asks >= 0)) group_end(p, v);
}

/* --- Azure DevOps ------------------------------------------------------------------------- */

#define ORG "https://dev.azure.com/%s/"
#define API ORG "%s/_apis/"

/* the number a link's address ends with; -1 none */
static long long last_number(const char *s)
{
	size_t n = strlen(s), a = n;
	while (a && s[a - 1] >= '0' && s[a - 1] <= '9') a--;
	return a < n ? strtoll(s + a, NULL, 10) : -1;
}

enum { L_NONE, L_CHILD, L_PARENT, L_PR };
/* what link k of the item is, and to which number; -1 past the last */
static int link_at(Page *p, const Doc *d, int k, long long *id)
{
	int n = json_at(d->t, doc_at(d, 0, "relations"), k), r = L_NONE;
	if (n < 0) return -1;
	const char *s = page_str(p, d, doc_at(d, n, "rel"));
	if (!strcmp(s, "System.LinkTypes.Hierarchy-Forward")) r = L_CHILD;
	else if (!strcmp(s, "System.LinkTypes.Hierarchy-Reverse")) r = L_PARENT;
	else if (!strcmp(s, "ArtifactLink")) r = L_PR;
	s = page_str(p, d, doc_at(d, n, "url"));
	/* vstfs:///Git/PullRequestId/PROJECT%2FREPOSITORY%2F412 */
	if (r == L_PR && strncmp(s, "vstfs:///Git/PullRequestId/", 27)) r = L_NONE;
	*id = r ? last_number(s) : -1;
	return *id < 0 ? L_NONE : r;
}

static void az_ask(Page *p, int round)
{
	const Site *s = &p->site;
	const Doc *d;
	if (!round) {
		page_ask(p, Q_ME, 0, NULL, ORG "_apis/connectionData", s->org);
		page_ask(p, Q_ITEM, p->id, NULL, API "wit/workitems/%lld?$expand=relations&api-version=7.1", s->org, s->proj, p->id);
		page_ask(p, Q_PROJ, 0, NULL, ORG "_apis/projects/%s?api-version=7.1", s->org, s->proj);
		page_ask(p, Q_TYPES, 0, NULL, API "wit/workitemtypes?api-version=7.1", s->org, s->proj);
		page_ask(p, Q_TALK, p->id, NULL, API "wit/workItems/%lld/comments?$top=100&order=desc&api-version=7.1-preview.4", s->org, s->proj, p->id);
	} else if (round == 1 && (d = page_doc(p, Q_ITEM, p->id))) {
		const Doc *t = page_doc(p, Q_PROJ, 0);
		if (t) page_ask(p, Q_TEAM, 0, NULL, ORG "_apis/projects/%s/teams/%s/members?$top=500&api-version=7.1", s->org, s->proj,
		                page_str(p, t, doc_at(t, 0, "defaultTeam.id")));
		Str b = { 0 };
		long long id;
		long rev = json_int(d->s.s, d->t, doc_at(d, 0, "rev"));
		/* oldest first, so the last ones are asked for by their place */
		page_ask(p, Q_LOG, p->id, NULL, API "wit/workItems/%lld/updates?$skip=%ld&api-version=7.1", s->org, s->proj, p->id, rev > 50 ? rev - 50 : 0);
		for (int k = 0, l; (l = link_at(p, d, k, &id)) >= 0; k++) {
			if ((l == L_CHILD || l == L_PARENT) && str_addf(&b, "%s%lld", b.n ? "," : "{\"errorPolicy\":\"omit\",\"ids\":[", id)) p->r.bad = 1;
			if (l != L_PR) continue;
			page_ask(p, Q_PR, id, NULL, ORG "_apis/git/pullrequests/%lld?api-version=7.1", s->org, id);
			page_ask(p, Q_BUILD, id, NULL, API "build/builds?branchName=refs/pull/%lld/merge&maxBuildsPerDefinition=1&api-version=7.1", s->org, s->proj, id);
		}
		if (b.n && str_addz(&b, "],\"fields\":[\"System.Title\",\"System.WorkItemType\",\"System.State\",\"System.AssignedTo\"]}")) p->r.bad = 1;
		if (b.n) page_ask(p, Q_KIN, 0, b.s, API "wit/workitemsbatch?api-version=7.1", s->org, s->proj);
		str_free(&b);
	}
}

/* the item's texts: the heading each stands under, its field */
static const struct { const char *name, *field; } TEXT[] = { { "title", "System.Title" }, { "", "System.Description" },
	{ "Steps to reproduce", "Microsoft.VSTS.TCM.ReproSteps" }, { "Acceptance criteria", "Microsoft.VSTS.Common.AcceptanceCriteria" } };
enum { NTEXT = sizeof TEXT / sizeof *TEXT };

/* long text k is Markdown: each says so itself */
static int az_md(Page *p, const Doc *d, int k)
{
	return is(p, d, json_get(d->s.s, d->t, doc_at(d, 0, "multilineFieldsFormat"), TEXT[k].field), "markdown");
}

static void az_text(Page *p, View *v, const Doc *d, int k, int w)
{
	int i = az_field(d, 0, TEXT[k].field), md = az_md(p, d, k);
	text(p, v, TEXT[k].name, md ? page_str(p, d, i) : page_html(p, d, i), w);
}

/* the last part of an iteration's path; "" for the project's own, which is no sprint */
static const char *sprint(const char *path) { const char *s = strrchr(path, '\\'); return s ? s + 1 : ""; }

static void az_pr(Page *p, View *v, long long id, int w)
{
	const Doc *d = page_doc(p, Q_PR, id), *b = page_doc(p, Q_BUILD, id);
	int build = M_NONE, no = 0, yes = 0, n;
	if (!d) return;                    /* page_failed says why */
	for (int k = 0; b && (n = json_at(b->t, doc_at(b, 0, "value"), k)) >= 0; k++) build = page_worse(az_build(p, b, n), build);
	for (int k = 0; (n = json_at(d->t, doc_at(d, 0, "reviewers"), k)) >= 0; k++) {
		const char *vote = page_str(p, d, doc_at(d, n, "vote"));
		no |= *vote == '-';
		yes += *vote > '0' && *vote <= '9';
	}
	int merged = is(p, d, doc_at(d, 0, "status"), "completed"), open = is(p, d, doc_at(d, 0, "status"), "active");
	char s[48];
	snprintf(s, sizeof s, "%d approved", yes);
	if (!open) review(M_NONE, M_NONE, merged ? "merged" : "closed");
	else if (json_true(d->s.s, d->t, doc_at(d, 0, "isDraft"))) review(build, M_NONE, "draft");
	else review(build, no ? M_BAD : yes ? M_OK : M_WAIT, no ? "changes asked" : yes ? s : "to be reviewed");
	/* one in another repository of the project opens in the browser */
	Site o;
	char u[900];
	int other = !forge_site(page_str(p, d, doc_at(d, 0, "repository.remoteUrl")), &o) && strcasecmp(o.web, p->site.web);
	if (other && (!o.az || strcasecmp(o.org, p->site.org) || strcasecmp(o.proj, p->site.proj))) id = -1;
	if (other) snprintf(u, sizeof u, ORG "%s/_git/%s/pullrequest/%lld", p->site.org, p->site.proj, o.repo, id);
	row(p, v, 'p', id, other ? u : NULL, merged ? M_OK : open ? M_RUN : M_NONE, page_str(p, d, doc_at(d, 0, "title")), w);
}

/* what update n did, as one line; 0: nothing worth one */
static int az_did(Page *p, View *v, const Doc *d, int n, int w)
{
	static const struct { const char *field, *did; } t[] = {
		{ "System.State", "moved it to " }, { "System.AssignedTo", "gave it to " }, { "System.IterationPath", "planned it in " },
		{ "System.Title", "renamed it" }, { "System.Description", "changed the text" }, { "Microsoft.VSTS.TCM.ReproSteps", "changed the text" },
		{ "Microsoft.VSTS.Common.AcceptanceCriteria", "changed the acceptance criteria" } };
	Rich *y = &right;
	int f = doc_at(d, n, "fields"), made = json_int(d->s.s, d->t, doc_at(d, n, "rev")) == 1, some = made;
	putz(&p->r, FACE_COMMENT, "  ");
	putz(&p->r, FACE_COMMENT, page_str(p, d, doc_at(d, n, "revisedBy.displayName")));
	if (made) putz(&p->r, FACE_COMMENT, " made it");
	for (size_t i = 0; !made && i < sizeof t / sizeof *t; i++) {
		int c = json_get(d->s.s, d->t, f, t[i].field), to = doc_at(d, c, "newValue");
		if (c < 0) continue;
		const char *s = page_str(p, d, i == 1 ? doc_at(d, to, "displayName") : to);
		if (i == 2 && !*(s = sprint(s))) continue;
		putz(&p->r, FACE_COMMENT, some++ ? ", " : " ");
		if (i == 1 && !*s) { putz(&p->r, FACE_COMMENT, "gave it to nobody"); continue; }
		putz(&p->r, FACE_COMMENT, t[i].did);
		if (i < 3) putz(&p->r, FACE_COMMENT, s);
	}
	if (!some) { p->r.t.n = p->r.f.n = 0; return 0; }
	long at = page_time(p, d, doc_at(d, json_get(d->s.s, d->t, f, "System.ChangedDate"), "newValue"));
	if (at) { put_ago(p, y, FACE_COMMENT, at); putz(y, FACE_COMMENT, " ago"); }
	end_line(p, v, w);
	return 1;
}

static void az_comment(Page *p, View *v, const Doc *d, int n, int asks, int w)
{
	comment(p, v, d, doc_at(d, n, "createdBy.displayName"), doc_at(d, n, "createdDate"), doc_at(d, n, "text"),
	        !is(p, d, doc_at(d, n, "format"), "markdown"), asks, w);
}

static void azure(Page *p, View *v, const Doc *d, int w)
{
	const Doc *types = page_doc(p, Q_TYPES, 0), *kin = page_doc(p, Q_KIN, 0), *talk = page_doc(p, Q_TALK, p->id), *log = page_doc(p, Q_LOG, p->id);
	const Doc *me = page_doc(p, Q_ME, 0);
	long long id, up = -1;
	int n, k, l, who = az_field(d, 0, "System.AssignedTo"), total = 0, done = 0, all = 1;
	if (me) snprintf(p->me, sizeof p->me, "%s", page_str(p, me, doc_at(me, 0, "authenticatedUser.id")));
	int mine = az_me(p, d, who);
	put_mark(&right, az_state(p, types, d, 0));
	putz(&right, FACE_NONE, page_str(p, d, az_field(d, 0, "System.State")));
	head(p, v, d, az_field(d, 0, "System.Title"), w);
	putz(&p->r, FACE_COMMENT, page_str(p, d, az_field(d, 0, "System.WorkItemType")));
	also(p, mine ? "you" : who < 0 ? "nobody yet" : page_str(p, d, doc_at(d, who, "displayName")));
	/* Agile's name, and Scrum's */
	n = az_field(d, 0, "Microsoft.VSTS.Scheduling.StoryPoints");
	const char *points = page_str(p, d, n >= 0 ? n : az_field(d, 0, "Microsoft.VSTS.Scheduling.Effort"));
	if (*points) {
		size_t z = strlen(points);
		putz(&p->r, FACE_COMMENT, ", ");
		put(&p->r, FACE_COMMENT, points, z > 2 && !strcmp(points + z - 2, ".0") ? z - 2 : z);
		putz(&p->r, FACE_COMMENT, " points");
	}
	also(p, sprint(page_str(p, d, az_field(d, 0, "System.IterationPath"))));
	for (k = 0; (l = link_at(p, d, k, &id)) >= 0; k++) if (l == L_PARENT) up = id;
	int kids = kin ? doc_at(kin, 0, "value") : -1, parent = -1;
	for (k = 0; kin && (n = json_at(kin->t, kids, k)) >= 0; k++) {
		id = page_id(p, kin, doc_at(kin, n, "id"));
		if (id == up) parent = az_field(kin, n, "System.Title");
		else if (id >= 0) {
			total++;
			done += az_state(p, types, kin, n) == M_OK;
			all &= is(p, kin, az_field(kin, n, "System.WorkItemType"), "Task");
		}
	}
	part_of(p, v, kin ? kin : d, parent, up, w);

	/* the newest comes first */
	int said = talk ? doc_at(talk, 0, "comments") : -1, read = 0;
	int asks = talk && mine && (n = json_at(talk->t, said, 0)) >= 0 && !az_me(p, talk, doc_at(talk, n, "createdBy"));
	while (talk && json_at(talk->t, said, read) >= 0) read++;
	if (asks) az_comment(p, v, talk, json_at(talk->t, said, 0), 1, w);
	for (k = 1; k < NTEXT; k++) az_text(p, v, d, k, w);

	if (total) tasks(p, v, all ? "Tasks" : "Parts", done, total);
	for (k = 0; total && (n = json_at(kin->t, kids, k)) >= 0; k++) {
		int has = az_field(kin, n, "System.AssignedTo");
		if ((id = page_id(p, kin, doc_at(kin, n, "id"))) < 0 || id == up) continue;
		owner(p, kin, doc_at(kin, has, "displayName"), az_me(p, kin, has));
		l = az_state(p, types, kin, n);
		row(p, v, 'w', id, NULL, l, page_str(p, kin, az_field(kin, n, "System.Title")), w);
	}
	if (total) group_end(p, v);

	int code = 0;
	for (k = 0; (l = link_at(p, d, k, &id)) >= 0; k++) {
		if (l != L_PR || !page_doc(p, Q_PR, id)) continue;
		if (!code++) group(p, v, "Code", -1);
		az_pr(p, v, id, w);
	}
	if (code) group_end(p, v);

	for (l = 0; log && json_at(log->t, doc_at(log, 0, "value"), l) >= 0; l++) {}
	if (l) group(p, v, "History", -1);
	for (k = 0, n = l; n-- && k < 8; ) k += az_did(p, v, log, json_at(log->t, doc_at(log, 0, "value"), n), w);
	if (l) group_end(p, v);

	if (read > asks) comments(p, v, json_int(talk->s.s, talk->t, doc_at(talk, 0, "totalCount")) - asks, read - asks);
	for (k = read; k-- > asks; ) az_comment(p, v, talk, json_at(talk->t, said, k), 0, w);
	if (read > asks) group_end(p, v);
}

/* --- the screen --------------------------------------------------------------------------- */

static void ask(Page *p, int round)
{
	if (p->site.az) az_ask(p, round);
	else if (!round) gh_ask(p);
}

static void view(Page *p, View *v, int w)
{
	const Doc *d = page_doc(p, p->site.az ? Q_ITEM : Q_ISSUE, p->id);
	if (d) (p->site.az ? azure : github)(p, v, d, w);
	rich_free(&right);
	page_failed(p, v, what);
}

/* what the item of section i is named by, "" one of another repository; NULL: i is in none */
static const char *of(const View *v, int i)
{
	while (i >= 0 && v->sec[i].type != T_ITEM) i = v->sec[i].parent;
	return i < 0 ? NULL : sec_value(v, i);
}

static void url(Page *p, const View *v, int i, Str *o)
{
	const char *s = of(v, i);
	const Site *t = &p->site;
	long long id = s ? last_number(s) : p->id;
	if (s && !*s) return;
	if (s && *s == 'h' ? str_addz(o, s) : s && *s == 'p' ? str_addf(o, "%s/%s/%lld", t->web, t->az ? "pullrequest" : "pull", id)
	    : t->az ? str_addf(o, ORG "%s/_workitems/edit/%lld", t->org, t->proj, id) : str_addf(o, "%s/issues/%lld", t->web, id)) p->r.bad = 1;
}

/* the screen that opens what s names; -1: the browser does */
static int opens(const Page *p, const char *s)
{
	int scr = !s ? -1 : *s == 'p' ? S_PR : *s == 'w' && last_number(s) != p->id ? S_STORY : -1;
	return scr >= 0 && forge_screens[scr] ? scr : -1;
}

/* --- changes ------------------------------------------------------------------------------- */

#define HUB "https://api.github.com/"

/* A text and its request's body.  text: which of TEXT; was: how it stood when it was begun */
typedef struct { int text; Str was, body; char draft[64]; } Sent;

/* the text written below.  k: the key it began with */
static struct { int k; long long id; long rev; Sent s; } W;
/* p->data, a Sent: the text on its way to the site, its draft "" when a
   choice is.  Of the page, as the next text and another page's begin before
   the answer (Edit.tla) */

static void done(Editor *e, Page *p, const Doc *d)
{
	const char *why = page_why(p, d), *draft = ((Sent *)p->data)->draft;
	if (why) core_msg(e, "%s%s: %s", d->code ? "Not changed" : "No answer, so look whether it was changed", *draft ? ", your text is kept" : "", why);
	else if (*draft) page_draft_done(p, draft);
	page_again(e, p);
}

/* sends s (NULL: a choice) with body to url, by GET when method is NULL */
static void change(Editor *e, Page *p, Sent *s, void (*then)(Editor *, Page *, const Doc *), const char *method, const char *body, const char *url)
{
	if (!p->data && !(p->data = calloc(1, sizeof(Sent)))) { core_msg(e, "git: out of memory"); return; }
	Sent *out = p->data, was = *out;
	if (page_send(e, p, then, method, body && *body == '[' ? "application/json-patch+json" : NULL, body, "%s", url)) {
		if (s) core_msg(e, "Not sent, as the page is busy: %c opens your text again", W.k);
	} else if (!s) *out->draft = 0;
	else { *out = *s; *s = was; }
}

/* the address of item id, or of what sub names under it */
static void place(const Page *p, long long id, const char *sub, char *u, size_t n)
{
	const Site *s = &p->site;
	if (s->az) snprintf(u, n, API "wit/workitems/%lld%s", s->org, s->proj, id, *sub ? sub : "?api-version=7.1");
	else snprintf(u, n, HUB "repos/%s/%s/issues/%lld%s", s->org, s->repo, id, sub);
}

/* the start of an Azure DevOps change: refused when the item is no longer at rev */
static int at_rev(Str *b, long rev) { return str_addf(b, "[{\"op\":\"test\",\"path\":\"/rev\",\"value\":%ld}", rev); }

/* value at path/name; a title is its first line */
static int op(Str *b, const char *path, const char *name, const char *value)
{
	size_t n = strcmp(name, "System.Title") ? strlen(value) : strcspn(value, "\n");
	return str_addf(b, "%s{\"op\":\"add\",\"path\":\"/%s/%s\",\"value\":\"", b->s[b->n - 1] == '[' ? "" : ",", path, name)
		|| str_addq(b, value, n) < 0 || str_addz(b, "\"}");
}

/* item id's answer, and the value *n in it, among those read with the page; NULL none */
static const Doc *item_of(Page *p, long long id, int *n)
{
	int az = p->site.az, own = id == p->id;
	const Doc *d = az ? page_doc(p, own ? Q_ITEM : Q_KIN, own ? id : 0) : page_doc(p, Q_ISSUE, p->id);
	if (!d) return NULL;
	int a = own ? -1 : doc_at(d, 0, az ? "value" : ISSUE ".subIssues.nodes");
	*n = own ? doc_at(d, 0, az ? "" : ISSUE) : -1;
	for (int k = 0, i; (i = json_at(d->t, a, k)) >= 0; k++) if (page_id(p, d, doc_at(d, i, az ? "id" : "number")) == id) *n = i;
	return *n < 0 ? NULL : d;
}

/* --- a state or a person, picked from a list */

/* The choices: what each says, and the change it is, whole when the list
   opens, so the item can only change as the page showed it: 'P' PATCH, '+'
   POST or '-' DELETE and the body.  Each ends in a NUL. */
static struct { char url[1024]; Str label, body; int n; } C;

static void chosen(Editor *e, int i)
{
	Page *p = page_here(e, &story_screen);
	const char *s = C.body.s;
	if (!p) return;
	while (i--) s += strlen(s) + 1;
	change(e, p, NULL, done, *s == 'P' ? "PATCH" : *s == '+' ? "POST" : "DELETE", s + 1, C.url);
}

static int choice(const char *label, const char *more)
{
	C.n++;
	return str_addf(&C.label, "%s%s", label, more) || str_add(&C.label, "", 1);
}

/* an Azure DevOps field set to value */
static int az_choice(const char *label, int now, long rev, const char *field, const char *value)
{
	return choice(label, now ? "  (now)" : "") || str_addz(&C.body, "P") || at_rev(&C.body, rev) || op(&C.body, "fields", field, value)
		|| str_add(&C.body, "]", 2);
}

static int states(Page *p, const Doc *d, int n)
{
	if (!p->site.az) {
		static const char *const t[][2] = { { "Open", "P{\"state\":\"open\"}" }, { "Closed as completed", "P{\"state\":\"closed\",\"state_reason\":\"completed\"}" },
			{ "Closed as not planned", "P{\"state\":\"closed\",\"state_reason\":\"not_planned\"}" } };
		int r = 0;
		for (int i = 0; i < 3; i++) r |= choice(t[i][0], "") || str_add(&C.body, t[i][1], strlen(t[i][1]) + 1);
		return r;
	}
	const Doc *types = page_doc(p, Q_TYPES, 0);
	char type[128], now[128], s[128];
	int r = 0, t, a = -1;
	snprintf(type, sizeof type, "%s", page_str(p, d, az_field(d, n, "System.WorkItemType")));
	snprintf(now, sizeof now, "%s", page_str(p, d, az_field(d, n, "System.State")));
	for (int k = 0; types && (t = json_at(types->t, doc_at(types, 0, "value"), k)) >= 0; k++)
		if (is(p, types, doc_at(types, t, "name"), type)) a = doc_at(types, t, "states");
	for (int k = 0; types && (t = json_at(types->t, a, k)) >= 0; k++) {
		snprintf(s, sizeof s, "%s", page_str(p, types, doc_at(types, t, "name")));
		r |= az_choice(s, !strcmp(s, now), json_int(d->s.s, d->t, doc_at(d, n, "rev")), "System.State", s);
	}
	return r;
}

/* Azure DevOps has one person on an item, of the project's own team; GitHub
   several, so there one who has it is taken off */
static int people(Page *p, const Doc *d, int n)
{
	const Doc *l = p->site.az ? page_doc(p, Q_TEAM, 0) : d, *me = page_doc(p, Q_ME, 0);
	int a = doc_at(l ? l : d, 0, p->site.az ? "value" : "data.repository.assignableUsers.nodes"), r = 0, has = -1, i;
	char id[128], name[256], who[600];
	long rev = json_int(d->s.s, d->t, doc_at(d, n, "rev"));
	if (p->site.az) {
		has = az_field(d, n, "System.AssignedTo");
		i = az_me(p, d, has);
		if (me) snprintf(who, sizeof who, "%s", page_str(p, me, doc_at(me, 0, "authenticatedUser.properties.Account.$value")));
		if (me && *who) r |= az_choice("you", i, rev, "System.AssignedTo", who);   /* an empty name would be nobody */
		r |= az_choice("nobody", has < 0, rev, "System.AssignedTo", "");
	}
	for (int k = 0; l && (i = json_at(l->t, a, k)) >= 0; k++) {
		if (p->site.az) {
			i = doc_at(l, i, "identity");
			if (az_me(p, l, i) || json_true(l->s.s, l->t, doc_at(l, i, "isContainer"))) continue;
			snprintf(id, sizeof id, "%s", page_str(p, l, doc_at(l, i, "id")));
			snprintf(name, sizeof name, "%s", page_str(p, l, doc_at(l, i, "displayName")));
			snprintf(who, sizeof who, "%s<%s>", name, page_str(p, l, doc_at(l, i, "uniqueName")));
			r |= az_choice(name, is(p, d, doc_at(d, has, "id"), id), rev, "System.AssignedTo", who);
			continue;
		}
		snprintf(name, sizeof name, "%s", page_str(p, d, doc_at(d, i, "login")));
		int on = 0;
		for (int j = 0, h; (h = json_at(d->t, doc_at(d, n, "assignees.nodes"), j)) >= 0; j++) on |= is(p, d, doc_at(d, h, "login"), name);
		r |= choice(name, on ? "  (take off)" : "") || str_add(&C.body, on ? "-" : "+", 1)
			|| str_addz(&C.body, "{\"assignees\":[\"") || str_addq(&C.body, name, strlen(name)) < 0 || str_add(&C.body, "\"]}", 4);
	}
	return r;
}

enum { NPICK = 512 };
static void pick(Editor *e, Page *p, long long id, int k)
{
	const char *item[NPICK];
	char title[64];
	int n;
	const Doc *d = item_of(p, id, &n);
	C.n = 0; C.label.n = C.body.n = 0;
	place(p, id, k == 'a' && !p->site.az ? "/assignees" : "", C.url, sizeof C.url);
	if (d && (k == 's' ? states : people)(p, d, n)) { core_msg(e, "git: out of memory"); return; }
	if (!C.n) { core_msg(e, "The choices were not read: the last lines say why"); return; }
	if (C.n > NPICK) C.n = NPICK;
	const char *s = C.label.s;
	for (int i = 0; i < C.n; i++, s += strlen(s) + 1) item[i] = s;
	snprintf(title, sizeof title, "%s of #%lld", k == 's' ? "State" : "Assignee", id);
	tools_select(e, title, item, C.n, chosen);
}

/* --- a comment, a task or a text, written below */

/* string i of d as it is written, but for a \r before a line's end; 0 ok */
static int raw(const Doc *d, int i, Str *o)
{
	o->n = 0;
	if (str_addz(o, "")) return -1;
	if (i < 0 || d->t[i].type != 's') return 0;
	if (str_add(o, d->s.s + d->t[i].a, d->t[i].z - d->t[i].a)) return -1;
	size_t n = json_str(d->s.s, d->t, i, o->s), k = 0;
	for (size_t j = 0; j < n; j++) if (o->s[j] != '\r') o->s[k++] = o->s[j];
	o->s[o->n = k] = 0;
	return 0;
}

/* GitHub has no version to name: the text is read again, and changed if it is still the one that was edited */
static void unchanged(Editor *e, Page *p, const Doc *d)
{
	Sent *s = p->data;
	Str now = { 0 };
	char u[1024];
	if (page_why(p, d)) done(e, p, d);
	else if (raw(d, doc_at(d, 0, s->text ? "body" : "title"), &now) || strcmp(now.s, s->was.s)) {
		core_msg(e, "Not changed: somebody else did meanwhile. Yours is kept, i opens it again");
		page_again(e, p);
	} else {
		place(p, p->id, "", u, sizeof u);
		page_send(e, p, done, "PATCH", NULL, s->body.s, "%s", u);
	}
	str_free(&now);
}

/* the pair "a":"s" of an object, which it begins when b is empty */
static int pair(Str *b, const char *a, const char *s, size_t n)
{
	return str_addf(b, "%s\"%s\":\"", !b->n ? "{" : b->s[b->n - 1] == '{' ? "" : ",", a) || str_addq(b, s, n) < 0 || str_addz(b, "\"");
}

/* a task under the item: its first line is its title, the rest its text.
   It is planned where its story is, as the site does it */
static int task(Page *p, const char *s, char *u, size_t z)
{
	const Site *t = &p->site;
	Str *b = &W.s.body;
	int n, r = -1;
	const Doc *d = item_of(p, p->id, &n);
	size_t line = strcspn(s, "\n");
	const char *rest = s + line + strspn(s + line, "\n");
	if (d && t->az) {
		snprintf(u, z, API "wit/workitems/$Task?api-version=7.1", t->org, t->proj);
		r = str_addz(b, "[") || op(b, "fields", "System.Title", s)
			|| op(b, "fields", "System.AreaPath", page_str(p, d, az_field(d, n, "System.AreaPath")))
			|| op(b, "fields", "System.IterationPath", page_str(p, d, az_field(d, n, "System.IterationPath")))
			|| (*rest && (op(b, "fields", TEXT[1].field, rest) || op(b, "multilineFieldsFormat", TEXT[1].field, "Markdown")))
			|| str_addf(b, ",{\"op\":\"add\",\"path\":\"/relations/-\",\"value\":{\"rel\":\"System.LinkTypes.Hierarchy-Reverse\",\"url\":\"" ORG
			            "_apis/wit/workItems/%lld\"}}]", t->org, p->id);
	} else if (d) {
		snprintf(u, z, "%s", HUB "graphql");
		char repo[128], up[128];
		snprintf(repo, sizeof repo, "%s", page_str(p, d, doc_at(d, 0, "data.repository.id")));
		snprintf(up, sizeof up, "%s", page_str(p, d, doc_at(d, n, "id")));
		r = str_addz(b, "{\"query\":\"mutation($i:CreateIssueInput!){createIssue(input:$i){issue{number}}}\",\"variables\":{\"i\":{")
			|| pair(b, "repositoryId", repo, strlen(repo)) || pair(b, "parentIssueId", up, strlen(up)) || pair(b, "title", s, line)
			|| pair(b, "body", rest, strlen(rest)) || str_addz(b, "}}}");
	}
	return r;
}

static void written(Editor *e, Page *p, const char *s)
{
	char u[1024];
	Str *b = &W.s.body;
	int az = p->site.az, text = W.s.text, r, again = W.k == 'i' && !az;
	size_t n = strlen(s);
	b->n = 0;
	if (W.k == 'c') {
		place(p, W.id, az ? "/comments?format=0&api-version=7.2-preview.4" : "/comments", u, sizeof u);   /* 0: Markdown */
		r = pair(b, az ? "text" : "body", s, n) || str_addz(b, "}");
	} else if (W.k == 't') r = task(p, s, u, sizeof u);
	else {
		if (!text) n = strcspn(s, "\n");
		place(p, p->id, "", u, sizeof u);
		if (!az) r = pair(b, text ? "body" : "title", s, n) || str_addz(b, "}");
		else r = at_rev(b, W.rev) || op(b, "fields", TEXT[text].field, s) || (text && op(b, "multilineFieldsFormat", TEXT[text].field, "Markdown"))
			|| str_addz(b, "]");
	}
	if (r) core_msg(e, "Not sent, the text is kept: git: out of memory");
	else change(e, p, &W.s, again ? unchanged : done, again ? NULL : W.k == 'i' ? "PATCH" : "POST", again ? NULL : b->s, u);
}

static void compose(Editor *e, Page *p, int k, long long id, int text)
{
	static const char *const name[] = { "title", "text", "steps", "criteria" };
	int n;
	const Doc *d = item_of(p, id, &n);
	if (!d) { core_msg(e, "The item was not read"); return; }
	if (p->send.pid >= 0) { core_msg(e, "Still sending"); return; }   /* perhaps this text */
	if (k == 'i' && raw(d, p->site.az ? az_field(d, 0, TEXT[text].field) : doc_at(d, n, text ? "body" : "title"), &W.s.was)) return;
	if (k == 'i' && p->site.az && text && *W.s.was.s && !az_md(p, d, text)) {
		core_msg(e, "This text is HTML, which an edit here could damage: SPC g B opens it in the browser");
		return;
	}
	char draft[64];
	snprintf(draft, sizeof draft, "%s-%lld", k == 'c' ? "comment" : k == 't' ? "task" : name[text], id);
	if (page_write(e, p, draft, k == 'i' ? W.s.was.s : "", written)) return;
	W.k = k; W.id = id; W.s.text = text;
	W.rev = json_int(d->s.s, d->t, doc_at(d, n, "rev"));
	snprintf(W.s.draft, sizeof W.s.draft, "%s", draft);
}

/* the item that a change on section i is for: the page's own, or the task
   the line is; -1: something else's line */
static long long target(const Page *p, const View *v, int i)
{
	while (i >= 0 && v->sec[i].type != T_ITEM) i = v->sec[i].parent;
	if (i < 0 || !v->sec[i].parent) return p->id;
	const char *s = sec_value(v, i);
	return *s == 'w' ? last_number(s) : -1;
}

/* the text section i is of, an index of TEXT; the page's second line stands
   for the description, which has no line of its own while it is empty; -1 none */
static int text_at(const View *v, int i)
{
	while (i > 0 && v->sec[i].parent > 0) i = v->sec[i].parent;
	const char *s = i > 0 ? sec_value(v, i) : "";
	if (i > 0 && v->sec[i].type == T_ITEM) return i > 1;
	for (int k = 1; k < NTEXT; k++) if (!strcmp(s, TEXT[k].name)) return k;
	return -1;
}

static int key(Editor *e, Page *p, View *v, int i, int k)
{
	const char *s = of(v, i);
	int scr = k == KEY_ENTER ? opens(p, s) : -1, text = text_at(v, i);
	long long id = target(p, v, i);
	if (scr >= 0) return !page_open(e, p->repo, scr, last_number(s), 0);
	if ((k == 's' || k == 'a') && id >= 0) pick(e, p, id, k);
	else if (k == 'c' && id >= 0) compose(e, p, k, id, 0);
	else if (k == 't') compose(e, p, k, p->id, 0);
	else if (k == 'i' && text >= 0) compose(e, p, k, p->id, text);
	else return 0;
	return 1;
}

static void unsent(Page *p)
{
	Sent *s = p->data;
	if (s) str_free(&s->was), str_free(&s->body);
	free(s);
}

static const char *hint(Page *p, const View *v, int i)
{
	const char *s = of(v, i);
	int open = opens(p, s) >= 0;
	if (s && !*s) return "Of another repository, which opens nowhere";
	if (target(p, v, i) < 0) return open ? "Enter open   SPC g B browser" : "Enter open in the browser";
	return open ? "Enter open   s state   a assign   c comment" : "s state   a assign   c comment   t task   i edit   q close";
}

const Screen story_screen = { "story", ask, view, NULL, url, key, hint, unsent };
