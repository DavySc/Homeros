/* What every GitHub and Azure DevOps screen shares (forge.h): the site a
   remote names, the questions as curl's config, the answers as JSON, and
   text with faces for the lines. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "date.h"
#include "grid.h"
#include "uni.h"
#include "forge.h"

const Screen *const forge_screens[NSCREEN] = { &inbox_screen, &pr_screen, &story_screen, &build_screen, &log_screen };

/* --- the site --------------------------------------------------------------- */

/* s up to '/' into out (n bytes); past it, or NULL when empty or too long */
static const char *part(const char *s, char *out, size_t n)
{
	size_t k = strcspn(s, "/");
	if (!k || k >= n) return NULL;
	memcpy(out, s, k);
	out[k] = 0;
	return s + k + (s[k] == '/');
}

const char *forge_branch(const char *ref) { return strncmp(ref, "refs/heads/", 11) ? ref : ref + 11; }

/* The remotes Git's clones have: https://github.com/OWNER/REPO.git and
   git@github.com:OWNER/REPO.git; https://dev.azure.com/ORG/PROJECT/_git/REPO,
   git@ssh.dev.azure.com:v3/ORG/PROJECT/REPO and the older
   https://ORG.visualstudio.com/PROJECT/_git/REPO, whose project is left
   out when the repository has its name */
int forge_site(const char *remote, Site *s)
{
	char url[768], host[256];
	size_t n = strlen(remote);
	*s = (Site){ 0 };
	while (n && remote[n - 1] == '/') n--;
	if (n > 4 && !memcmp(remote + n - 4, ".git", 4)) n -= 4;
	if (!n || n >= sizeof url) return -1;
	for (size_t i = 0; i < n; i++) if ((unsigned char)remote[i] <= ' ' || strchr("\"\\\x7f", remote[i])) return -1;
	memcpy(url, remote, n);
	url[n] = 0;
	const char *p = strstr(url, "://"), *at;
	p = p ? p + 3 : url;
	at = strchr(p, '@');
	if (at && at < p + strcspn(p, "/")) p = at + 1;
	n = strcspn(p, ":/");
	if (n >= sizeof host || !p[n]) return -1;
	memcpy(host, p, n);
	host[n] = 0;
	p += n + 1;
	char *dot = strstr(host, ".visualstudio.com");
	if (!strcmp(host, "github.com")) {
		if (!(p = part(p, s->org, sizeof s->org)) || !(p = part(p, s->repo, sizeof s->repo)) || *p) return -1;
		snprintf(s->web, sizeof s->web, "https://github.com/%s/%s", s->org, s->repo);
		return 0;
	}
	s->az = 1;
	if (!strncmp(p, "v3/", 3)) {
		if (strcmp(host, "ssh.dev.azure.com") && strcmp(host, "vs-ssh.visualstudio.com")) return -1;
		if (!(p = part(p + 3, s->org, sizeof s->org)) || !(p = part(p, s->proj, sizeof s->proj))) return -1;
	} else {
		if (dot && dot != host && !dot[17]) {
			*dot = 0;
			snprintf(s->org, sizeof s->org, "%s", host);
			if (!strncmp(p, "DefaultCollection/", 18)) p += 18;
		} else if (strcmp(host, "dev.azure.com") || !(p = part(p, s->org, sizeof s->org))) return -1;
		if (strncmp(p, "_git/", 5) && !(p = part(p, s->proj, sizeof s->proj))) return -1;
		if (strncmp(p, "_git/", 5)) return -1;
		p += 5;
	}
	if (!(p = part(p, s->repo, sizeof s->repo)) || *p) return -1;
	if (!s->proj[0]) memcpy(s->proj, s->repo, sizeof s->proj);
	snprintf(s->web, sizeof s->web, "https://dev.azure.com/%s/%s/_git/%s", s->org, s->proj, s->repo);
	return 0;
}

/* --- text ------------------------------------------------------------------- */

void put(Rich *o, int face, const char *s, size_t n)
{
	size_t n0 = o->f.n;
	if (str_add(&o->t, s, n) || str_add(&o->f, s, n)) { o->bad = 1; o->t.n = o->f.n = n0; return; }
	if (n) memset(o->f.s + n0, face, n);
}

void putz(Rich *o, int face, const char *s) { put(o, face, s, strlen(s)); }
void rich_free(Rich *o) { str_free(&o->t); str_free(&o->f); o->bad = 0; }

