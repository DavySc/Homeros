/* A build of GitHub Actions or Azure Pipelines, and the log of one of its
   steps (forge.h; design document "GitHub and Azure DevOps in Homeros",
   step 5).  The build opens on its cause: the commits since the last build
   that passed (the local git's), then each error with its line of code as
   the built commit has it, then the steps and when each ran.  Errors are
   the failed tests Azure DevOps keeps, else what the failed steps' logs
   name with a file of this repository: a site's own list of them says no
   more than "exit code 2". */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "file.h"
#include "gitint.h"
#include "grid.h"
#include "lsp.h"
#include "tools.h"
#include "forge.h"

#define GH "https://api.github.com/repos/%s/%s/actions/"
#define AZ "https://dev.azure.com/%s/%s/_apis/"

enum { Q_RUN = 1, Q_JOBS, Q_GOOD, Q_LOG, Q_TESTS, Q_RESULTS, Q_COMMITS, Q_CODE };
enum { MAXLOG = 8, MAXERR = 40, MAXCOMMIT = 8 };

static const char *what(int kind)
{
	static const char *const n[] = { "", "The build", "The steps", "The last build that passed", "The log", "The tests", "The failed tests",
	                                 "The commits", "The code" };
	return n[kind];
}

/* Strings are offsets in Build.s; 0 is "" */
typedef struct { size_t name, msg, path, code[2]; long line, col; long long log; size_t at; } Err;   /* at: its line in the log, + 1 */
typedef struct { size_t id, up, name; char type; int mark, k; long from, to; long long log; } Step;  /* type: J a job, T a step in one, S a stage */
typedef struct {
	Str s;
	Err *e; int ne, more, tests, cut;   /* cut: more tests failed than were asked for */
	Step *st; int nst;
	Rich r;                    /* the right end of a line */
	int mark, looked, stage;
	long from, to, good_at;
	char sha[65], good[65], on[256], name[128];
} Build;

static size_t keep(Page *p, const char *s, size_t n)
{
	Build *b = p->data;
	size_t at = b->s.n;
	if (str_add(&b->s, s, n) || str_add(&b->s, "", 1)) { p->r.bad = 1; b->s.n = at; return 0; }
	return at;
}

static size_t keepz(Page *p, const char *s) { return *s ? keep(p, s, strlen(s)) : 0; }

/* a commit's name goes into a git command and a URL: hex digits or nothing */
static void hex(char *o, const char *s) { if (strlen(s) < 65 && s[strspn(s, "0123456789abcdef")] == 0) strcpy(o, s); }

/* both sites' words: GitHub's status and conclusion, Azure DevOps' status
   (a step's state) and result */
static int state(Page *p, const Doc *d, int o, const char *status, const char *result)
{
	const char *r = page_str(p, d, doc_at(d, o, result));
	if (!*r) return strncmp(page_str(p, d, doc_at(d, o, status)), "in", 2) ? M_WAIT : M_RUN;   /* in_progress, inProgress */
	return !strncmp(r, "succe", 5) || !strcmp(r, "neutral") ? M_OK : !strcmp(r, "skipped") ? M_NONE : M_BAD;
}

static int failed(const Build *b) { return b->mark == M_BAD; }

/* --- what the logs say --------------------------------------------------------- */

/* The line at s of a text that ends at z, into o without what each line of
   a log has in front (its time; the first a byte order mark), its colours
   and its tabs; where the next one starts */
static const char *line(Page *p, const char *s, const char *z, Str *o)
{
	const char *e = memchr(s, '\n', (size_t)(z - s));
	size_t n = (size_t)((e ? e : z) - s);
	o->n = 0;
	if (n > 2 && !memcmp(s, "\xef\xbb\xbf", 3)) s += 3, n -= 3;
	if (n > 27 && s[4] == '-' && s[10] == 'T' && s[27] == 'Z') { size_t k = 28 + (n > 28 && s[28] == ' '); s += k; n -= k; }
	int bad = str_add(o, "", 0);
	for (size_t i = 0; i < n && !bad; i++) {
		if (s[i] == 0x1b && i + 1 < n && s[i + 1] == '[') for (i += 2; i < n && (s[i] < '@' || s[i] > '~'); i++) {}
		else if (s[i] == '\t') do bad = str_add(o, " ", 1); while (!bad && o->n % 8);
		else if ((unsigned char)s[i] >= ' ') bad = str_add(o, s + i, 1);
	}
	if (bad) p->r.bad = 1;
	return e ? e + 1 : z;
}

/* path as the build machine has it (/__w/1/s/src/a.c, D:\a\1\s\src\a.c, or
   relative to a directory of its own) as this repository's: the longest end
   of it that is a file here */
static size_t locate(Page *p, const char *s, size_t n)
{
	char f[PATH_MAX], full[PATH_MAX];
	struct stat st;
	if (n >= sizeof f) return 0;
	memcpy(f, s, n);
	f[n] = 0;
	for (char *q = f; (q = strchr(q, '\\')); ) *q = '/';
	for (const char *q = f; q; q = (q = strchr(q, '/')) ? q + 1 : NULL) {
		if (!*q || *q == '/' || strstr(q, "..")) continue;
		int k = snprintf(full, sizeof full, "%s/%s", p->repo ? p->repo->top : ".", q);
		if (k < (int)sizeof full && !stat(full, &st) && S_ISREG(st.st_mode)) return keepz(p, q);
	}
	return 0;
}

