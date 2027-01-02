/* The session (session.h).  A layout is numbers of eight bytes in native
   order, as the journal around it, and names, each its length and then its
   bytes, in the order of Layout.lean's `session`:
     cwd, n, n buffers: full name ("": a text without one), its journal's
     number or 0, its connection's name ("": none);
     the current tab page (0 first); n, n tab pages: letter, rows, columns, 1 if sizes were
     set by hand, the current window (0 first), splits;
     splits: 0, size, buffer (0 first), line, column, top line
         or: 1, size, 1 above each other or 0 side by side, n, n splits;
   a size is along the axis the frame shares with its siblings. */
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "core_int.h"
#include "loop.h"
#include "session.h"
#include "sql.h"
#include "tools.h"

enum { MARK = 1, VERSION = 2 };        /* the journal's state: the mark, and this format */
enum { WAIT_MS = 1000, SLOTS = 16 };   /* SLOTS: a start takes that many layouts at most */
enum { DEPTH = 512 };                  /* splits in splits that are written and read, none deeper (Layout.lean's fuel) */

static enum { OFF, GUEST, WHOLE } role;
static int due;                        /* the timer runs */
static struct { Journal *j; Str text; int mark; } own;   /* as written last */
static struct { Journal *j; Text *t; } old[SLOTS];       /* a start's: t until it is opened, j until ours is written */
static int nold;

/* ---- writing ---- */

static int quitting;   /* what has no name is saved or dropped by now */

static int kept(const Buf *b)
{
	if (b->path) return strncmp(b->path, "oil://", 6) != 0;
	return b->journal && !quitting;
}

/* b's place among the buffers kept, -1 none */
static long place(const Editor *e, const Buf *b)
{
	long n = 0;
	if (!kept(b)) return -1;
	for (const Buf *x = e->bufs; x; x = x->next) {
		if (x == b) return n;
		n += kept(x);
	}
	return -1;
}

static int nomem;   /* what is written now lacks something */

static void put(Str *s, uint64_t v) { nomem |= str_add(s, (char *)&v, sizeof v); }
static void put_name(Str *s, const char *p) { put(s, strlen(p)); nomem |= str_addz(s, p); }
static void set(Str *s, size_t at, uint64_t v) { if (!nomem) memcpy(s->s + at, &v, sizeof v); }

static uint64_t leaves, cur;   /* written so far in a tab page; which is its current window */

/* f's splits, but for the windows on a buffer not kept.  0 nothing written */
static int put_splits(const Editor *e, Str *s, const Frame *f, int a, const Win *now, int depth)
{
	size_t at = s->n;
	uint64_t n = 0;
	if (f->win) {
		const Win *w = f->win;
		long b = place(e, w->buf);
		if (b < 0) return 0;
		if (w == now) cur = leaves;
		leaves++;
		put(s, 0); put(s, (uint64_t)f->size[a]); put(s, (uint64_t)b);
		put(s, w->line); put(s, w->col); put(s, w->top);
		return 1;
	}
	a = f->layout == FR_ROW ? COLS : ROWS;
	put(s, 1); put(s, (uint64_t)f->size[!a]); put(s, a == ROWS); put(s, 0);
	for (const Frame *c = f->child; c && depth; c = c->next) n += (uint64_t)put_splits(e, s, c, a, now, depth - 1);
	if (n) set(s, at + 24, n);
	else s->n = at;
	return n > 0;
}