void put_mark(Rich *o, int mark)
{
	static const struct { const char *s; int face; } m[] = {
		{ " ", FACE_NONE }, { "\xe2\x9c\x93", FACE_DIFF_PLUS }, { "\xe2\x97\x90", FACE_MARKUP_HEADING_3 },
		{ "\xe2\x97\x8b", FACE_MARKUP_HEADING_3 }, { "\xe2\x9c\x97", FACE_DIFF_MINUS } };
	putz(o, m[mark].face, m[mark].s);
	putz(o, FACE_NONE, " ");
}

/* a check's state; GitHub: status CheckStatusState and CheckConclusionState,
   StatusState */
int gh_mark(const char *s)
{
	static const struct { const char *s; int m; } t[] = { { "SUCCESS", M_OK }, { "NEUTRAL", M_OK }, { "SKIPPED", M_OK },
		{ "FAILURE", M_BAD }, { "ERROR", M_BAD }, { "TIMED_OUT", M_BAD }, { "CANCELLED", M_BAD }, { "ACTION_REQUIRED", M_BAD },
		{ "STARTUP_FAILURE", M_BAD } };
	for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (!strcmp(s, t[i].s)) return t[i].m;
	return *s ? M_RUN : M_NONE;
}

void page_line(Page *p, View *v)
{
	if (sec_linef(v, p->r.t.s ? p->r.t.s : "", p->r.f.s, p->r.t.n)) p->r.bad = 1;
	p->r.t.n = p->r.f.n = 0;
}

void put_mixed(Rich *o, const char *s, const char *face, size_t n)
{
	for (size_t i = 0, z; i < n; i = z) {
		for (z = i; z < n && face[z] == face[i]; z++) {}
		put(o, (unsigned char)face[i], s + i, z - i);
	}
}

void page_right(Page *p, const char *text, const char *face, size_t n, int w)
{
	Rich *o = &p->r;
	if (grid_width(text, n) > w - w / 3 - 2) n = sec_fit(text, n, (size_t)(w - w / 3 - 2));
	int rw = grid_width(text, n), room = w - rw - 2, c = o->t.n ? grid_width(o->t.s, o->t.n) : 0;
	/* a line too long for both gives way first, down to a third of w */
	if (c > room) {
		o->t.n = o->f.n = sec_fit(o->t.s, o->t.n, (size_t)room - 1);
		putz(o, FACE_COMMENT, "\xe2\x80\xa6");
		c = grid_width(o->t.s, o->t.n);
	}
	do putz(o, FACE_NONE, " "); while (++c < w - rw);
	put_mixed(o, text, face, n);
}

void page_text(Page *p, View *v, int face, const char *s, int w)
{
	if (w < 1) w = 1;
	for (const char *e; *s; s = e + (*e == '\n' || *e == ' ')) {
		size_t n = strcspn(s, "\n"), k = sec_fit(s, n, (size_t)w);
		for (size_t c = (size_t)w; k > 1 && grid_width(s, k) > w; ) k = sec_fit(s, n, --c);
		if (k < n && s[k] != ' ') {
			size_t b = k;              /* between words, if the line has any */
			while (b && s[b - 1] != ' ') b--;
			if (b > 1) k = b - 1;
		}
		if (!k && n) k = sec_fit(s, n, 1);
		e = s + k;
		put(&p->r, face, s, k);
		page_line(p, v);
	}
}

void page_heading(Page *p, View *v, const char *name, int n)
{
	char c[16];
	snprintf(c, sizeof c, "  %d", n);
	putz(&p->r, FACE_MARKUP_HEADING, name);
	if (n >= 0) putz(&p->r, FACE_COMMENT, c);
	page_line(p, v);
}

void put_ago(Page *p, Rich *o, int face, long at)
{
	Str t = { 0 };
	if (sec_age(p->now, at, &t)) o->bad = 1;
	else {
		/* sec_age pads for magit's margin */
		while (t.n && t.s[t.n - 1] == ' ') t.n--;
		size_t a = strspn(t.s, " ");
		put(o, face, t.s + a, t.n - a);
	}
	str_free(&t);
}

/* --- questions ---------------------------------------------------------------- */

/* s inside the quotes of curl's config (curl(1), --config).  A line's end
   from a site's answer would start an option of its choosing ("output") */
int page_quoted(Str *o, const char *s)
{
	int r = 0;
	for (; *s && !r; s++) r = (strchr("\"\\\n", *s) && str_add(o, "\\", 1)) || str_add(o, *s == '\n' ? "n" : s, 1);
	return r;
}