static Err *err_new(Page *p)
{
	Build *b = p->data;
	if (b->ne == MAXERR) { b->more++; return NULL; }
	Err *e = realloc(b->e, (size_t)(b->ne + 1) * sizeof *e);
	if (!e) { p->r.bad = 1; return NULL; }
	b->e = e;
	return memset(&e[b->ne++], 0, sizeof *e);
}

static int has(const char *s, const char *w) { for (; *s; s++) if (!strncasecmp(s, w, strlen(w))) return 1; return 0; }

/* the first place in s, NUL-ended, that is a file here */
static int place(Page *p, const char *s, Place *at, size_t *path)
{
	size_t n = strlen(s);              /* once: a line can be megabytes */
	for (size_t i = 0; tools_place(s, n, &i, at); )
		if ((*path = locate(p, s + at->a, at->z - at->a))) return 1;
	return 0;
}

#define ERROR "##[error]"

/* The errors of a log: a line that names a file of this repository and says
   that something is wrong with it.  How compilers and tests write it
   differs, so it is these words. */
static void scan(Page *p, const Doc *d)
{
	Build *b = p->data;
	Str l = { 0 };
	size_t row = 0;
	for (const char *s = d->s.s, *z = s + d->s.n; s < z; ) {
		s = line(p, s, z, &l);
		row++;
		if (!l.n) continue;
		int own = !strncmp(l.s, ERROR, 9);
		const char *t = l.s + 9 * own;
		if (!own && !has(t, "error") && !has(t, "fail") && !has(t, "assert") && !has(t, "panic")) continue;
		Place at;
		size_t path, n0 = b->s.n;
		if (!place(p, t, &at, &path)) continue;
		const char *m = t + at.msg;
		int i = 0;
		if (!*m) m = t;                    /* "error in a.c:3" */
		/* the words may be the path's (tests/fail.c) */
		if (!strncasecmp(m, "warning", 7) || !strncmp(m, "note", 4)
		    || (!own && m != t && !has(m, "error") && !has(m, "fail") && !has(m, "assert") && !has(m, "panic"))) { b->s.n = n0; continue; }
		while (i < b->ne && !(b->e[i].line == at.line && !strcmp(b->s.s + b->e[i].path, b->s.s + path) && !strcmp(b->s.s + b->e[i].msg, m))) i++;
		Err *x = i < b->ne ? NULL : err_new(p);
		if (!x) { b->s.n = n0; continue; }
		*x = (Err){ .path = path, .msg = keepz(p, m), .line = at.line, .col = at.col, .log = d->id, .at = row };
	}
	str_free(&l);
}

/* What the runner itself calls an error, when no line names a file, and the
   three lines before it: "exit code 2" says little alone */
static void own_words(Page *p, const Doc *d)
{
	Str l = { 0 }, m = { 0 };
	const char *was[3] = { 0 }, *at;
	for (const char *s = d->s.s, *z = s + d->s.n; s < z; ) {
		s = line(p, at = s, z, &l);
		if (!l.n) continue;
		if (strncmp(l.s, ERROR, 9)) { was[0] = was[1]; was[1] = was[2]; was[2] = at; continue; }
		Err *x = err_new(p);
		if (!x) continue;
		*x = (Err){ .name = keepz(p, l.s + 9), .log = d->id };
		m.n = 0;
		for (int i = 0; i < 3; i++) {
			if (!was[i]) continue;
			line(p, was[i], z, &l);
			if (str_addf(&m, "%s%s", m.n ? "\n" : "", l.s)) p->r.bad = 1;
			was[i] = NULL;
		}
		x->msg = m.n ? keepz(p, m.s) : 0;
	}
	str_free(&l); str_free(&m);
}

static void tests(Page *p, const Doc *d)
{
	Build *b = p->data;
	int n;
	for (int k = 0; (n = json_at(d->t, doc_at(d, 0, "value"), k)) >= 0; k++) {
		b->tests++;
		b->cut |= k + 1 == MAXERR;
		Err *x = err_new(p);
		if (!x) continue;
		size_t name = keepz(p, page_str(p, d, doc_at(d, n, "testCaseTitle"))), path;
		const char *m = page_str(p, d, doc_at(d, n, "errorMessage"));
		*x = (Err){ .name = name, .msg = keep(p, m, strcspn(m, "\n")) };
		Place at;
		if (place(p, page_str(p, d, doc_at(d, n, "stackTrace")), &at, &path)) { x->path = path; x->line = at.line; x->col = at.col; }
	}
}

static void errors(Page *p)
{
	Build *b = p->data;
	for (int i = 0; i < p->ndoc; i++) if (p->doc[i].kind == Q_RESULTS && page_doc(p, Q_RESULTS, p->doc[i].id) == &p->doc[i]) tests(p, &p->doc[i]);
	for (int k = 0; k < 2 && !b->ne; k++)
		for (int i = 0; i < p->ndoc; i++) {
			const Doc *d = &p->doc[i];
			if (d->kind == Q_LOG && page_raw(p, Q_LOG, d->id) == d) k ? own_words(p, d) : scan(p, d);
		}
	/* a log is megabytes and has said it all */
	for (int i = 0; i < p->ndoc; i++) if (p->doc[i].kind == Q_LOG && p->doc[i].code == 200) str_free(&p->doc[i].s);
}

/* the errors' lines and the ones before, as the built commit has them: git
   cat-file --batch's answers, one for each error in a file */