/* the layout now into s; 0 there is nothing to keep */
static int layout(const Editor *e, Str *s)
{
	char cwd[PATH_MAX];
	uint64_t n = 0;
	s->n = 0;
	nomem = 0;
	put_name(s, getcwd(cwd, sizeof cwd) ? cwd : "");
	size_t at = s->n;
	put(s, 0);
	for (const Buf *b = e->bufs; b; b = b->next)
		if (kept(b)) {
			put_name(s, b->path ? b->full : "");
			put(s, b->path ? 0 : (uint64_t)journal_nr(b->journal));
			put_name(s, sql_name(b));
			n++;
		}
	if (!n) return 0;
	set(s, at, n);
	at = s->n;
	put(s, 0);
	put(s, n = 0);
	for (const Tab *t = e->tabs; t; t = t->next) {
		int here = t == e->tab;   /* the current one's are in e */
		size_t was = s->n;
		leaves = cur = 0;
		put(s, (uint64_t)t->key);
		put(s, (uint64_t)(here ? e->rows : t->rows)); put(s, (uint64_t)(here ? e->cols : t->cols));
		put(s, (uint64_t)(here ? e->layout : t->layout)->set); put(s, 0);
		if (put_splits(e, s, here ? e->layout : t->layout, ROWS, here ? e->win : t->win, DEPTH)) {
			set(s, was + 32, cur);
			if (here) set(s, at, n);
			n++;
		} else s->n = was;
	}
	set(s, at + 8, n);
	return 1;
}

static void drop_old(void) { while (nold) journal_close(old[--nold].j), text_free(old[nold].t), old[nold].t = NULL; }

/* Only the changed middle is appended (Layout.lean, splice_middle).  A failure
   is said by nobody: the layout is a hint, and the next change tries again. */
static void write_layout(Editor *e, int mark)
{
	static Str now;
	if (!layout(e, &now)) {
		journal_close(own.j);
		own.j = NULL;
		own.text.n = 0;
		own.mark = 0;
		if (!core_session_waits()) drop_old();   /* opened, and nothing of it is left */
		return;
	}
	if (nomem) return;
	size_t n = now.n, m = own.text.n, x = 0;
	while (x < n && x < m && now.s[x] == own.text.s[x]) x++;
	if (x == n && x == m && mark == own.mark) return;
	while (n > x && m > x && now.s[n - 1] == own.text.s[m - 1]) n--, m--;
	Text *t = NULL;
	unsigned st;
	FileId id = { 0 };
	if (!own.j && journal_nameless(JOURNAL_SESSION, 0, &own.j, &t, &st, &id)) return;
	t = text_new(own.text.s ? own.text.s : "", own.text.n);
	int r = !t || journal_base(own.j, t, VERSION | (unsigned)own.mark, &id)
	        || journal_edit(own.j, x, m - x, now.s + x, n - x, VERSION | (unsigned)mark);
	text_free(t);
	if (r) return;
	Str was = own.text;
	own.text = now;
	now = was;
	own.mark = mark;
	/* only now, or a crash in between would leave neither (Session.tla "early") */
	drop_old();
}

static void on_due(void *e)
{
	due = 0;
	write_layout(e, MARK);
}

void core_session_track(Editor *e)
{
	if (role && !due) due = !loop_timer(on_due, e, WAIT_MS);
}

void core_session_end(Editor *e, int quit)
{
	if (!role) return;
	loop_timer(on_due, e, -1);
	quitting = quit;
	if (quit && role == GUEST) journal_close(own.j), own.j = NULL;
	else write_layout(e, quit ? 0 : MARK);
}

/* ---- reading ---- */

typedef struct { const char *p; size_t n; Buf **b; uint64_t nb; } In;

/* 0 past the end */
static uint64_t get(In *in)
{
	uint64_t v = 0;
	if (in->n < sizeof v) { in->n = 0; return 0; }
	memcpy(&v, in->p, sizeof v);
	in->p += sizeof v; in->n -= sizeof v;
	return v;
}

/* a size: never 0, which a broken layout may say, nor past what can be shown */
static int get_size(In *in)
{
	uint64_t v = get(in);
	return v && v < 10000 ? (int)v : 1;
}

static void get_name(In *in, char *out)
{
	uint64_t n = get(in);
	*out = 0;
	if (n > in->n || n >= PATH_MAX) { in->n = 0; return; }
	memcpy(out, in->p, n);
	out[n] = 0;
	in->p += n; in->n -= n;
}