int page_request(Str *o, const char *method, const char *type, const char *body, const char *fmt, va_list ap)
{
	char u[4096];
	size_t n0 = o->n;
	int n = vsnprintf(u, sizeof u, fmt, ap);
	if (n >= 0 && n < (int)sizeof u && !str_addz(o, "url = \"") && !page_quoted(o, u) && !str_addz(o, "\"\n")
	    && (!method || !str_addf(o, "request = \"%s\"\n", method))
	    && (!body || (!str_addf(o, "header = \"Content-Type: %s\"\ndata-raw = \"", type ? type : "application/json")
	                  && !page_quoted(o, body) && !str_addz(o, "\"\n")))) return 0;
	o->n = n0;
	return -1;
}

/* run 0 has the GETs: one curl keeps its connection between them; a free
   one for a question that goes alone */
static Ask *run_new(Page *p)
{
	int i = 1;
	while (i < NRUN && p->run[i].n) i++;
	return i < NRUN ? &p->run[i] : NULL;
}

static void asked(Page *p, Ask *a, int kind, long long id, int text, int bad)
{
	if (bad) { p->r.bad = 1; return; }
	a->q[a->n].kind = kind;
	a->q[a->n].text = text;
	a->q[a->n++].id = id;
}

void page_ask(Page *p, int kind, long long id, const char *body, const char *fmt, ...)
{
	Ask *a = body ? run_new(p) : &p->run[0];
	if (!a || a->n == NASK) { p->more++; return; }
	va_list ap;
	va_start(ap, fmt);
	int r = page_request(&a->cfg, NULL, NULL, body, fmt, ap);
	va_end(ap);
	asked(p, a, kind, id, 0, r);
}

void page_text_ask(Page *p, int kind, long long id, const char *fmt, ...)
{
	Ask *a = &p->run[0];
	if (a->n == NASK) { p->more++; return; }
	va_list ap;
	va_start(ap, fmt);
	int r = page_request(&a->cfg, NULL, NULL, NULL, fmt, ap);
	va_end(ap);
	asked(p, a, kind, id, 1, r);
}

void page_git(Page *p, int kind, long long id, const char *script, ...)
{
	Ask *a = run_new(p);
	if (!a) { p->more++; return; }
	va_list ap;
	va_start(ap, script);
	int r = str_add(&a->cfg, script, strlen(script) + 1);
	for (const char *s; (s = va_arg(ap, const char *)) && !r; a->git++) r = str_add(&a->cfg, s, strlen(s) + 1);
	va_end(ap);
	asked(p, a, kind, id, 1, r);
}

/* Azure DevOps sends someone not signed in to a page (302, or that page
   as 203), no error */
int page_no_login(int code) { return code == 401 || code == 302 || code == 203; }

static void run_free(Ask *a) { str_free(&a->cfg); str_free(&a->out); str_free(&a->err); }

/* "\x1e", p's own mark, three digits and a line's end at e */
static int mark(const Page *p, const char *e, const char *z)
{
	size_t k = strlen(p->mark);
	return z - e >= (long)k + 5 && !memcmp(e + 1, p->mark, k) && e[k + 4] == '\n' && strspn(e + k + 1, "0123456789") == 3;
}

int page_answers(Page *p, const Ask *a)
{
	const char *s = a->out.s ? a->out.s : "";
	size_t n = a->out.n, k = strlen(p->mark);
	Doc *d = realloc(p->doc, ((size_t)(p->ndoc + a->n) + 1) * sizeof *d);
	if (!d) return -1;
	p->doc = d;
	for (int i = 0; i < a->n; i++) {
		/* a log can hold any text, but not the mark made for this page */
		const char *e = n ? memchr(s, 0x1e, n) : NULL;
		while (e && !mark(p, e, s + n)) e = memchr(e + 1, 0x1e, (size_t)(s + n - e - 1));
		size_t z = e ? (size_t)(e - s) : n;
		int cap = 0;
		d = &p->doc[p->ndoc++];
		*d = (Doc){ .kind = a->q[i].kind, .id = a->q[i].id, .text = a->q[i].text };
		if (str_add(&d->s, s, z)) return -1;
		d->nt = d->text ? 0 : json_parse(d->s.s, d->s.n, &d->t, &cap);
		if (d->nt < 0) d->nt = 0;
		s += z; n -= z;
		if (!e) continue;
		d->code = (int)strtol(s + 1 + k, NULL, 10);
		s += 5 + k; n -= 5 + k;
		/* no answer: why, in curl's words */
		if (!d->code && a->err.n && (d->s.n = 0, str_add(&d->s, a->err.s, a->err.n))) return -1;
	}
	return 0;
}

/* --- answers ------------------------------------------------------------------ */

