/* Integrated magit (DESIGN.md "Git (magit)").  magit 4402e97 with
   evil-collection's keys is the reference; the functions copied are named
   in the comments.  The timing is Git.tla's "ok": one git at a time, a
   write runs only if the repository is still the one the buffer shows
   (else it is dropped with a message), and a finished write or a change
   seen in .git or the work tree (os.c, win.c) marks the buffer dirty, read
   again when nothing runs.  A refresh runs at most 5 git processes: status
   first (its ahead/behind picks the log's range), then log, diff, diff
   --cached and, only when tags exist, describe; the stash list is read
   from .git/logs/refs/stash.  Reads pass --no-optional-locks, so they never
   take index.lock. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "core.h"
#include "git.h"
#include "loop.h"
#include "sec.h"
#include "gitint.h"

/* magit-git-global-arguments; and a submodule shows when its commit
   changed, not for edits inside it: git would read every file of each
   (ClickHouse's 121: SPC g g took 17 s, measured) */
static const char *const GLOBAL[] = { "--no-pager", "--literal-pathspecs", "-c", "core.preloadIndex=true",
	"-c", "log.showSignature=false", "-c", "color.ui=false", "-c", "color.diff=false",
	"-c", "diff.noPrefix=false", "-c", "diff.ignoreSubmodules=dirty", NULL };
#define LOGFMT "--format=%m%x1f%h%x1f%D%x1f%s%x1f%p"
/* with-editor's sleeping editor: git runs it with the message file; it
   names the file and waits for a line: "y" finishes, anything else cancels */
#define EDITOR "f() { printf '\\nHOMEROS-EDIT %s\\n' \"$1\"; read -r r; test \"$r\" = y; }; f"

Repo *git_repos;
static Editor *ed;

/* --- small helpers ---------------------------------------------------- */


static void msg(const char *fmt, const char *a)
{
	if (ed) { core_msg(ed, fmt, a); core_changed = 1; }
}

void cmd_add(Cmd *c, const char *a)
{
	if (c->argc < CMD_MAX - 1 && !str_add(&c->args, a, strlen(a) + 1)) c->argc++;
}

void cmd_git(Cmd *c, int read)
{
	*c = (Cmd){ 0 };
	cmd_add(c, git_exe());
	if (read) cmd_add(c, "--no-optional-locks");
	for (int i = 0; GLOBAL[i]; i++) cmd_add(c, GLOBAL[i]);
}

/* git commit's command: its stdin stays open for the sleeping editor's
   answer (GIT_EDITOR, set in git_repo) */
void cmd_editor(Cmd *c)
{
	cmd_git(c, 0);
	c->keepin = 1;
}

/* git diff's command for unstaged, staged or (-1) work tree changes: git
   diff against the work tree takes index.lock, --no-optional-locks or
   not, and writes the index whenever a file's stat is out of date and its
   content is not (builtin/diff.c refresh_index_quietly; measured, git 2.43
   and MinGit 2.47); the plumbing commands with the same output never do */
void git_diff(Cmd *c, int dt)
{
	if (dt == T_STAGED) { cmd_add(c, "diff"); cmd_add(c, "--cached"); }
	else if (dt < 0) { cmd_add(c, "diff-index"); cmd_add(c, "-M"); cmd_add(c, "HEAD"); }
	else cmd_add(c, "diff-files");
	cmd_add(c, "-p");
	cmd_add(c, "--ignore-submodules=dirty");   /* the plumbing reads no diff.ignoreSubmodules */
}

void cmd_free(Cmd *c) { str_free(&c->args); str_free(&c->in); c->argc = 0; }

/* --- processes --------------------------------------------------------- */

static void done(Repo *r, int slot);

/* by address among the live ones: after git_free a killed child's end
   still arrives, with its context freed */
int git_live(const void *ctx)
{
	for (Repo *r = git_repos; r; r = r->next) {
		if ((const char *)ctx >= (const char *)r->run && (const char *)ctx < (const char *)(r->run + NSLOT)) return 1;
		for (Aux *a = r->aux; a; a = a->next) if (ctx == a) return 1;
	}
	return 0;
}