static const size_t NONE = SIZE_MAX;   /* the top line of a window without a text: the window goes too */

/* the splits into window w, which is split as :mksession's script does; NULL:
   there was no room for it, so they are only read past */
static void get_splits(Editor *e, In *in, Win *w, int a, int depth)
{
	uint64_t node = get(in);
	int size = get_size(in);
	if (w) w->frame->was[a] = size;
	if (!node) {
		uint64_t b = get(in), line = get(in), col = get(in), top = get(in);
		if (!w) return;
		w->frame->topline = NONE;
		if (b >= in->nb || !in->b[b]) return;
		win_enter(e, w);
		if (core_buf_enter(e, in->b[b])) return;
		core_goto(e, line, col);
		w->frame->topline = top;
		return;
	}
	a = get(in) ? ROWS : COLS;
	for (uint64_t n = get(in); n && in->n && depth; n--) {
		Win *next = NULL;
		if (w && n > 1) {
			win_enter(e, w);
			if (!core_split(e, a == COLS, 0)) next = e->win;
		}
		get_splits(e, in, w, a, depth - 1);
		w = next;
	}
}

/* the windows without a text go; the others' sizes, and only then their top
   lines, which a size moves; after the current one is entered, as 'winwidth'
   widens that */
static void get_sizes(Editor *e)
{
	for (Win *w = e->wins, *n; w; w = n) {
		n = w->next;
		if (w->frame->topline == NONE && e->wins->next) win_close(e, w);
	}
	layout_fit(e);
	for (Win *w = e->wins; w; w = w->next)
		if (w->frame->topline <= w->line) core_set_top(w, w->frame->topline);
}

/* a layout opened in tab pages after the current one, a start's first one in
   the current window; cd: in its working directory.  0 nothing of it is left */
static int open_layout(Editor *e, const char *s, size_t n, int first, int cd)
{
	In in = { s, n, NULL, 0 };
	char cwd[PATH_MAX], name[PATH_MAX], con[PATH_MAX];
	get_name(&in, cwd);
	if (cd && chdir(cwd)) {}   /* the folder is gone: where we are */
	if (!getcwd(cwd, sizeof cwd)) strcpy(cwd, "/");
	uint64_t nb = get(&in);
	if (nb > in.n || !(in.b = calloc(nb + 1, sizeof *in.b))) return 0;
	for (; in.nb < nb; in.nb++) {
		get_name(&in, name);
		int nr = (int)get(&in);
		get_name(&in, con);
		Buf *b = NULL;
		size_t k = strlen(name);
		FileId id;
		const char *rel = k ? path_rel(cwd, strlen(cwd), name, &k) : NULL;
		/* a file that is gone is not named again, unless its text was left */
		if (rel) b = core_buf_path(e, rel) || file_id(name, &id) || id.exists ? core_buf_add(e, rel) : NULL;
		else for (b = e->bufs; b && !(b->journal && nr && journal_nr(b->journal) == nr);) b = b->next;
		if (b && *con) sql_named(e, b, con);
		in.b[in.nb] = b;
	}
	uint64_t front = get(&in), nt = get(&in);
	Tab *to = NULL;
	int spare = first;   /* the current tab page is there to be used */
	for (uint64_t i = 0; i < nt && in.n; i++) {
		char key = (char)get(&in);
		int rows = get_size(&in), cols = get_size(&in);
		int even = !get(&in);
		long now = (long)get(&in);
		if (!spare && core_tabnew(e, NULL)) break;
		/* the size it had, for its splits to fit; the next draw gives it its window's */
		layout_resize(e, rows, cols);
		get_splits(e, &in, e->win, ROWS, DEPTH);
		core_win_goto(e, 'w', now + 1);
		get_sizes(e);
		e->layout->set = !even;   /* only now: the splits above need all the room */
		spare = e->wins->frame->topline == NONE;
		if (spare) continue;
		const Tab *t = e->tabs;
		while (t && t->key != key) t = t->next;
		if (!t) e->tab->key = key;
		if (i == front) to = e->tab;
	}
	if (spare && e->tabs->next) core_tabclose(e, NULL);
	if (to) core_tab_enter(e, to), get_sizes(e);
	free(in.b);
	return !spare;
}