static void code(Page *p, const Doc *d)
{
	Build *b = p->data;
	const char *s = d->s.s, *z = s + d->s.n, *l;
	Str t = { 0 };
	for (int i = 0; i < b->ne; i++) {
		if (!b->e[i].path) continue;
		if (!(l = memchr(s, '\n', (size_t)(z - s)))) break;
		long size = 0;
		char type[8];                      /* a file, or a directory there: "tree" */
		int is = sscanf(s, "%*s %7s %ld", type, &size) == 2 && size >= 0 && size < z - l;
		s = l + 1;
		if (!is) continue;                 /* "... missing" */
		const char *e = s + size;
		for (long n = 1; !strcmp(type, "blob") && s < e && n <= b->e[i].line; n++) {
			s = line(p, s, e, &t);
			if (n < b->e[i].line - 1) continue;
			b->e[i].code[n == b->e[i].line] = keep(p, t.s, t.n);
		}
		s = e + (e < z);
	}
	str_free(&t);
}

/* --- the steps --------------------------------------------------------------------- */

static Step *step(Page *p, char type, const char *id, const char *up, int mark, long from, long to, long long log)
{
	Build *b = p->data;
	if (!(b->nst & 63)) {
		Step *q = realloc(b->st, (size_t)(b->nst + 64) * sizeof *q);
		if (!q) { p->r.bad = 1; return NULL; }
		b->st = q;
	}
	Step *x = &b->st[b->nst];
	*x = (Step){ .type = type, .k = b->nst++, .mark = mark, .from = from, .to = to, .log = log };
	x->id = keepz(p, id);
	x->up = keepz(p, up);
	return x;
}

static int earlier(const void *a, const void *b)
{
	const Step *x = a, *y = b;
	long f = x->from ? x->from : LONG_MAX, g = y->from ? y->from : LONG_MAX;   /* those that wait, last */
	return f != g ? (f > g) - (f < g) : x->k - y->k;
}

static void gh_steps(Page *p, const Doc *d)
{
	int j, s;
	for (int k = 0; (j = json_at(d->t, doc_at(d, 0, "jobs"), k)) >= 0; k++) {
		long long log = page_id(p, d, doc_at(d, j, "id"));
		char id[24];
		snprintf(id, sizeof id, "%lld", log);
		for (int i = -1; (s = i < 0 ? j : json_at(d->t, doc_at(d, j, "steps"), i)) >= 0; i++) {
			int m = state(p, d, s, "status", "conclusion");
			long from = page_time(p, d, doc_at(d, s, "started_at")), to = page_time(p, d, doc_at(d, s, "completed_at"));
			Step *x = step(p, i < 0 ? 'J' : 'T', i < 0 ? id : "", i < 0 ? "" : id, m, m == M_WAIT ? 0 : from, to, log);
			if (x) x->name = keepz(p, page_str(p, d, doc_at(d, s, "name")));
		}
	}
}

/* The timeline: stages of phases of jobs of tasks, 1,451 in one build
   (measured on dotnet's), so walked, not looked up */
static void az_steps(Page *p, const Doc *d)
{
	Build *b = p->data;
	int a = doc_at(d, 0, "records");
	if (a < 0 || d->t[a].type != 'a') return;
	for (int r = a + 1; r < d->t[a].end; r = d->t[r].end) {
		const char *t = page_str(p, d, doc_at(d, r, "type"));
		char type = !strcmp(t, "Task") ? 'T' : !strcmp(t, "Job") ? 'J' : !strcmp(t, "Phase") ? 'P' : !strcmp(t, "Stage") ? 'S' : 0;
		if (!type) continue;
		/* page_str's text lasts until the next call, and C does not say
		   which argument of a call is made first */
		char id[64], up[64];
		snprintf(id, sizeof id, "%s", page_str(p, d, doc_at(d, r, "id")));
		snprintf(up, sizeof up, "%s", page_str(p, d, doc_at(d, r, "parentId")));
		long from = page_time(p, d, doc_at(d, r, "startTime")), to = page_time(p, d, doc_at(d, r, "finishTime"));
		Step *x = step(p, type, id, up, state(p, d, r, "state", "result"), from, to, page_id(p, d, doc_at(d, r, "log.id")));
		/* a stage by the name the request to run it again wants */
		if (x) x->name = keepz(p, page_str(p, d, doc_at(d, r, type == 'S' ? "identifier" : "name")));
	}
	/* a job with its stage's name, when the pipeline names its stages */
	for (int i = 0; i < b->nst; i++) {
		if (b->st[i].type != 'J') continue;
		size_t up = b->st[i].up;
		for (int hop = 0; hop < 2; hop++)
			for (int k = 0; k < b->nst; k++) {
				if (!up || strcmp(b->s.s + b->st[k].id, b->s.s + up)) continue;
				if (b->st[k].type == 'S' && b->st[k].name && strcmp(b->s.s + b->st[k].name, "__default")) {
					char n[256];
					snprintf(n, sizeof n, "%s: %s", b->s.s + b->st[k].name, b->s.s + b->st[i].name);
					b->st[i].name = keepz(p, n);
				}
				up = b->st[k].up;
				break;
			}
	}
}

/* --- the questions ------------------------------------------------------------------- */