static void on_proc(void *ctx, int stream, const char *b, size_t n)
{
	if (!git_live(ctx)) return;
	Run *u = ctx;
	Repo *r = u->r;
	if (stream == 1 && n) {
		str_add(&r->out[u->slot], b, n);
		if (u->slot == SLOT_WRITE && r->editing == 1) git_editor_seen(r);
	} else if (stream == 2 && n) str_add(&r->err, b, n);
	else if (stream == 0) { r->rc[u->slot] = (int)n; r->pid[u->slot] = -1; done(r, u->slot); }
}

int git_spawn(Repo *r, int slot, Cmd *c)
{
	char *argv[CMD_MAX];
	char *p = c->args.s;
	for (int i = 0; i < c->argc; i++, p += strlen(p) + 1) argv[i] = p;
	argv[c->argc] = NULL;
	r->out[slot].n = 0;
	r->run[slot] = (Run){ r, slot };
	int id = proc_spawn(argv, r->top, on_proc, &r->run[slot]);
	if (id < 0) { r->failed = 1; return -1; }
	r->pid[slot] = id;
	r->nproc++;
	r->left++;
	if (c->in.n) proc_write(id, c->in.s, c->in.n);
	if (!c->keepin) proc_close(id);
	return 0;
}

/* --- Git.tla's Outside: which changes count (os.c and win.c watch) ------ */

static int ignored(Repo *r, const char *rel)
{
	/* r->ign holds status's "! path" entries, sorted as git lists them */
	size_t a = 0, z = r->nign;
	while (a < z) {
		size_t m = a + (z - a) / 2;
		int c = strcmp(r->ignp.s + r->ign[m], rel);
		if (!c) return 1;
		if (c < 0) a = m + 1; else z = m;
	}
	return 0;
}

/* A change at path counts unless it is the work tree's .git itself or in
   another .git under it (a nested repository's) or under a path status
   listed as ignored (a directory as "dir/"); one in the common directory
   always counts.  Linux never watches those directories at all; Windows
   watches the whole tree, so the directories above the path are asked too. */
int git_counts(Repo *r, const char *path)
{
	size_t tl = strlen(r->top), cl = strlen(r->common);
	if (!strncmp(path, r->top, tl) && !strcmp(path + tl, "/.git")) return 0;
	if (!strncmp(path, r->common, cl) && (!path[cl] || path[cl] == '/')) {
		/* all but the index and the objects may change what log and describe say */
		size_t gl = strlen(r->gitdir);
		if (strncmp(path + cl, "/objects", 8)
		    && (strncmp(path, r->gitdir, gl) || (strcmp(path + gl, "/index") && strcmp(path + gl, "/index.lock")))) r->refs = 1;
		return 1;
	}
	const char *rel = path + tl + 1;
	char d[PATH_MAX];
	size_t n = strlen(rel), s = 0;
	if (n + 2 > sizeof d) return 1;
	if (ignored(r, rel)) return 0;
	for (size_t i = 0; i <= n; i++) {
		if (i < n && rel[i] != '/') continue;
		if (i - s == 4 && !memcmp(rel + s, ".git", 4)) return 0;
		memcpy(d, rel, i);
		d[i] = '/'; d[i + 1] = 0;
		if (ignored(r, d)) return 0;
		s = i + 1;
	}
	return 1;
}

/* --- refresh ----------------------------------------------------------- */

static int has_tags(Repo *r)
{
	char p[PATH_MAX];
	snprintf(p, sizeof p, "%s/refs/tags", r->common);
	DIR *d = opendir(p);
	if (d) {
		struct dirent *de;
		int any = 0;
		while (!any && (de = readdir(d))) any = de->d_name[0] != '.';
		closedir(d);
		if (any) return 1;
	}
	snprintf(p, sizeof p, "%s/packed-refs", r->common);
	FILE *f = fopen(p, "r");
	if (!f) return 0;
	char line[1024];
	int any = 0;
	while (!any && fgets(line, sizeof line, f)) any = strstr(line, " refs/tags/") != NULL;
	fclose(f);
	return any;
}

