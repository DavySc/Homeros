/* The screens of forge.h on the loop: git credential fill for the login
   Git itself uses, one curl a round for the questions that can go together
   (its config, with the login, on its stdin: never on a command line or on
   disk), the buffers, and the second window that follows the cursor.
   Nothing is asked but when a screen is opened, g r is pressed, a screen
   sends a change or a page that changes by itself (every) is in a window.
   A page is read into a Page of its own; the one on screen stays until it is
   whole, so the list never empties and its items stay usable. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "core.h"
#include "file.h"
#include "git.h"
#include "kitten.h"
#include "loop.h"
#include "gitint.h"
#include "forge.h"

static char hint[256];             /* what page.c last wrote on the message line */
static void ask(Page *p);
static void on_run(void *ctx, int stream, const char *b, size_t n);

static int ticking;                /* the timer of pages with every runs */
static void tick(void *ctx);
int page_second = 1000;            /* the tests shorten it */
static void tick_start(const Page *p) { if (p->every && !ticking) ticking = !loop_timer(tick, NULL, p->every * page_second); }

/* the screen of page no, NULL: gone.  A process is told the number, not the
   address (as git_live): a killed curl's end comes after its page is gone,
   when the next page can stand at that address (design/specs/PageEnd.tla) */
static Aux *aux_of(uintptr_t no)
{
	for (Repo *r = git_repos; r; r = r->next)
		for (Aux *a = r->aux; a; a = a->next)
			if ((a->page && a->page->no == no) || (a->reading && a->reading->no == no)) return a;
	return NULL;
}

static int npage;                  /* the pages there are: git_moved's first test */

static Page *page_new(Repo *r, const Screen *s, const Site *site, long long id, long long sub)
{
	static uintptr_t no;
	Page *p = calloc(1, sizeof *p);
	unsigned salt[2];
	if (!p || git_random(salt)) { free(p); return NULL; }
	*p = (Page){ .no = ++no, .s = s, .site = *site, .id = id, .sub = sub, .repo = r, .now = (long)time(NULL), .send.pid = -1 };
	snprintf(p->mark, sizeof p->mark, "%08x%08x", salt[0], salt[1]);
	for (int i = 0; i < NRUN; i++) p->run[i].pid = -1;
	npage++;
	return p;
}

static void drop(Page **q)
{
	Page *p = *q;
	if (!p) return;
	*q = NULL;
	for (int i = 0; i < NRUN; i++) if (p->run[i].pid >= 0) proc_kill(p->run[i].pid);
	if (p->send.pid >= 0) proc_kill(p->send.pid);
	page_free(p);
	npage--;
}

void page_gone(Aux *a) { drop(&a->reading); drop(&a->page); }

/* --- windows --------------------------------------------------------------- */

static Aux *preview_of(const Aux *a)
{
	Aux *x = a->r->aux;
	while (x && x->type != T_PREVIEW) x = x->next;
	return x;
}

static void build(Aux *a, Page *p, void (*lines)(Page *p, View *v, int w), int w)
{
	View old = a->v, *v = &a->v;
	*v = (View){ .cache = old.cache };
	view_clear(v);
	p->w = w;
	int rc = sec_open(v, T_STATUS, NULL, 0, 0) < 0;
	if (!rc) {
		lines(p, v, w);
		rc = sec_line(v, "", 0) || p->r.bad;
		while (v->nopen) sec_close(v);
	}
	if (rc) { view_clear(v); core_msg(git_ed(), "git: out of memory"); }
	git_aux_put(a, &old);
}

static const View *pv; static int pi;   /* what the preview is of */
static void preview(Page *p, View *v, int w) { p->s->preview(p, pv, pi, v, w); }

static int width(Editor *e, const Aux *a)
{
	for (Win *w = e->wins; w && !git_headless; w = w->next) if (w->buf->nr == a->bufnr) return w->w;
	return e->cols;
}

/* the message line of a screen: how old it is, and the keys for the line
   under the cursor at its right end.  Another message stays until the
   cursor goes to another line. */