static void ask_good(Page *p, const Doc *d)
{
	const Site *s = &p->site;
	Str on = { 0 }, at = { 0 };
	int r;
	if (s->az) {
		r = str_addurl(&on, page_str(p, d, doc_at(d, 0, "sourceBranch"))) || str_addurl(&at, page_str(p, d, doc_at(d, 0, "queueTime")));
		if (!r) page_ask(p, Q_GOOD, 0, NULL, AZ "build/builds?definitions=%lld&branchName=%s&resultFilter=succeeded&$top=1"
		                 "&queryOrder=queueTimeDescending&maxTime=%s&api-version=7.1", s->org, s->proj, page_id(p, d, doc_at(d, 0, "definition.id")), on.s, at.s);
	} else {
		r = str_addurl(&on, page_str(p, d, doc_at(d, 0, "head_branch"))) || str_addurl(&at, page_str(p, d, doc_at(d, 0, "created_at")));
		if (!r) page_ask(p, Q_GOOD, 0, NULL, GH "workflows/%lld/runs?branch=%s&status=success&per_page=1&created=%%3C%s",
		                 s->org, s->repo, page_id(p, d, doc_at(d, 0, "workflow_id")), on.s, at.s);
	}
	if (r) p->r.bad = 1;
	str_free(&on); str_free(&at);
}

static void read_build(Page *p, const Doc *d)
{
	Build *b = p->data;
	int az = p->site.az;
	b->mark = state(p, d, 0, "status", az ? "result" : "conclusion");
	b->from = page_time(p, d, doc_at(d, 0, az ? "startTime" : "run_started_at"));
	b->to = b->mark == M_RUN || b->mark == M_WAIT ? 0 : page_time(p, d, doc_at(d, 0, az ? "finishTime" : "updated_at"));
	hex(b->sha, page_str(p, d, doc_at(d, 0, az ? "sourceVersion" : "head_sha")));
	const char *on = page_str(p, d, doc_at(d, 0, az ? "sourceBranch" : "head_branch"));
	int n;
	if (sscanf(on, "refs/pull/%d/", &n) == 1) snprintf(b->on, sizeof b->on, "!%d", n);
	else snprintf(b->on, sizeof b->on, "%s", strncmp(on, "refs/heads/", 11) ? on : on + 11);
	snprintf(b->name, sizeof b->name, "%s", page_str(p, d, doc_at(d, 0, az ? "definition.name" : "name")));
}

static void ask_code(Page *p)
{
	Build *b = p->data;
	Str l = { 0 };
	for (int i = 0; i < b->ne && *b->sha; i++)
		if (b->e[i].path && str_addf(&l, "%s:%s\n", b->sha, b->s.s + b->e[i].path)) p->r.bad = 1;
	if (l.n) page_git(p, Q_CODE, 0, "printf %s \"$1\" | git cat-file --batch", l.s, NULL);
	str_free(&l);
}

static int asked(const Page *p) { int n = 0; for (int i = 0; i < NRUN; i++) n += p->run[i].n; return n; }

static int start(Page *p)
{
	Build *b = p->data;
	if (b) return 1;
	if (!(p->data = b = calloc(1, sizeof *b)) || str_add(&b->s, "", 1)) { p->r.bad = 1; return 0; }
	return 1;
}

static void ask(Page *p, int round)
{
	const Site *s = &p->site;
	const Doc *d = page_doc(p, Q_RUN, 0), *j = page_doc(p, Q_JOBS, 0);
	if (!start(p)) return;
	Build *b = p->data;
	int n;
	if (!round) {
		if (s->az) {
			page_ask(p, Q_RUN, 0, NULL, AZ "build/builds/%lld?api-version=7.1", s->org, s->proj, p->id);
			page_ask(p, Q_JOBS, 0, NULL, AZ "build/builds/%lld/timeline?api-version=7.1", s->org, s->proj, p->id);
		} else {
			page_ask(p, Q_RUN, 0, NULL, GH "runs/%lld", s->org, s->repo, p->id);
			page_ask(p, Q_JOBS, 0, NULL, GH "runs/%lld/jobs?per_page=100", s->org, s->repo, p->id);
		}
		return;
	}
	if (round == 1) {
		if (d) read_build(p, d);
		if (j) s->az ? az_steps(p, j) : gh_steps(p, j);
		if (b->nst) qsort(b->st, (size_t)b->nst, sizeof *b->st, earlier);
		if (!d || !failed(b)) return;
		ask_good(p, d);
		for (int i = 0, k = 0; i < b->nst && k < MAXLOG; i++) {
			const Step *x = &b->st[i];
			if (x->mark != M_BAD || x->log < 0 || x->type != (s->az ? 'T' : 'J')) continue;
			k++;
			if (s->az) page_text_ask(p, Q_LOG, x->log, AZ "build/builds/%lld/logs/%lld?api-version=7.1", s->org, s->proj, p->id, x->log);
			else page_text_ask(p, Q_LOG, x->log, GH "jobs/%lld/logs", s->org, s->repo, x->log);
		}
		if (s->az) page_ask(p, Q_TESTS, 0, NULL, AZ "test/runs?buildUri=vstfs:///Build/Build/%lld&includeRunDetails=true&api-version=7.1", s->org, s->proj, p->id);
		return;
	}
	if (!failed(b)) return;
	if (round == 2) {
		if ((d = page_doc(p, Q_GOOD, 0)) && (n = doc_at(d, 0, s->az ? "value.0" : "workflow_runs.0")) >= 0) {
			hex(b->good, page_str(p, d, doc_at(d, n, s->az ? "sourceVersion" : "head_sha")));
			b->good_at = page_time(p, d, doc_at(d, n, s->az ? "finishTime" : "updated_at"));
			/* a commit not fetched yet is no failure: the page says what to do */
			if (*b->good && *b->sha) page_git(p, Q_COMMITS, 0, "git log --no-merges --max-count=999 --format=%h%x1f%s%x1f%an%x1f%ct \"$1..$2\" 2>/dev/null || :", b->good, b->sha, NULL);
		}
		d = page_doc(p, Q_TESTS, 0);
		for (int k = 0; d && k < MAXLOG && (n = json_at(d->t, doc_at(d, 0, "value"), k)) >= 0; k++) {
			long long id = page_id(p, d, doc_at(d, n, "id"));
			page_ask(p, Q_RESULTS, id, NULL, AZ "test/Runs/%lld/results?outcomes=Failed&$top=%d&api-version=7.1", s->org, s->proj, id, MAXERR);
		}
	}
	if (asked(p) || b->looked == 2) return;
	if (b->looked++) { if ((d = page_raw(p, Q_CODE, 0))) code(p, d); b->looked = 2; return; }
	errors(p);
	ask_code(p);
}