/* magit-insert-unstaged-changes, magit-insert-staged-changes; the unstaged
   as diff-files, which never writes the index (git_diff) */
static void start_diffs(Repo *r)
{
	Cmd c;
	for (int k = 0; k < 2; k++) {
		cmd_git(&c, 1);
		git_diff(&c, k ? T_STAGED : T_UNSTAGED);
		cmd_add(&c, "--ita-visible-in-index"); cmd_add(&c, "--no-ext-diff");
		cmd_add(&c, "--no-prefix"); cmd_add(&c, "--");
		git_spawn(r, k ? SLOT_CACHED : SLOT_DIFF, &c);
		cmd_free(&c);
	}
}

static void start_refresh(Repo *r)
{
	Cmd c;
	git_drain(r);
	r->dirty = 0;
	r->pend = r->ver;
	r->busy = BUSY_REFRESH;
	r->left = 0;
	r->nproc = 0;
	r->failed = 0;
	cmd_git(&c, 1);
	cmd_add(&c, "status");
	cmd_add(&c, "--porcelain=v2");
	cmd_add(&c, "-z");
	cmd_add(&c, "--branch");
	cmd_add(&c, "--untracked-files=normal");
	cmd_add(&c, "--ignored=matching");   /* traditional also reads every directory in an ignored one */
	if (git_spawn(r, SLOT_STATUS, &c)) { r->busy = 0; msg("git: cannot run git", NULL); }
	else if (r->watched) start_diffs(r);   /* else a change before the watch would be missed: done() */
	cmd_free(&c);
}

/* The log's range from status's ahead/behind (magit-insert-unpushed-to-
   upstream-or-recent, magit-insert-unpulled-from-upstream): one log covers
   the recent, unmerged and unpulled commits and the two headers' subjects.
   Read again only when something but the index moved in .git (git_counts),
   or when status's first hl bytes, its branch lines, or a merge say so
   where the watch is late or hears nothing (a network folder): after s and
   u it would only make the screen wait (GitLog.tla). */
static void start_reads(Repo *r, size_t hl)
{
	Branch *b = &r->br;
	Cmd c;
	char p[PATH_MAX + 16];
	snprintf(p, sizeof p, "%s/MERGE_HEAD", r->gitdir);
	FILE *f = fopen(p, "r");
	r->merging[0] = 0;
	if (f) { if (!fgets(r->merging, sizeof r->merging, f)) r->merging[0] = 0; fclose(f); }
	r->merging[strcspn(r->merging, "\n")] = 0;
	uint32_t said = str_hash(str_hash(STR_HASH0, r->out[SLOT_STATUS].s, hl), r->merging, strlen(r->merging));
	if (said == r->said && !r->refs && !r->blind) return;
	r->said = said;
	r->refs = 0;
	r->out[SLOT_LOG].n = r->out[SLOT_DESCRIBE].n = 0;
	r->logmode = LOG_NONE;
	if (b->oid && strcmp(b->oid, "(initial)")) {
		cmd_git(&c, 1);
		cmd_add(&c, "log");
		cmd_add(&c, LOGFMT);
		cmd_add(&c, "--decorate=full");
		if (!b->upstream || !b->ab || (!b->ahead && !b->behind)) {
			cmd_add(&c, "-n10"); cmd_add(&c, "HEAD");
			r->logmode = LOG_RECENT;
		} else if (b->ahead) {
			cmd_add(&c, "--left-right"); cmd_add(&c, "--boundary"); cmd_add(&c, "HEAD...@{upstream}");
			r->logmode = LOG_LR;
		} else {
			/* behind only: what @{upstream} adds, and HEAD's last ten (every
			   commit newer than HEAD~10 is outside ^HEAD~10 when commit dates
			   only grow along parents; hypothesis for skewed clocks) */
			cmd_add(&c, "--ignore-missing"); cmd_add(&c, "@{upstream}"); cmd_add(&c, "^HEAD~10");
			r->logmode = LOG_BEHIND;
		}
		cmd_add(&c, "--");
		git_spawn(r, SLOT_LOG, &c);
		cmd_free(&c);
	}
	r->rc[SLOT_DESCRIBE] = 1;
	if (r->merging[0]) {
		/* magit-insert-merge-log, in describe's place: a refresh stays at
		   5 processes, and the Tag header waits for the merge's end */
		char range[64];
		snprintf(range, sizeof range, "HEAD..%s", r->merging);
		cmd_git(&c, 1);
		cmd_add(&c, "log"); cmd_add(&c, LOGFMT); cmd_add(&c, "--decorate=full"); cmd_add(&c, range); cmd_add(&c, "--");
		git_spawn(r, SLOT_DESCRIBE, &c);
		cmd_free(&c);
	} else if (has_tags(r) && b->oid && strcmp(b->oid, "(initial)")) {
		/* magit-get-current-tag */
		cmd_git(&c, 1);
		cmd_add(&c, "describe"); cmd_add(&c, "--long"); cmd_add(&c, "--tags");
		git_spawn(r, SLOT_DESCRIBE, &c);
		cmd_free(&c);
	}
}