/* ---- the start ---- */

/* one that an editor of this format left and nobody holds; one without a word
   was cut off at its first write */
static void take(void *ctx, const char *path, int n)
{
	(void)path;
	Journal *j;
	Text *t;
	unsigned st;
	FileId id;
	if (nold == SLOTS || journal_nameless(JOURNAL_SESSION, n, &j, &t, &st, &id) < 0) return;
	int empty = !t || !text_len(t);   /* no text: another editor's quit, just now */
	if (empty || (st | MARK) != (VERSION | MARK)) {
		text_free(t);
		empty ? journal_close(j) : journal_leave(j);
		return;
	}
	*(int *)ctx |= (int)(st & MARK) << nold;
	old[nold].j = j;
	old[nold++].t = t;
}

int core_session_waits(void) { return nold && old[0].t; }

/* a waiting layout's text; NULL none, or no memory */
static char *layout_read(int i, size_t *n)
{
	char *s = old[i].t ? malloc((*n = text_len(old[i].t)) + 1) : NULL;
	if (s) text_read(old[i].t, 0, s, *n);
	return s;
}

/* A journal has the file's real name: lower case on Windows, a link's file on
   Linux.  Opened under that, its text was in a buffer beside the one the
   layout names, whose window showed the file as on disk (review of PR 402) */
const char *session_name(const char *real, char *out)
{
	char r[PATH_MAX];
	for (int i = 0; i < nold; i++) {
		In in = { 0 };
		char *s = layout_read(i, &in.n);
		if (!(in.p = s)) continue;
		get_name(&in, r);
		for (uint64_t nb = get(&in); nb && in.n; nb--) {
			get_name(&in, out);
			if (*out && !file_real(out, r) && !strcmp(r, real)) { free(s); return out; }
			get(&in);
			get_name(&in, r);
		}
		free(s);
	}
	return real;
}

void core_session_open(Editor *e)
{
	Buf *start = e->buf;
	int cd = 1, any = 0;
	/* a file open under a name from the folder we are in keeps it */
	for (const Buf *b = e->bufs; b; b = b->next) cd &= !b->path;
	/* the texts first: the layout finds them open, or does not name them */
	char m[sizeof e->msg];
	int n = core_left(e, 1);
	strcpy(m, e->msg);   /* each file read says its own */
	for (int i = 0; i < nold; i++) {
		if (!old[i].t) continue;
		size_t k;
		char *s = layout_read(i, &k);
		if (s) any |= open_layout(e, s, k, !any, cd && !any);
		free(s);
		text_free(old[i].t);
		old[i].t = NULL;
	}
	if (any && start->text && !start->path && !start->journal && !core_buf_nwindows(e, start)) core_buf_delete(e, start->nr, 0);
	if (n) strcpy(e->msg, m);
	else if (any) core_msg(e, "The last session is open again (SPC , lists its files)");
}

void core_session_start(Editor *e, int whole)
{
	int marks = 0, n = 0;
	role = whole ? WHOLE : GUEST;
	if (!whole) return;
	journal_left(JOURNAL_SESSION, take, &marks);
	if (!marks) return;
	/* the unmarked wait for another start; the marks go before anything is
	   opened, so what crashes its reader is opened unasked once */
	for (int i = 0; i < nold; i++)
		if (marks >> i & 1 && !journal_edit(old[i].j, 0, 0, "", 0, VERSION)) old[n++] = old[i];
		else journal_leave(old[i].j), text_free(old[i].t);
	nold = n;
	if (n) core_session_open(e);
}