/* --- the build ------------------------------------------------------------------------- */

/* the line made so far with b->r at its right end */
static void ended(Page *p, View *v, int w)
{
	Build *b = p->data;
	if (b->r.bad) p->r.bad = 1;
	else if (b->r.t.n) page_right(p, b->r.t.s, b->r.f.s, b->r.t.n, w);
	b->r.t.n = b->r.f.n = 0;
	page_line(p, v);
}

static int item(Page *p, View *v, int hide, char kind, const char *key)
{
	char k[80];
	int n = snprintf(k, sizeof k, "%c%s", kind, key);
	if (sec_open(v, T_ITEM, k, (size_t)n, hide) >= 0) return 1;
	p->r.bad = 1;
	return 0;
}

static int itemn(Page *p, View *v, int hide, char kind, long long key)
{
	char k[24];
	snprintf(k, sizeof k, "%lld", key);
	return item(p, v, hide, kind, k);
}

static int group(Page *p, View *v, const char *name)
{
	if (sec_open(v, T_GROUP, name, strlen(name), 0) >= 0) return 1;
	p->r.bad = 1;
	return 0;
}

static void head(Page *p, View *v, int w)
{
	Build *b = p->data;
	static const char *const say[] = { "Skipped", "Passed", "Running", "Waiting", "Failed" };
	char t[64];
	int n = b->tests ? b->tests : b->ne + b->more, located = b->ne && b->e[0].path;
	snprintf(t, sizeof t, "%s", say[b->mark]);
	if (b->tests || located) snprintf(t, sizeof t, "%d%s %s%s%s", n, b->cut ? "+" : "", b->tests ? "test" : "error", n > 1 ? "s" : "", b->tests ? " failed" : "");
	put_mark(&p->r, b->mark);
	putz(&p->r, FACE_MARKUP_HEADING, t);
	putz(&p->r, FACE_NONE, " on ");
	putz(&p->r, FACE_FUNCTION, b->on);
	putz(&b->r, FACE_COMMENT, b->name);
	if (b->from) { putz(&b->r, FACE_COMMENT, ", "); put_ago(p, &b->r, FACE_COMMENT, b->from); putz(&b->r, FACE_COMMENT, " ago"); }
	if (b->from && b->to) { putz(&b->r, FACE_COMMENT, ", took "); put_ago(p, &b->r, FACE_COMMENT, p->now - (b->to - b->from)); }
	ended(p, v, w);
	page_line(p, v);
}

static void broke(Page *p, View *v, int w)
{
	Build *b = p->data;
	const Doc *d = page_raw(p, Q_COMMITS, 0);
	const char *s = d ? d->s.s : "";
	int n = 0;
	for (const char *q = s; (q = strchr(q, '\n')); q++) n++;
	if (!group(p, v, "Broke with")) return;
	putz(&p->r, FACE_MARKUP_HEADING, "Broke with");
	if (n) { char c[16]; snprintf(c, sizeof c, "  %d", n); putz(&p->r, FACE_COMMENT, c); }
	if (b->good_at) { putz(&b->r, FACE_COMMENT, "last passed "); put_ago(p, &b->r, FACE_COMMENT, b->good_at); putz(&b->r, FACE_COMMENT, " ago"); }
	ended(p, v, w);
	if (!n) {
		putz(&p->r, FACE_COMMENT, !*b->good ? "  No earlier build of this branch passed" : !strcmp(b->good, b->sha) ? "  Nothing: the same commit passed before"
		     : "  Commits that are not here yet: git fetch, then g r");
		page_line(p, v);
	}
	for (int i = 0; i < n && i < MAXCOMMIT; i++, s += strcspn(s, "\n") + 1) {
		size_t h = strcspn(s, "\x1f\n"), t = strcspn(s + h, "\n") + h, a, c;
		char key[65];
		snprintf(key, sizeof key, "%.*s", (int)h, s);
		if (!item(p, v, 0, 'c', key)) return;
		putz(&p->r, FACE_NONE, "  ");
		put(&p->r, FACE_COMMENT, s, h);
		putz(&p->r, FACE_NONE, " ");
		/* git took every separator a name could hold out but the subject's */
		for (c = t; c > h && s[c - 1] != 0x1f; c--) {}
		for (a = c ? c - 1 : 0; a > h && s[a - 1] != 0x1f; a--) {}
		if (a > h + 1) put(&p->r, FACE_NONE, s + h + 1, a - h - 2);
		if (c > a) put(&b->r, FACE_COMMENT, s + a, c - a - 1);
		putz(&b->r, FACE_COMMENT, ", "); put_ago(p, &b->r, FACE_COMMENT, strtol(s + c, NULL, 10)); putz(&b->r, FACE_COMMENT, " ago");
		ended(p, v, w);
		sec_close(v);
	}
	if (n > MAXCOMMIT) {
		char c[64];
		snprintf(c, sizeof c, "  and %d more: d shows what they all changed", n - MAXCOMMIT);
		putz(&p->r, FACE_COMMENT, c);
		page_line(p, v);
	}
	page_line(p, v);
	sec_close(v);
}