static int good(const Doc *d) { return (d->nt || d->text) && d->code >= 200 && d->code < 300; }

static Doc *doc_of(const Page *p, int kind, long long id, int text)
{
	for (int i = 0; i < p->ndoc; i++)
		if (p->doc[i].kind == kind && p->doc[i].id == id && p->doc[i].text == text && good(&p->doc[i])) return &p->doc[i];
	return NULL;
}

Doc *page_doc(const Page *p, int kind, long long id) { return doc_of(p, kind, id, 0); }
const Doc *page_raw(const Page *p, int kind, long long id) { return doc_of(p, kind, id, 1); }

int doc_at(const Doc *d, int o, const char *path)
{
	while (o >= 0 && *path) {
		char k[64];
		size_t n = strcspn(path, ".");
		snprintf(k, sizeof k, "%.*s", (int)n, path);
		o = d->t[o].type == 'a' ? json_at(d->t, o, atoi(k)) : json_get(d->s.s, d->t, o, k);
		path += n + (path[n] == '.');
	}
	return o;
}

const char *page_str(Page *p, const Doc *d, int i)
{
	if (i < 0 || (d->t[i].type != 's' && d->t[i].type != 'p')) return "";
	const char *s = d->s.s + d->t[i].a;
	size_t n = d->t[i].z - d->t[i].a;
	if (d->t[i].type == 'p' && *s == 'n') return "";   /* null */
	p->tmp.n = 0;
	if (str_add(&p->tmp, s, n)) { p->r.bad = 1; return ""; }
	char *o = p->tmp.s;
	if (d->t[i].type == 's') p->tmp.n = json_str(d->s.s, d->t, i, o);
	size_t k = 0;
	for (size_t j = 0; j < p->tmp.n; j++) {
		if (o[j] == '\r' && j + 1 < p->tmp.n && o[j + 1] == '\n') continue;
		o[k++] = (unsigned char)o[j] < ' ' && o[j] != '\n' ? ' ' : o[j];
	}
	o[p->tmp.n = k] = 0;
	return o;
}

/* the tags whose end or start is a new line on screen */
static int block(const char *s, size_t n)
{
	static const char *const tags[] = { "br", "p", "div", "li", "tr", "h1", "h2", "h3", "h4", "pre" };
	int end = n && *s == '/';
	size_t k = strcspn(s + end, " >/");
	for (size_t i = 0; i < sizeof tags / sizeof *tags; i++)
		if (k == strlen(tags[i]) && !strncmp(s + end, tags[i], k)) return i == 0 || i == 3 ? !end : end;
	return 0;
}