static void done(Repo *r, int slot)
{
	r->left--;
	if (slot == SLOT_WRITE) { git_write_step_done(r); return; }
	if (slot == SLOT_STATUS && (r->rc[slot] || parse_status(r->out[slot].s, r->out[slot].n, &r->br))) r->failed = 2;
	else if (slot == SLOT_STATUS) {
		/* the ignored entries, for the watches */
		r->ignp.n = 0; r->nign = 0;
		const char *s = r->out[SLOT_STATUS].s;
		size_t hl = 0;
		for (size_t i = 0, n = r->out[SLOT_STATUS].n; i < n; ) {
			const char *p = s + i;
			size_t len = strlen(p);
			i += len + 1;
			if (*p == '#') hl = i;
			if (len > 2 && p[0] == '!' && p[1] == ' ') {
				size_t *q = realloc(r->ign, (r->nign + 1) * sizeof *q);
				if (!q) break;
				r->ign = q;
				r->ign[r->nign++] = r->ignp.n;
				str_add(&r->ignp, p + 2, len - 2 + 1);
			}
		}
		if (!r->watched) { r->watched = 1; git_watch(r); }
		if (r->nproc == 1) start_diffs(r);
		start_reads(r, hl);
	}
	if (r->left) return;
	if (r->failed) {
		/* a missing read would show a clean tree */
		r->refs = 1;
		r->busy = 0;
		msg(r->failed == 2 ? "git: status failed" : "git: cannot run git", NULL);
		return;
	}
	git_build_status(r);
	r->shown = r->pend;
	r->busy = 0;
	r->own = r->qn > 0;
	git_show(r, &r->st);
	core_changed = 1;   /* the gutter signs and the status line's branch are new, in any buffer of r */
	git_schedule(r);
}

/* a watch saw something: a refresh if it counts */
void git_changed(void *ctx, int fd)
{
	(void)fd;
	Repo *r = ctx;
	unsigned long v = r->ver;
	git_drain(r);
	if (r->ver != v) git_schedule(r);
}

/* Git.tla: a write first, else a refresh when dirty; never two at once */
void git_schedule(Repo *r)
{
	if (r->busy) return;
	if (r->qn) git_start_write(r);
	else if (r->dirty) start_refresh(r);
}

/* --- repositories ---------------------------------------------------------- */

/* The work tree holding dir: the nearest parent with .git (a directory, or
   a file "gitdir: ..." for a linked work tree) */