static void show_hint(Editor *e, const char *left, const char *right, int force)
{
	int was = !strcmp(e->msg, hint), n = e->cols - 1 - (int)strlen(right);
	if (!force && !was && *e->msg) return;
	if (*right) snprintf(hint, sizeof hint, "%-*s%s", n > (int)strlen(left) ? n : 0, n > (int)strlen(left) ? left : "", right);
	else *hint = 0;
	if (*right || was) { core_msg(e, "%s", hint); core_changed = 1; }
}

void git_moved(Editor *e)
{
	if (!npage && !*hint) return;
	Aux *a = NULL;
	for (Repo *r = git_repos; r && !a; r = r->next)
		for (a = r->aux; a && !((a->page || a->reading) && (git_headless ? a == git_ha : git_on(a->bufnr))); ) a = a->next;
	if (!a) { if (*hint) show_hint(e, "", "", 0); return; }
	Page *p = a->page;
	const char *left = a->reading ? "Reading" : p && p->send.pid >= 0 ? "Sending" : "";
	if (!p) { show_hint(e, left, "q close", 0); return; }
	int w = width(e, a);
	if (w != p->w) { build(a, p, p->s->view, w); p->at = 0; }
	tick_start(p);
	size_t vis = git_headless ? a->cur : e->win->line;
	if (vis >= a->v.nvis) return;
	int i = sec_at(&a->v, a->v.vis[vis]), moved = p->at != vis + 1;
	char upto[32];
	time_t t = (time_t)p->now;
	if (!*left) strftime(upto, sizeof upto, "Up to date, %H:%M", localtime(&t)), left = upto;
	if (p->at && moved) p->told = 0;   /* at 0: a new page, not the cursor */
	show_hint(e, left, p->s->hint(p, &a->v, i), moved && !p->told);
	Aux *x = moved && p->s->preview ? preview_of(a) : NULL;
	if (x) {
		int own = p->w;                /* build sets it to the preview's */
		pv = &a->v; pi = i;
		view_free(&x->v);              /* another item's lines: the cursor to the first */
		build(x, p, preview, width(e, x) - 1);
		p->w = own;
	}
	p->at = vis + 1;
}

/* --- reading ----------------------------------------------------------------- */

/* past the first line that is an item; 0 none */
static size_t first(const View *v)
{
	for (int i = 0; i < v->nsec; i++) if (v->sec[i].type == T_ITEM) return sec_vis_of(v, v->sec[i].start) + 1;
	return 0;
}

static int denied(const Page *p)
{
	for (int i = 0; i < p->ndoc; i++) if (page_no_login(p->doc[i].code)) return 1;
	return 0;
}

static void show(Aux *a)
{
	Editor *e = git_ed();
	Page *old = a->page, *p = a->page = a->reading;
	size_t had = first(&a->v), now;
	a->reading = NULL;
	p->told = old->told;
	build(a, p, p->s->view, width(e, a));
	if (!had && (now = first(&a->v))) git_fill(a->bufnr, &a->v, a->cur = now - 1);
	drop(&old);
	if (denied(p)) p->every = 0;
	tick_start(p);                     /* also when the cursor is elsewhere */
	git_moved(e);
}

/* --- a page that changes by itself -------------------------------------------- */

/* The pages in a window with every, read again (design/specs/Every.tla;
   page_read keeps it from going beside a reading or a change).  With none in
   a window the timer ends; git_moved starts it again when the cursor is back
   on one. */
static void tick(void *ctx)
{
	(void)ctx;
	ticking = 0;
	for (Repo *r = git_repos; r; r = r->next)
		for (Aux *a = r->aux; a; a = a->next) {
			if (!a->page || !a->page->every || !git_aux_shown(a)) continue;
			tick_start(a->page);
			page_read(git_ed(), a);
		}
}

/* "username=" and "password=" lines (git-credential) as curl's config.  A
   Microsoft sign-in token (three parts, base64url) goes as Bearer, as Git
   Credential Manager has Git send it; a personal access token with its
   user name; GitHub takes any of its tokens as Bearer. */