/* "3  code" at the left; the error's own line has its message at the right */
static void code_line(Page *p, View *v, const Err *x, int k, size_t indent, int w)
{
	Build *b = p->data;
	char n[24];
	const char *s = b->s.s + x->code[k];
	snprintf(n, sizeof n, "    %5ld  ", x->line - 1 + k);
	putz(&p->r, k ? FACE_DIFF_MINUS : FACE_COMMENT, n);
	putz(&p->r, FACE_NONE, strlen(s) > indent ? s + indent : "");
	if (k && x->name) putz(&b->r, FACE_DIFF_MINUS, b->s.s + x->msg);
	ended(p, v, w);
}

static void errs(Page *p, View *v, int w)
{
	Build *b = p->data;
	const char *name = b->tests ? "Failed tests" : "Errors";
	if (!b->ne || !group(p, v, name)) return;
	page_heading(p, v, name, b->tests ? b->tests : b->ne + b->more);
	for (int i = 0; i < b->ne; i++) {
		const Err *x = &b->e[i];
		const char *c0 = b->s.s + x->code[0], *c1 = b->s.s + x->code[1];
		if (!itemn(p, v, 0, 'e', i)) return;
		putz(&p->r, FACE_NONE, "  ");
		put_mark(&p->r, M_BAD);
		putz(&p->r, FACE_NONE, b->s.s + (x->name ? x->name : x->msg));
		if (x->path) {
			char l[24];
			snprintf(l, sizeof l, ":%ld", x->line);
			putz(&b->r, FACE_FUNCTION, b->s.s + x->path);
			putz(&b->r, FACE_COMMENT, l);
		}
		ended(p, v, w);
		if (x->code[1]) {
			size_t in = strspn(c1, " ");
			if (*c0 && strspn(c0, " ") < in) in = strspn(c0, " ");
			if (x->code[0]) code_line(p, v, x, 0, in, w);
			code_line(p, v, x, 1, in, w);
		} else if (x->name && x->msg) {
			for (const char *m = b->s.s + x->msg; *m; m += strcspn(m, "\n"), m += *m == '\n') {
				putz(&p->r, FACE_NONE, "    ");
				m += strspn(m, " ");
				put(&p->r, x->log ? FACE_COMMENT : FACE_DIFF_MINUS, m, strcspn(m, "\n"));
				page_line(p, v);
			}
		}
		sec_close(v);
	}
	if (b->more || b->cut) { putz(&p->r, FACE_COMMENT, "  The others are in the browser: SPC g B"); page_line(p, v); }
	page_line(p, v);
	sec_close(v);
}

/* a step's name, a bar for when it ran in the build, and how long */
static void step_line(Page *p, View *v, const Step *x, int deep, int w)
{
	Build *b = p->data;
	static const int face[] = { FACE_COMMENT, FACE_DIFF_PLUS, FACE_MARKUP_HEADING_3, FACE_COMMENT, FACE_DIFF_MINUS };
	const char *s = b->s.s + x->name;
	int name = w / 2 - 4 - 2 * deep, bar = w - w / 2 - 12, c;
	long end = b->to ? b->to : p->now, all = end - b->from, to = x->to ? x->to : p->now;
	for (int i = 0; i <= deep; i++) putz(&p->r, FACE_NONE, "  ");
	put_mark(&p->r, x->mark);
	size_t k = sec_fit(s, strlen(s), (size_t)(name > 1 ? name : 1));
	while (k && grid_width(s, k) > name) k = sec_fit(s, k, sec_cols(s, k) - 1);
	put(&p->r, x->mark == M_NONE || x->mark == M_WAIT ? FACE_COMMENT : FACE_NONE, s, k);
	if (x->from && x->mark != M_NONE && to >= x->from) {
		char t[32];
		long d = to - x->from;
		if (bar > 0 && all > 0 && x->from >= b->from && x->from <= end) {
			int a = (int)((x->from - b->from) * bar / all), z = (int)((to < end ? to - b->from : all) * bar / all);
			if (a == bar) a--;
			for (c = grid_width(s, k); c < name + 2 + a; c++) putz(&p->r, FACE_NONE, " ");
			do putz(&p->r, face[x->mark], "\xe2\x94\x81"); while (++a < z);
		}
		if (d < 3600) snprintf(t, sizeof t, "%ld:%02ld", d / 60, d % 60);
		else snprintf(t, sizeof t, "%ld:%02ld:%02ld", d / 3600, d / 60 % 60, d % 60);
		putz(&b->r, FACE_COMMENT, t);
		ended(p, v, w);
	} else page_line(p, v);
}