const char *page_html(Page *p, const Doc *d, int i)
{
	static const struct { const char *name, *text; } ent[] = {
		{ "&amp;", "&" }, { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&nbsp;", " " } };
	if (!*page_str(p, d, i)) return "";
	char *s = p->tmp.s, *o = s, *e;
	while (*s) {
		if (*s == '<' && (s[1] == '/' || s[1] == '!' || ((s[1] | 32) >= 'a' && (s[1] | 32) <= 'z')) && (e = strchr(s, '>'))) {
			/* no text starts with empty lines, or has two in it */
			if (block(s + 1, (size_t)(e - s - 1)) && o > p->tmp.s && (o[-1] != '\n' || (o > p->tmp.s + 1 && o[-2] != '\n'))) *o++ = '\n';
			if (!strncasecmp(s, "<style", 6) || !strncasecmp(s, "<script", 7)) e = strstr(e, "</") ? strstr(e, "</") - 1 : e + strlen(e) - 1;
			s = e + 1;
			continue;
		}
		size_t k = 0;
		for (size_t j = 0; *s == '&' && j < sizeof ent / sizeof *ent; j++)
			if (!strncmp(s, ent[j].name, strlen(ent[j].name))) { *o++ = *ent[j].text; k = strlen(ent[j].name); break; }
		if (*s == '&' && s[1] == '#' && (e = strchr(s, ';')) && e - s < 12 && e[-1] != '#') {
			unsigned long c = (s[2] | 32) == 'x' ? strtoul(s + 3, NULL, 16) : strtoul(s + 2, NULL, 10);
			o += uni_put((unsigned char *)o, c < ' ' ? ' ' : c > 0x10FFFF || (c >= 0xD800 && c < 0xE000) ? 0xFFFD : (unsigned)c);
			k = (size_t)(e + 1 - s);
		}
		if (k) s += k;
		else *o++ = *s++;
	}
	while (o > p->tmp.s && (o[-1] == '\n' || o[-1] == ' ')) o--;
	*o = 0;
	return p->tmp.s;
}

long long page_id(Page *p, const Doc *d, int i)
{
	const char *s = page_str(p, d, i);
	return *s >= '0' && *s <= '9' ? strtoll(s, NULL, 10) : -1;
}

long page_time(Page *p, const Doc *d, int i)
{
	int y, m, day, h, mi, s;
	if (sscanf(page_str(p, d, i), "%4d-%2d-%2dT%2d:%2d:%2d", &y, &m, &day, &h, &mi, &s) != 6 || m < 1 || m > 12) return 0;
	return ((date_days(y, m, day) * 24 + h) * 60 + mi) * 60 + s;
}

/* --- what the two sites call their states ------------------------------------------ */

int page_worse(int a, int b) { static const int rank[] = { 0, 1, 3, 2, 4 }; return rank[a] > rank[b] ? a : b; }

int az_build(Page *p, const Doc *d, int b)
{
	if (strcmp(page_str(p, d, doc_at(d, b, "status")), "completed")) return M_RUN;
	return !strcmp(page_str(p, d, doc_at(d, b, "result")), "succeeded") ? M_OK : M_BAD;
}

int az_me(Page *p, const Doc *d, int who) { return *p->me && !strcmp(page_str(p, d, doc_at(d, who, "id")), p->me); }
int az_field(const Doc *d, int item, const char *name) { return json_get(d->s.s, d->t, doc_at(d, item, "fields"), name); }

int az_state(Page *p, const Doc *y, const Doc *d, int item)
{
	char type[128], state[128];
	int t, s;
	snprintf(type, sizeof type, "%s", page_str(p, d, az_field(d, item, "System.WorkItemType")));
	snprintf(state, sizeof state, "%s", page_str(p, d, az_field(d, item, "System.State")));
	for (int k = 0; y && (t = json_at(y->t, doc_at(y, 0, "value"), k)) >= 0; k++) {
		if (strcmp(page_str(p, y, doc_at(y, t, "name")), type)) continue;
		for (int i = 0; (s = json_at(y->t, doc_at(y, t, "states"), i)) >= 0; i++) {
			if (strcmp(page_str(p, y, doc_at(y, s, "name")), state)) continue;
			const char *c = page_str(p, y, doc_at(y, s, "category"));
			return !strcmp(c, "Proposed") ? M_WAIT : !strcmp(c, "Completed") ? M_OK : !strcmp(c, "Removed") ? M_NONE : M_RUN;
		}
	}
	return M_RUN;
}

/* why d is no answer to use, in the site's own words where it has them
   (GitHub's and Azure DevOps' "message", GraphQL's errors); NULL when it is */
const char *page_why(Page *p, const Doc *d)
{
	static char c[256];
	const char *site = p->site.az ? "Azure DevOps" : "GitHub";
	int e = d->nt ? doc_at(d, 0, "errors.0.message") : -1;
	if (good(d) && e < 0) return NULL;
	if (e < 0 && d->nt) e = doc_at(d, 0, "message");
	const char *m = page_str(p, d, e);
	if (*m) snprintf(c, sizeof c, "%s", m);
	else if (page_no_login(d->code)) snprintf(c, sizeof c, "%s does not accept Git's login for this (%d)", site, d->code);
	else if (d->code) snprintf(c, sizeof c, "%s answered %d", site, d->code);
	else snprintf(c, sizeof c, "%s", d->s.n ? d->s.s : "no answer");
	c[strcspn(c, "\n")] = 0;
	return c;
}

void page_failed(Page *p, View *v, const char *(*what)(int kind))
{
	for (int i = 0; i < p->ndoc; i++) {
		const char *why = page_why(p, &p->doc[i]);
		if (!why) continue;
		put_mark(&p->r, M_BAD);
		putz(&p->r, FACE_NONE, what(p->doc[i].kind));
		putz(&p->r, FACE_COMMENT, " not read: ");
		putz(&p->r, FACE_NONE, why);
		page_line(p, v);
	}
	if (!p->more) return;
	char c[64];
	snprintf(c, sizeof c, "%d more not read: too many questions at once", p->more);
	putz(&p->r, FACE_NONE, c);
	page_line(p, v);
}

void page_free(Page *p)
{
	for (int i = 0; i < p->ndoc; i++) { str_free(&p->doc[i].s); free(p->doc[i].t); }
	free(p->doc);
	if (p->s->free) p->s->free(p);
	rich_free(&p->r);
	str_free(&p->tmp);
	for (int i = 0; i < NRUN; i++) run_free(&p->run[i]);
	run_free(&p->send);
	free(p);
}