static int login(Page *p, const Str *out)
{
	char user[256] = "", pass[8192] = "";
	for (const char *s = out->n ? out->s : ""; *s; s += strcspn(s, "\n"), s += *s == '\n') {
		int n = (int)strcspn(s, "\r\n");
		if (!strncmp(s, "username=", 9)) snprintf(user, sizeof user, "%.*s", n - 9, s + 9);
		if (!strncmp(s, "password=", 9)) snprintf(pass, sizeof pass, "%.*s", n - 9, s + 9);
	}
	const char *dot = strchr(pass, '.');
	int bearer = !p->site.az || (dot && strchr(dot + 1, '.'));
	Str *l = &p->repo->login;
	l->n = 0;
	int r = !*pass || str_addz(l, bearer ? "header = \"Authorization: Bearer " : "user = \"") || (!bearer && page_quoted(l, user))
		|| (!bearer && str_addz(l, ":")) || page_quoted(l, pass) || str_addz(l, "\"\n");
	memset(pass, 0, sizeof pass);
	if (r) l->n = 0;
	snprintf(p->repo->login_web, sizeof p->repo->login_web, "%s", p->site.web);
	return r;
}

/* the login kept is this page's site's: origin can have moved to the other one */
static int known(const Page *p) { return p->repo->login.n && !strcmp(p->repo->login_web, p->site.web); }

static int start(Page *p, Ask *k, char *const argv[], const Str *in)
{
	k->out.n = k->err.n = 0;
	k->pid = proc_spawn(argv, p->repo->top, on_run, (void *)(p->no * (NRUN + 1) + (k == &p->send ? NRUN : (uintptr_t)(k - p->run))));
	if (k->pid < 0) return -1;
	proc_write(k->pid, in->s, in->n);
	proc_close(k->pid);
	return 0;
}

/* .curlrc is read too: a proxy that Git does not know can stand there */
static int curl(Page *p, Ask *k)
{
	static char *const argv[] = { "curl", "-K", "-", NULL };
	const Str *l = &p->repo->login;
	Str in = { 0 };
	int r = str_addf(&in, "silent\nshow-error\ngloboff\nmax-time = 30\nwrite-out = \"\x1e%s%%{http_code}\\n\"\n", p->mark) || (known(p) && str_add(&in, l->s, l->n))
		/* GitHub keeps a job's log elsewhere; curl takes the login to no other host */
		|| (k == &p->run[0] && !p->site.az && str_addz(&in, "location\nproto-redir = \"=https\"\n"))
		|| str_add(&in, k->cfg.s, k->cfg.n) || start(p, k, argv, &in);
	str_free(&in);
	if (r) core_msg(git_ed(), "Cannot run curl");
	return r;
}

/* script run by git's own shell with n arguments, each NUL-ended.  Never a
   question on the terminal Homeros draws in (set there, as Windows has no
   env): Git's own window may still open. */
static int shell(Page *p, Ask *k, const char *script, const char *arg, int n, const Str *in)
{
	Cmd c = { 0 };
	Str s = { 0 };
	char *argv[CMD_MAX], *q;
	int r = str_addf(&s, "export GIT_TERMINAL_PROMPT=0; %s", script);
	if (!r) cmd_sh(&c, s.s, arg);
	for (int i = 1; i < n; i++) cmd_add(&c, arg += strlen(arg) + 1);
	q = c.args.s;
	for (int i = 0; i < c.argc; i++, q += strlen(q) + 1) argv[i] = q;
	argv[c.argc] = NULL;
	if (r || start(p, k, argv, in)) { core_msg(git_ed(), "git: cannot run git"); r = -1; }
	cmd_free(&c); str_free(&s);
	return r;
}

/* Git Credential Manager signs in to Azure DevOps as an app of its own, whose
   token reads pull requests but gets 401 for work items and builds; with this
   setting it signs in as Visual Studio, as it did before, and all of them
   answer (measured by Davy with 3.1.0, 2026-12-24).  Its documents call the
   setting temporary: without it an access token kept by Git serves (login).
   Other helpers and GitHub do not read it. */
static int ask_login(Page *p, Ask *k)
{
	Str in = { 0 };
	int r = str_addf(&in, "url=%s\n\n", p->site.web) || shell(p, k, "git -c credential.azreposUseLegacyClientId=true credential fill", "", 1, &in);
	str_free(&in);
	return r;
}