static void steps(Page *p, View *v, int w)
{
	Build *b = p->data;
	int jobs = 0;
	for (int i = 0; i < b->nst; i++) jobs += b->st[i].type == 'J';
	if (!jobs || !group(p, v, "Steps")) return;
	page_heading(p, v, "Steps", -1);
	for (int i = 0; i < b->nst; i++) {
		const Step *j = &b->st[i];
		if (j->type != 'J') continue;
		/* one job is the build itself: its steps alone */
		if (jobs > 1) {
			if (!item(p, v, j->mark != M_BAD && j->mark != M_RUN, 's', b->s.s + j->id)) return;
			step_line(p, v, j, 0, w);
		}
		for (int k = 0; k < b->nst; k++) {
			const Step *x = &b->st[k];
			if (x->type != 'T' || strcmp(b->s.s + x->up, b->s.s + j->id)) continue;
			if (!itemn(p, v, 0, 't', x->k)) return;
			step_line(p, v, x, jobs > 1, w);
			sec_close(v);
		}
		if (jobs > 1) sec_close(v);
	}
	page_line(p, v);
	sec_close(v);
}

static void view(Page *p, View *v, int w)
{
	const Build *b = p->data;
	if (!b) return;
	w--;                               /* a folded job ends in "…" */
	if (page_doc(p, Q_RUN, 0)) {
		head(p, v, w);
		if (failed(b)) broke(p, v, w), errs(p, v, w);
		steps(p, v, w);
		p->every = b->mark == M_RUN || b->mark == M_WAIT ? 10 : 0;
	}
	page_failed(p, v, what);
}

/* --- keys ------------------------------------------------------------------------------------- */

/* what section i is, and of an error or a step which one */
static char at(const Page *p, const View *v, int i, const char **val, const Err **e, const Step **s)
{
	const Build *b = p->data;
	*e = NULL; *s = NULL; *val = "";
	for (; i >= 0 && v->sec[i].type != T_ITEM; i = v->sec[i].parent) {}
	if (i < 0 || !b) return 0;
	*val = sec_value(v, i) + 1;
	char k = (*val)[-1];
	int n = atoi(*val);
	if (k == 'e' && n < b->ne) *e = &b->e[n];
	for (int j = 0; (k == 's' || k == 't') && j < b->nst; j++)
		if (k == 't' ? b->st[j].k == n : b->st[j].type == 'J' && !strcmp(b->s.s + b->st[j].id, *val)) *s = &b->st[j];
	return k;
}

/* the file of error x, and the others for ]q and [q */
static void go(Editor *e, Page *p, const Err *x)
{
	const Build *b = p->data;
	LspLoc l[MAXERR];
	Str path = { 0 };
	size_t f[MAXERR];
	int n = 0, me = 0, r = 0;
	for (int i = 0; i < b->ne; i++) {
		const Err *y = &b->e[i];
		if (!y->path) continue;
		if (y == x) me = n;
		f[n] = path.n;
		r |= str_addf(&path, "%s/%s", p->repo->top, b->s.s + y->path) || str_add(&path, "", 1);
		l[n++] = (LspLoc){ .text = b->s.s + (y->msg ? y->msg : y->name), .line = (size_t)y->line - 1, .col = (size_t)y->col - 1 };
	}
	for (int i = 0; i < n && !r; i++) l[i].path = path.s + f[i];
	if (r) core_msg(e, "git: out of memory");
	else { tools_locs(e, l, n, 2); tools_qf(e, me + 1); }   /* after it the page can be gone */
	str_free(&path);
}

/* Azure DevOps runs the failed jobs of one stage again, so stage by stage */
static void rerun(Editor *e, Page *p, const Doc *d)
{
	Build *b = p->data;
	const Site *s = &p->site;
	if (d && (d->code < 200 || d->code > 299)) {
		const char *m = d->nt ? page_str(p, d, doc_at(d, 0, "message")) : "";
		core_msg(e, "Not run again: %s", *m ? m : page_no_login(d->code) ? "the site does not accept Git's login for this" : d->code ? "the site refused" : d->s.n ? d->s.s : "no answer");
		page_again(e, p);
		return;
	}
	if (!d) b->stage = 0;
	while (s->az && b->stage < b->nst && (b->st[b->stage].type != 'S' || b->st[b->stage].mark != M_BAD)) b->stage++;
	if (!s->az && !d) page_send(e, p, rerun, "POST", NULL, "{}", GH "runs/%lld/rerun-failed-jobs", s->org, s->repo, p->id);
	else if (s->az && b->stage < b->nst) {
		Str n = { 0 };
		if (!str_addurl(&n, b->s.s + b->st[b->stage++].name))
			page_send(e, p, rerun, "PATCH", NULL, "{\"state\":\"retry\",\"forceRetryAllJobs\":false}", AZ "build/builds/%lld/stages/%s?api-version=7.1",
			          s->org, s->proj, p->id, n.s);
		str_free(&n);
	} else if (!d) core_msg(e, "No stage of this build is known to have failed: SPC g B opens it in the browser");
	else { core_msg(e, "The failed jobs run again"); page_again(e, p); }
}

static void rerun_yes(Editor *e, Repo *r, const char *a)
{
	(void)r; (void)a;
	Page *p = page_here(e, &build_screen);
	if (p) rerun(e, p, NULL);
}