static int find_top(const char *dir, char **top, char **gitdir)
{
	char p[PATH_MAX], g[3 * PATH_MAX];
	if (git_real(dir, p)) return -1;
	for (;;) {
		struct stat st;
		snprintf(g, sizeof g, "%s/.git", p);
		if (!stat(g, &st)) {
			if (S_ISREG(st.st_mode)) {
				FILE *f = fopen(g, "r");
				char line[PATH_MAX + 16] = "";
				if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
				line[strcspn(line, "\n")] = 0;
				if (strncmp(line, "gitdir: ", 8)) return -1;
				char rp[PATH_MAX];
				if (git_abs(line + 8)) snprintf(g, sizeof g, "%s", line + 8);
				else snprintf(g, sizeof g, "%s/%s", p, line + 8);
				if (git_real(g, rp)) return -1;
				snprintf(g, sizeof g, "%s", rp);
			}
			*top = strdup(p);
			*gitdir = strdup(g);
			return *top && *gitdir ? 0 : -1;
		}
		char *s = strrchr(p, '/');
		if (!s || s == p) return -1;
		*s = 0;
	}
}

Repo *git_repo(const char *dir)
{
	char *top, *gitdir;
	if (find_top(dir, &top, &gitdir)) return NULL;
	for (Repo *r = git_repos; r; r = r->next)
		if (!strcmp(r->top, top)) { free(top); free(gitdir); return r; }
	Repo *r = calloc(1, sizeof *r);
	if (!r) { free(top); free(gitdir); return NULL; }
	r->top = top;
	r->gitdir = gitdir;
	/* gitrepository-layout: "commondir" names the shared directory */
	char p[PATH_MAX + 16], line[PATH_MAX], g[2 * PATH_MAX + 2], rp[PATH_MAX];
	snprintf(p, sizeof p, "%s/commondir", gitdir);
	FILE *f = fopen(p, "r");
	line[0] = 0;
	if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
	line[strcspn(line, "\n")] = 0;
	if (git_abs(line)) snprintf(g, sizeof g, "%s", line);
	else snprintf(g, sizeof g, "%s/%s", gitdir, line);
	r->common = strdup(line[0] && !git_real(g, rp) ? rp : gitdir);
	if (!r->common) { free(r); free(top); free(gitdir); return NULL; }
	r->st.cache = &r->cache;
	/* with-editor's sleeping editor for every git we run: without a
	   command of its own (env) that Windows lacks.  git runs it with its
	   shell; a git with no message file to edit never calls it. */
	putenv((char *)"GIT_EDITOR=" EDITOR);
	r->dirty = r->refs = r->blind = 1;
	for (int s = 0; s < NSLOT; s++) r->pid[s] = -1;
	r->next = git_repos;
	git_repos = r;
	return r;
}

static void repo_free(Repo *r)
{
	for (int s = 0; s < NSLOT; s++) str_free(&r->out[s]);
	str_free(&r->err);
	str_free(&r->ignp);
	free(r->ign);
	git_unwatch(r);
	for (int i = 0; i < r->qn; i++) git_write_free(&r->q[(r->qh + i) % QMAX]);
	git_write_free(&r->w);
	view_free(&r->st);
	view_free(&r->old);
	view_free(&r->src);
	str_free(&r->cache.s);
	str_free(&r->login);
	branch_free(&r->br);
	for (Aux *a = r->aux, *n; a; a = n) { n = a->next; git_aux_free(a); }
	free(r->editmsg);
	free(r->top); free(r->gitdir); free(r->common);
	free(r);
}

void git_free(void)
{
	for (Repo *r = git_repos, *n; r; r = n) {
		n = r->next;
		for (int s = 0; s < NSLOT; s++) if (r->pid[s] >= 0) proc_kill(r->pid[s]);
		repo_free(r);
	}
	git_repos = NULL;
	git_keys_free();
	ed = NULL;
}

void git_editor(Editor *e) { ed = e; }
Editor *git_ed(void) { return ed; }

int git_abs(const char *p) { return p[0] == '/' || (p[0] && p[1] == ':' && p[2] == '/'); }