/* the answer to a change, for the screen; the page read again if it asked */
static void sent(Aux *a)
{
	Page *p = a->page;
	Editor *e = git_ed();
	Ask *k = &p->send;
	int n = p->ndoc;
	/* a login that ended since the page was read: the site did not take the
	   change, so it is sent once more with a new one */
	if (p->renew == 1) {
		p->renew = 2;
		if (!login(p, &k->out) && !curl(p, k)) return;
		k->out.n = 0;                  /* Git's words are no answer of the site */
	}
	if (page_answers(p, k)) core_msg(e, "git: out of memory");
	/* the answer leaves the page's own: then may send again, or change them */
	Doc d = p->ndoc > n ? p->doc[--p->ndoc] : (Doc){ 0 };
	if (!p->renew && page_no_login(d.code) && !ask_login(p, k)) {
		p->renew = 1;
		str_free(&d.s); free(d.t);
		return;
	}
	if (!p->told) *e->msg = 0;         /* told: a change refused meanwhile */
	p->then(e, p, &d);
	p->told = !!*e->msg;
	str_free(&d.s); free(d.t);
	if (a->page == p && p->again && p->send.pid < 0) page_read(e, a);
	core_changed = 1;
	git_moved(e);
}

static void on_run(void *ctx, int stream, const char *b, size_t n)
{
	uintptr_t no = (uintptr_t)ctx / (NRUN + 1), i = (uintptr_t)ctx % (NRUN + 1);
	Aux *a = aux_of(no);
	if (!a) return;
	Page *p = a->page && a->page->no == no ? a->page : a->reading;
	Ask *k = i == NRUN ? &p->send : &p->run[i];
	if (stream && n && str_add(stream == 1 ? &k->out : &k->err, b, n)) p->r.bad = 1;
	if (stream) return;
	k->pid = -1;
	if (k->git && str_addf(&k->out, "\x1e%s%s\n", p->mark, n ? "000" : "200")) p->r.bad = 1;
	if (i == NRUN) { sent(a); return; }
	if (--p->left) return;
	if (p->round < 0) {
		if (login(p, &p->run[0].out)) {
			core_msg(git_ed(), "Git has no login for %s: run git fetch in a terminal once", p->site.web);
			core_changed = 1;
			a->page->every = 0;    /* Git may have asked you: not again by itself */
			drop(&a->reading);
			return;
		}
		p->round = 0;
	} else for (i = 0; i < NRUN; i++) if (p->run[i].n && page_answers(p, &p->run[i])) p->r.bad = 1;
	ask(p);
}

/* the round's questions, or the page when there are none left */
static void ask(Page *p)
{
	Aux *a = aux_of(p->no);
	for (int i = 0; i < NRUN; i++) p->run[i].n = p->run[i].git = 0, p->run[i].cfg.n = 0;
	p->s->ask(p, p->round++);
	for (int i = 0; i < NRUN; i++) {
		static const Str none;
		Ask *k = &p->run[i];
		const char *s = k->cfg.s;
		if (k->n && !(k->git ? shell(p, k, s, s + strlen(s) + 1, k->git, &none) : curl(p, k))) p->left++;
	}
	if (p->left) return;
	/* a login kept from before can have ended (a Microsoft token lasts an
	   hour or so): Git is asked for a new one, once */
	if (!p->fresh && denied(p)) {
		p->repo->login.n = 0;
		drop(&a->reading);
		page_read(git_ed(), a);
	} else show(a);
}

void page_read(Editor *e, Aux *a)
{
	if (a->reading || !a->page) return;   /* the one running answers this too */
	if (a->page->send.pid >= 0) { a->page->again = 1; return; }
	Page *p = page_new(a->r, a->page->s, &a->page->site, a->page->id, a->page->sub);
	if (!p) return;
	p->every = a->page->every;         /* until an answer says otherwise */
	snprintf(p->branch, sizeof p->branch, "%s", a->r->br.head ? a->r->br.head : "");
	a->reading = p;
	if (known(p)) { ask(p); git_moved(e); return; }
	p->round = -1;
	p->fresh = 1;
	if (ask_login(p, &p->run[0])) drop(&a->reading);
	else p->left = 1;
	git_moved(e);
}