static int key(Editor *e, Page *p, View *v, int i, int k)
{
	const Build *b = p->data;
	const Err *x;
	const Step *s;
	const char *val;
	char on = at(p, v, i, &val, &x, &s);
	if (!b) return 0;
	if (k == 'd') {
		if (*b->good && *b->sha) page_diff(e, p->repo, b->good, b->sha);
		else core_msg(e, "No earlier build that passed to compare with");
		return 1;
	}
	if (k == 'r' && failed(b)) { page_confirm(e, p->repo, rerun_yes, "Run the failed jobs again?"); return 1; }
	if (k != KEY_ENTER) return 0;
	if (on == 'c') {
		char from[70];
		snprintf(from, sizeof from, "%s^", val);
		page_diff(e, p->repo, from, val);
		return 1;
	}
	if (x && x->path) { go(e, p, x); return 1; }
	long long log = x ? x->log : s ? s->log : -1;
	if (log <= 0) return 0;
	page_open(e, p->repo, S_LOG, p->id, log);
	return 1;
}

static const char *hint(Page *p, const View *v, int i)
{
	const Build *b = p->data;
	const Err *x;
	const Step *s;
	const char *val;
	char on = at(p, v, i, &val, &x, &s);
	int bad = b && failed(b);
	if (on == 'c') return "Enter its changes   d all changes   r run again   q back";
	if (x && x->path) return "Enter open the code   ]q next   d changes   r run again   q back";
	if (on) return bad ? "Enter its log   d changes   r run again   q back" : "Enter its log   SPC g B browser   q back";
	return bad ? "d changes   r run again   SPC g B browser   q back" : "Tab fold   SPC g B browser   q back";
}

static void url(Page *p, const View *v, int i, Str *o)
{
	const Err *x;
	const Step *s;
	const char *val;
	char on = at(p, v, i, &val, &x, &s);
	long long job = p->sub ? p->sub : x ? x->log : s ? s->log : 0;
	int r = on == 'c' ? str_addf(o, "%s/commit/%s", p->site.web, val)
		: p->site.az ? str_addf(o, "https://dev.azure.com/%s/%s/_build/results?buildId=%lld", p->site.org, p->site.proj, p->id)
		: str_addf(o, "%s/actions/runs/%lld", p->site.web, p->id) || (job > 0 && str_addf(o, "/job/%lld", job));
	if (r) p->r.bad = 1;
}

static void data_free(Page *p)
{
	Build *b = p->data;
	if (b) { str_free(&b->s); free(b->e); free(b->st); rich_free(&b->r); }
	free(b);
}

const Screen build_screen = { "build", ask, view, NULL, url, key, hint, data_free };

/* --- a log ----------------------------------------------------------------------------------------- */

static void log_ask(Page *p, int round)
{
	const Site *s = &p->site;
	const Doc *d = page_raw(p, Q_LOG, p->sub);
	if (!start(p)) return;
	if (round) { if (d) scan(p, d); }
	else if (s->az) page_text_ask(p, Q_LOG, p->sub, AZ "build/builds/%lld/logs/%lld?api-version=7.1", s->org, s->proj, p->id, p->sub);
	else page_text_ask(p, Q_LOG, p->sub, GH "jobs/%lld/logs", s->org, s->repo, p->sub);
}

/* the log as it is, without its times; what the runner groups folds, and
   each error found is an item, so the page opens on the first */
static void log_view(Page *p, View *v, int w)
{
	Build *b = p->data;
	const Doc *d = page_raw(p, Q_LOG, p->sub);
	Str l = { 0 };
	size_t row = 0;
	int in = 0, e = 0;
	(void)w;
	for (const char *s = d ? d->s.s : "", *z = d ? s + d->s.n : s; b && s < z; ) {
		s = line(p, s, z, &l);
		row++;
		const char *t = l.n ? l.s : "";
		int group_on = !strncmp(t, "##[group]", 9), end = !strncmp(t, "##[endgroup]", 12);
		if ((group_on || end) && in) { sec_close(v); in = 0; }
		if (end) continue;
		if (group_on && !(in = group(p, v, *(t += 9) ? t : "group"))) break;
		int err = e < b->ne && b->e[e].at == row;
		if (err && !itemn(p, v, 0, 'e', e++)) break;
		int face = group_on ? FACE_MARKUP_HEADING : err ? FACE_DIFF_MINUS : FACE_NONE;
		if (!strncmp(t, ERROR, 9)) { t += 9; face = FACE_DIFF_MINUS; }
		else if (!strncmp(t, "[command]", 9)) { t += 9; face = FACE_FUNCTION; }
		else if (!strncmp(t, "##[", 3) && strchr(t, ']')) { t = strchr(t, ']') + 1; face = FACE_COMMENT; }
		putz(&p->r, face, t);
		page_line(p, v);
		if (err) sec_close(v);
	}
	if (in) sec_close(v);
	str_free(&l);
	page_failed(p, v, what);
}

static int log_key(Editor *e, Page *p, View *v, int i, int k)
{
	const Err *x;
	const Step *s;
	const char *val;
	at(p, v, i, &val, &x, &s);
	if (k == KEY_ENTER && x) go(e, p, x);
	return k == KEY_ENTER;
}

static const char *log_hint(Page *p, const View *v, int i)
{
	const Err *x;
	const Step *s;
	const char *val;
	at(p, v, i, &val, &x, &s);
	return x ? "Enter open the code   ]q next   q back" : "/ search   Tab fold   SPC g B browser   q back";
}

const Screen log_screen = { "log", log_ask, log_view, NULL, url, log_key, log_hint, data_free };