int page_send(Editor *e, Page *p, void (*then)(Editor *, Page *, const Doc *), const char *method, const char *type, const char *body,
              const char *fmt, ...)
{
	Aux *a = aux_of(p->no);
	Ask *k = &p->send;
	if (!a || a->reading || k->pid >= 0) { core_msg(e, a && a->reading ? "Not sent, as the page is being read" : "Not sent, as another change is on its way"); p->told = 1; return -1; }
	va_list ap;
	va_start(ap, fmt);
	k->cfg.n = 0;
	int r = page_request(&k->cfg, method, type, body, fmt, ap);
	va_end(ap);
	k->n = 1;
	p->then = then;
	p->renew = p->told = 0;
	if (r) core_msg(e, "git: out of memory");
	else r = curl(p, k);
	git_moved(e);
	return r;
}

void page_redraw(Editor *e, Page *p)
{
	Aux *a = aux_of(p->no);
	if (!a) return;
	build(a, p, p->s->view, p->w);
	p->at = 0;
	git_moved(e);
}

void page_again(Editor *e, Page *p)
{
	Aux *a = aux_of(p->no);
	if (a) page_read(e, a);
}

/* the screen in buffer nr */
static Aux *shown(const Repo *r, int nr)
{
	Aux *a = r->aux;
	while (a && (a->type < T_PAGE || a->bufnr != nr)) a = a->next;
	return a;
}

/* the second window opened beside a, whose screen has one */
static void beside(Editor *e, Aux *a)
{
	const Aux *x = preview_of(a);
	if (!a->page->s->preview || git_headless || (x && git_aux_shown(x))) return;
	a->page->at = 0;
	if (git_aux_open(e, a->r, T_PREVIEW, e->win->w >= 100 ? 'l' : 'l' + 1, "preview")) core_win_goto(e, 'p', 1);
}

/* the second window closed, the cursor in a's */
static void shut(Editor *e, const Aux *a)
{
	Aux *x = preview_of(a);
	long n = x && x->split ? core_buf_shown(e, x->bufnr) : 0;
	if (!n || git_headless) return;
	x->split = 0;
	if (core_win_goto(e, 'w', n)) return;
	core_close(e, 0);
	n = core_buf_shown(e, a->bufnr);
	if (n) core_win_goto(e, 'w', n);
}

int page_open(Editor *e, Repo *r, int s, long long id, long long sub)
{
	char url[2048];
	Site site;
	if (git_url(r, url, sizeof url) || forge_site(url, &site)) { core_msg(e, "origin is not on GitHub or Azure DevOps"); return -1; }
	const Aux *b = NULL;               /* the screen in this window, or one it came from */
	int from = e->buf ? e->buf->nr : 0;
	for (b = shown(r, from); b && b->type != T_PAGE + s; ) b = shown(r, b->from);
	Aux *a = git_aux_open(e, r, T_PAGE + s, 0, forge_screens[s]->name);
	if (!a) return -1;
	if (!b) a->from = from;            /* else q would go round */
	if (!forge_screens[s]->preview) shut(e, a);
	/* an empty page to start from, which says what to read */
	if (!a->page || a->page->id != id || a->page->sub != sub || strcmp(a->page->site.web, site.web)) {
		if (a->page && a->page->send.pid >= 0) { core_msg(e, "Still sending"); return -1; }
		page_gone(a);
		if (!(a->page = page_new(r, forge_screens[s], &site, id, sub))) return -1;
	}
	beside(e, a);
	page_read(e, a);
	return 0;
}

/* --- keys ------------------------------------------------------------------------ */

void page_browse(Editor *e, Aux *a, size_t vis)
{
	Str u = { 0 };
	if (vis < a->v.nvis) a->page->s->url(a->page, &a->v, sec_at(&a->v, a->v.vis[vis]), &u);
	/* only a page of the web: the address came from the site */
	if (!u.n || strncmp(u.s, "https://", 8) || proc_open(u.s)) core_msg(e, "Cannot open %s", u.n ? u.s : "it");
	str_free(&u);
}

int page_key(Editor *e, Aux *a, size_t vis, int k)
{
	Page *p = a->page;
	if (!p || vis >= a->v.nvis) return 0;
	int i = sec_at(&a->v, a->v.vis[vis]);
	if (p->s->key(e, p, &a->v, i, k)) return 1;
	if (k != KEY_ENTER) return 0;
	page_browse(e, a, vis);
	return 1;
}

/* q: back to where the screen was opened, a screen with its second window;
   0 when that is gone, or a is no screen */
int page_close(Editor *e, Aux *a)
{
	if (a->type < T_PAGE || git_headless) return 0;
	shut(e, a);
	if (!git_buf(a->from) || core_buf_goto(e, a->from)) return 0;
	if ((a = shown(a->r, a->from)) && a->page) beside(e, a);
	git_moved(e);
	return 1;
}

/* --- writing a text --------------------------------------------------------------- */

static struct { int nr, from; long long id; const Screen *s; char path[PATH_MAX]; void (*then)(Editor *, Page *, const char *); } T;

Page *page_here(Editor *e, const Screen *s)
{
	for (Repo *r = git_repos; r; r = r->next) {
		const Aux *a = shown(r, e->buf->nr);
		if (a && a->page && a->page->s == s) return a->page;
	}
	return NULL;
}

int page_writing(void) { return T.nr && git_on(T.nr); }

static void draft(const Page *p, const char *name, char *path) { snprintf(path, PATH_MAX, "%s/homeros-%s.md", p->repo->gitdir, name); }

void page_draft_done(Page *p, const char *name)
{
	char path[PATH_MAX];
	draft(p, name, path);
	file_remove(path);
}

int page_write(Editor *e, Page *p, const char *name, const char *start, void (*then)(Editor *, Page *, const char *))
{
	static ToolPane pane = { .how = 'j' };
	if (git_buf(T.nr)) { core_pane(e, &T.nr, &pane, 1); core_msg(e, "Finish this text first: Z Z to send, Z Q to drop"); return -1; }
	T.nr = 0; T.from = e->buf->nr; T.id = p->id; T.s = p->s; T.then = then;
	draft(p, name, T.path);
	FileId id;
	int old = file_id(T.path, &id) || id.exists;
	Text *t = !old && *start ? text_new(start, strlen(start)) : NULL;
	char kept[PATH_MAX];
	int r = t && file_save(T.path, t, text_len(t), 0, &id, 1, kept, sizeof kept) != SAVE_OK;
	text_free(t);
	if (r) { core_msg(e, "Cannot write %s", T.path); return -1; }
	Buf *b = core_buf_add(e, T.path);   /* a file's, not the tool buffer a new pane gets */
	if (!b) { core_msg(e, "out of memory"); return -1; }
	T.nr = b->nr;
	if (core_pane(e, &T.nr, &pane, 1)) return -1;   /* the text is there for the next try */
	/* a newer text of the site can stand behind it */
	core_msg(e, "%s: Z Z to send, Z Q to drop", old ? "Your text from before, not sent yet" : "Your text");
	return 0;
}

void page_wrote(Editor *e, int ok)
{
	Buf *b = e->buf;
	size_t n = text_len(b->text);
	char *s = malloc(n + 1);
	if (!s || (ok && core_modified(b) && core_write(e, b, 1))) { free(s); return; }
	kitten_key();                      /* its "saved" would hide what the site says */
	text_read(b->text, 0, s, n);
	while (n && strchr("\n ", s[n - 1])) n--;
	s[n] = 0;
	core_buf_delete(e, T.nr, 1);
	T.nr = 0;
	long w = core_buf_shown(e, T.from);
	if (w) core_win_goto(e, 'w', w);
	else core_buf_goto(e, T.from);
	Page *p = page_here(e, T.s);
	if (!ok || !n) file_remove(T.path);
	else if (p && p->id == T.id) T.then(e, p, s);
	else core_msg(e, "Not sent: its page is closed. The text is kept in %s", T.path);
	free(s);
	core_changed = 1;
}
