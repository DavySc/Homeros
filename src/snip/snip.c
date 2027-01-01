/* Snippets (snip.h).  The session copies Neovim 0.12's
   runtime/lua/vim/snippet.lua: its stops are extmarks that every change
   moves with the gravities Tabstop:set_gravity() gives (snip_edit, as
   marktree_splice()), the jumps (Session:get_dest_index), the selection
   (select_tabstop), the mirrors (the TextChanged autocmds) and when it ends
   (the CursorMoved and ModeChanged autocmds).  The body grammar is VS
   Code's, the one Davy's catalogue is written in: Neovim's
   (lsp/_snippet_grammar.lua) refuses a placeholder holding text and a
   stop, and a '$' that starts nothing, which VS Code takes.  The popup
   follows Davy's nvim-cmp setup (my-nvim lua/config/core/completion.lua). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "core.h"
#include "loop.h"
#include "lsp.h"
#include "file.h"
#include "match.h"
#include "scope.h"
#include "snip.h"
#include "sql.h"
#include "str.h"
#include "uni.h"

/* head: the catalogue's "## " heading above it, the snippet's group */
typedef struct { char *name, *desc, *body; const char *head; } Snip;
static char *cat;              /* the catalogue's bytes, cut into Snips in place */
static Snip *sn;
static PumItem *items;         /* the popup's, best first */
static int nsn;
static Match m;

/* An extmark: a position and its gravity (right: text inserted at it goes
   before it). */
typedef struct { size_t at; int right; } Mark_;
/* A tab stop: idx 0 is the end; place is its node's number among the
   body's top-level nodes (M.expand()'s placement); up is the slot of the
   stop or copy it is in, -1 none; table: tables were offered there.  They
   are asked in the order of idx: number g, or repeat g's c-th copy and
   number g + i in that.  A copy of a repeat ${g*join:text} is one too, idx
   -KEY(g, c, 0), rep its place in S.rep (the line's indent and a NUL, then
   "g*join:text"); GONE: taken out. */
#define KEY(g, c, i) ((Key)(g) << 32 | (c) << 8 | (i))
#define GRP(k) ((int)((k) >> 32))
#define COPY(k) ((k) >> 8 & 0xffffff)
enum { GONE = -1 };
typedef long long Key;
typedef struct { Key idx; int place, up, table; size_t rep; Mark_ a, z; } Stop;
static struct {
	Editor *e;
	Buf *b;                    /* NULL: no snippet active */
	int nr;                    /* b's number: a buffer freed and made again at b is another */
	Stop *s;
	int n, cur;                /* cur: the active stop's slot */
	Mark_ ra, rz;              /* the whole snippet */
	size_t line, col;          /* the cursor CursorMoved last saw */
	/* b's changedtick, and its values when TextChangedI and TextChanged
	   last ran (b_last_changedtick_i, b_last_changedtick) */
	unsigned tick, ti, tn;
	int syncing;               /* sync() is writing a mirror */
	Str rep;                   /* the repeats, for one more copy */
	int place;                 /* the next number for a place */
} S;
/* Visual mode is Select mode: a placeholder was selected, and Select mode
   outlives the snippet, as Vim's mode does */
static int sel;

static void catalogue(char *f, size_t n) { file_stdpath(f, n, 2, "/snippets/sql.md"); }

/* Reads the catalogue, again when its file is another than last read */
static void load(void)
{
	static FileId id;   /* at first none, as a missing file's */
	char f[4096];
	size_t n;
	FileId now;
	catalogue(f, sizeof f);
	if (file_id(f, &now) || file_same(&id, &now)) return;   /* one that cannot be looked at: the last list stays */
	free(cat), free(sn);
	cat = NULL, sn = NULL, nsn = 0;
	if (file_load(f, &cat, &n, &id)) return;
	file_eol(cat, &n);
	char *c = realloc(cat, n + 1);
	if (!c) { free(cat); cat = NULL; return; }
	cat = c;
	cat[n] = 0;
	int k = 0;
	for (char *p = cat; (p = strstr(p, "```sql\n")); p++) k++;
	if (!(sn = malloc(k * sizeof *sn))) return;
	const char *head = "";
	for (char *p = cat, *q; (q = strstr(p, "```sql\n-- ")); ) {
		for (char *h = p; (h = strstr(h, "\n## ")) && h < q; h++) head = h + 4;
		Snip *s = &sn[nsn];
		s->head = head;
		s->name = p = q + 10;
		char *nl = strchr(p, '\n'), *end = nl ? strstr(nl, "\n```") : NULL;
		if (!end) break;
		char *colon = strstr(p, " : ");
		if (colon > nl) colon = NULL;
		s->desc = colon ? colon + 3 : nl;
		*(colon ? colon : nl) = 0;
		*nl = 0;
		s->body = nl + 1;
		*end = 0;   /* the body without its last newline, as vim.snippet takes one */
		p = end + 4;
		nsn++;
	}
}

/* b's file name ends in x (".sql", ".lean") */
static int ext(const Buf *b, const char *x)
{
	size_t n = b->path ? strlen(b->path) : 0, k = strlen(x);
	return n > k && !memcmp(b->path + n - k, x, k);
}

static size_t cursor(Editor *e) { return core_line_start(e, e->win->line) + e->win->col; }

static void set_cursor(Editor *e, size_t pos)
{
	e->win->line = text_line_of(e->buf->text, pos);
	e->win->col = pos - core_line_start(e, e->win->line);
}

static void stop(void)
{
	free(S.s), str_free(&S.rep);
	memset(&S, 0, sizeof S);
}

static void splice(Mark_ *k, size_t pos, size_t ndel, size_t nins) { k->at = text_follow(k->at, k->right, pos, ndel, nins); }

/* The file's index (scope.h) is made when a word starts in a buffer
   without one, and again when typing pauses (HOLD ms after the last
   change, Neovim's CursorHold with a shorter 'updatetime'), so the reading
   stays off the keys: keys while typing come faster than HOLD, and one
   after a pause rarely lands in it.  Until then snip_edit moves its
   statements as extmarks, and a word's statement is read again when the
   word starts. */
#define HOLD 1000
static Editor *E;   /* snip_key's, for the timer (one, as main.c's) */
static void idle(void *ctx);

static void track(const Buf *b, const Text *t, size_t p, size_t l, const char *s, size_t m);

void snip_edit(const Buf *b, const Text *t, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	track(b, t, pos, ndel, ins, nins);
	int had = scope_edit(b, pos, ndel, nins);
	if (E && ext(b, ".sql")) loop_timer(idle, NULL, had ? HOLD : 0);   /* a buffer without it: at once, off the key */
	if (!S.b || b != S.b) return;
	/* a join reaches the core as its lines rewritten (keys' do_join());
	   Neovim splices extmarks over the line break it takes out alone.  A
	   mirror is spliced whole, as nvim_buf_set_text() does. */
	size_t k = 0, d = ndel, n = nins;
	char c;
	while (d && n && text_read(t, pos + k, &c, 1) == 1 && c == ins[k]) k++, d--, n--;
	while (d && n && text_read(t, pos + k + d - 1, &c, 1) == 1 && c == ins[k + n - 1]) d--, n--;
	if (!S.syncing && !n) pos += k, ndel = d, nins = 0;
	/* Enter at the end of a line reaches the core as a line put in after
	   its break (keys' open_line()); Neovim's open_line() splices extmarks
	   at the break itself, the same text one byte earlier */
	if (!ndel && nins && ins[nins - 1] == '\n' && pos && text_read(t, pos - 1, &c, 1) == 1 && c == '\n') pos--;
	for (int j = 0; j < S.n; j++) splice(&S.s[j].a, pos, ndel, nins), splice(&S.s[j].z, pos, ndel, nins);
	splice(&S.ra, pos, ndel, nins);
	splice(&S.rz, pos, ndel, nins);
	S.tick++;
	/* changed_common(): a change over the cursor's line makes the next
	   check run CursorMoved even if the cursor is where it last ran */
	size_t l = text_line_of(t, pos), le = text_line_of(t, pos + ndel) + 1, cl = S.e->win->line;
	long x = -(long)(le - 1 - l);
	for (size_t i = 0; i < nins; i++) x += ins[i] == '\n';
	if (l <= cl && le + (size_t)(x < 0 ? -x : x) > cl) S.line = (size_t)-1;
}

/* Session:set_gravity(): the stops of the number jumped to grow with what
   is typed at either edge; one that a run of other stops leads up to with
   no text between stays put (lock), the rest move on (shift).  What such a
   stop is in grows with it. */
static void set_gravity(Key idx)
{
	for (int j = 0; j < S.n; j++) {
		Stop *t = &S.s[j];
		int lock = 0;
		for (int p = t->place + 1, more = 1; more && !lock; p++) {
			more = 0;
			for (int i = 0; i < S.n; i++)
				if (S.s[i].place == p) lock |= S.s[i].idx == idx, more = 1;
		}
		t->a.right = t->z.right = !lock;
	}
	for (int j = 0; j < S.n; j++)
		for (int i = S.s[j].idx == idx ? j : -1; i >= 0; i = S.s[i].up) S.s[i].a.right = 0, S.s[i].z.right = 1;
}

/* Tabstop:set_text(): the text of stop cur goes to each of its mirrors */
static void mirror(Editor *e, int cur)
{
	Stop c = S.s[cur];
	size_t n = c.z.at - c.a.at;
	char *t = malloc(n + 1);
	if (!t) return;
	text_read(e->buf->text, c.a.at, t, n);
	for (int j = 0; j < S.n; j++) {
		Stop *o = &S.s[j];
		if (j == cur || o->idx != c.idx) continue;
		size_t a = o->a.at, z = o->z.at, at = cursor(e);
		S.syncing = 1;
		int r = core_edit(e, a, z - a, t, n);
		S.syncing = 0;
		if (r) break;
		/* nvim_buf_set_text()'s fix_cursor_cols(): a cursor after the text
		   moves with it, one inside it keeps its line and
		   column, but goes no further than its end */
		if (at > z) set_cursor(e, at - (z - a) + n);
		else if (at > a) {
			core_clamp(e);
			if (cursor(e) > a + n) set_cursor(e, a + n);
		}
	}
	free(t);
}

/* The TextChanged autocmds: a snippet whose text is all gone ends; the
   active stop's mirrors follow it, then those of the blanks it is in (a
   snippet put in one) */
static void sync(Editor *e)
{
	if (S.ra.at == S.rz.at || S.rz.at > text_len(e->buf->text)) { stop(); return; }
	mirror(e, S.cur);
	for (int i = S.s[S.cur].up; i >= 0; i = S.s[i].up)
		if (S.s[i].idx > 0) set_gravity(S.s[i].idx), mirror(e, i), set_gravity(S.s[S.cur].idx);
}

/* select_tabstop(): an empty stop, or the end, is typed at in Insert mode;
   a placeholder is selected, the cursor at its start. */
static void select_stop(Editor *e, Stop *t)
{
	int ins = e->mode == MODE_INSERT;
	/* the cursor moves before the keys run (they are typeahead): Esc leaves
	   Insert mode on the stop's line, and an autoindent left behind stays */
	set_cursor(e, t->a.at);
	if (t->idx == 0 || t->a.at == t->z.at) {
		if (!ins) {
			keys_feed(e, KEY_ESC, 0);
			set_cursor(e, t->a.at);
			size_t len = core_line_len(e, e->win->line);
			int append = len && e->win->col >= len;   /* startinsert! at the end of the line */
			if (append) e->win->col = len - 1;
			keys_feed(e, append ? 'a' : 'i', 0);
		}
		return;
	}
	if (ins || e->ks.visual) keys_feed(e, KEY_ESC, 0);
	set_cursor(e, t->a.at);
	keys_feed(e, 'v', 0);
	/* move_cursor_to() the end: its last character, or the start of its
	   line when it ends at one (that line's first character is selected) */
	unsigned char b[4];
	size_t k = t->z.at - t->a.at < 4 ? t->z.at - t->a.at : 4;
	text_read(e->buf->text, t->z.at - k, (char *)b, k);
	set_cursor(e, !k || b[k - 1] == '\n' ? t->z.at : t->z.at - k + uni_prev(b, k, k));
	keys_feed(e, 'o', 0);
	sel = 1;
}

static void show(Editor *e);

/* M.jump() from stop number cur: 1 when it moved, 0 when there is nowhere
   to go that way. */
static int jump(Editor *e, int dir, Key cur)
{
	Key dest = -1;
	for (int j = 0; j < S.n; j++) {
		Key i = S.s[j].idx;
		if (i > 0 && (dir > 0 ? i > cur && (dest < 0 || i < dest) : i < cur && i > dest)) dest = i;
	}
	if (dest < 0 && dir < 0) return 0;
	if (dest < 0) dest = 0;
	int best = -1;
	for (int j = 0; j < S.n; j++)
		if (S.s[j].idx == dest && (best < 0 || S.s[j].a.at < S.s[best].a.at)) best = j;
	S.cur = best;
	sel = 0;
	set_gravity(dest);
	/* the TextChanged(I) that follows select_tabstop()'s keys, run before
	   them: they are typeahead, which never syncs undo (gotchars()), so its
	   mirror writes join the open undo step, as keys_feed() would not */
	Stop *t = &S.s[best];
	unsigned *seen = !dest || t->a.at == t->z.at ? &S.ti : &S.tn;
	if (*seen != S.tick) sync(e), *seen = S.tick;
	if (!S.b) return 1;
	select_stop(e, &S.s[best]);
	if (dest == 0) stop();
	else S.line = e->win->line, S.col = e->win->col, show(e);
	return 1;
}

/* After a key typed in mode ins (1 Insert), the autocmds in Neovim's
   order: CursorMoved in Insert and select mode ends the snippet when the
   cursor left it or is on no stop but the end; TextChangedI, or TextChanged
   outside Insert mode, sets the mirrors when the text changed since it last
   ran; ModeChanged to Normal mode ends the snippet.  None runs while keys
   are pending (char_avail()). */
static void after(Editor *e, int ins)
{
	int now = e->mode == MODE_INSERT, vis = sel && e->ks.visual;
	if (ins && !now && S.ti == S.tick) S.tn = S.tick;   /* the end of edit() */
	if ((now || vis) && (e->win->line != S.line || e->win->col != S.col)) {
		size_t at = cursor(e);
		int on = 0;
		S.line = e->win->line, S.col = e->win->col;
		for (int j = 0; j < S.n; j++) on |= S.s[j].idx > 0 && S.s[j].a.at <= at && at <= S.s[j].z.at;
		if (at < S.ra.at || at > S.rz.at || !on) { stop(); return; }
	}
	unsigned *seen = now ? &S.ti : &S.tn;
	if (*seen != S.tick) sync(e);
	if (!S.b) return;
	*seen = S.tick;
	if (!now && !vis) stop();
}

/* sel: the Visual selection a surround puts at $0, its first line's
   indent base blanks wide.  up: the slot of what is being read; key: the
   copy (KEY(g, c, 0)) being read, name: what its g is, NULL its placeholder. */
typedef struct { char *s; size_t n, cap; Stop *st; int nst, cap_st, place, up; Key max, key; const char *sel, *name; size_t nsel, base; } Out;

/* n bytes of s at byte at of o's text */
static int put_at(Out *o, size_t at, const char *s, size_t n)
{
	if (o->n + n > o->cap || !o->s) {
		size_t c = (o->n + n) * 2 + 16;
		char *p = realloc(o->s, c);
		if (!p) return -1;
		o->s = p;
		o->cap = c;
	}
	memmove(o->s + at + n, o->s + at, o->n - at);
	if (n) memcpy(o->s + at, s, n);
	o->n += n;
	return 0;
}

static int put(Out *o, const char *s, size_t n) { return put_at(o, o->n, s, n); }

static int add(Out *o, Key idx, size_t a, int top)
{
	if (o->nst == o->cap_st) {
		int c = o->cap_st * 2 + 8;
		Stop *p = realloc(o->st, c * sizeof *p);
		if (!p) return -1;
		o->st = p;
		o->cap_st = c;
	}
	/* Tabstop.new(): right gravity at the start, left at the end; a stop
	   inside a placeholder (VS Code's, not Neovim's) is next to nothing */
	o->st[o->nst] = (Stop){ idx, top ? ++o->place : -2, o->up, 0, 0, { a, 1 }, { a, 0 } };
	if (idx > o->max) o->max = idx;
	return o->nst++;
}

/* The selection as stop k's text ($0, VS Code's TM_SELECTED_TEXT, SSMS's
   surround with): each line after the first loses the first line's indent
   and is indented as the line the stop is on (VS Code's adjustWhitespace) */
static int put_sel(Out *o, int k)
{
	size_t i = o->n, w = 0;
	while (i && o->s[i - 1] != '\n') i--;
	char ind[256];
	while (i + w < o->n && w < sizeof ind && memchr(" \t", o->s[i + w], 2)) ind[w] = o->s[i + w], w++;
	for (size_t j = 0; j < o->nsel; j++) {
		for (size_t b = 0; j && b < o->base && j < o->nsel && memchr(" \t", o->sel[j], 2); b++) j++;
		size_t z = j;
		while (z < o->nsel && o->sel[z] != '\n') z++;
		if (put(o, o->sel + j, z - j) || (z < o->nsel && (put(o, "\n", 1) || put(o, ind, w)))) return -1;
		j = z;
	}
	o->st[k].z.at = o->n;
	return 0;
}

static int digit(char c) { return c >= '0' && c <= '9'; }
static int alpha(char c) { return c == '_' || ((c | 32) >= 'a' && (c | 32) <= 'z'); }

/* The body from *p into o, each line after the first indented as the
   cursor line (ind) and a Tab as 4 spaces (append_to_snippet(), with
   FEATURES.md's expandtab and shiftwidth 4), up to the '}' that closes a
   placeholder (braced 1) or a repeat's text (2).  A run of text is one node, as each stop is,
   counted at the top level only, as Neovim numbers the placements.
   -1 out of memory. */
static int parse(Out *o, const char **p, const char *ind, size_t nind, int braced)
{
	int text = 0;   /* inside a text node */
	for (const char *s = *p; *s; *p = s) {
		const char *q = s + 1;
		int r = 0;
		if (braced && *s == '}') { *p = s + 1; return 0; }
		if (*s == '$' && (digit(*q) || (*q == '{' && digit(q[1])))) {
			/* $1, ${1}, ${1:placeholder}, and our own ${1*join:text}: the text
			   once for each name given to 1, a number under it in there the
			   one outside */
			const char *d = *q == '{' ? q + 1 : q, *x;
			int i = 0, g = GRP(o->key), up = o->up;
			while (digit(*d) && i < 10000) i = i * 10 + (*d++ - '0');
			int own = g && i >= g && i - g < 256;
			if (*q == '{' && *d == '*' && !g && i && (x = strchr(d, ':'))) {
				int k = add(o, -KEY(i, 1, 0), o->n, braced != 1);
				if (k < 0) return -1;
				o->st[k].rep = S.rep.n, o->up = k, o->key = KEY(i, 1, 0), d = x + 1;
				if (str_add(&S.rep, ind, nind) || str_add(&S.rep, "", 1) || str_addz(&S.rep, s + 2) || str_add(&S.rep, "", 1)) return -1;
				if (parse(o, &d, ind, nind, 2)) return -1;
				o->up = up, o->key = 0, o->st[k].z.at = o->n;
				s = d;
				text = 0;
				continue;
			}
			if (*q != '{' || *d == ':' || *d == '}') {
				int k = add(o, !i ? 0 : own ? o->key | (i - g) : KEY(i, 0, 0), o->n, braced != 1);
				if (k < 0) return -1;
				if (*q == '{' && *d++ == ':') {
					o->up = k;
					if (parse(o, &d, ind, nind, 1)) return -1;
					o->up = up, o->st[k].z.at = o->n;
				} else if (!i && o->sel && put_sel(o, k)) return -1;
				if (o->name && own && i == g) {
					o->n = o->st[k].a.at;
					for (int j = k + 1; j < o->nst; j++) o->st[j].a.at = o->st[j].z.at = o->n;
					if (put(o, o->name, strlen(o->name))) return -1;
					o->st[k].z.at = o->n;
				}
				s = d;
				text = 0;
				continue;
			}
		} else if (*s == '$' && (alpha(*q) || (*q == '{' && alpha(q[1])))) {
			/* a variable; none is known, so its name becomes a new stop
			   (Neovim and VS Code), any default dropped */
			const char *d = *q == '{' ? q + 1 : q, *nm = d;
			while (alpha(*d) || digit(*d)) d++;
			size_t nn = (size_t)(d - nm);
			for (int depth = *q == '{'; *d && depth; d++) depth += (*d == '{') - (*d == '}');
			int k = add(o, KEY(GRP(o->max) + 1, 0, 0), o->n, braced != 1);
			if (k < 0 || put(o, nm, nn)) return -1;
			o->st[k].z.at = o->n;
			s = d;
			text = 0;
			continue;
		}
		if (!text) o->place += braced != 1, text = 1;
		if (*s == '\\' && s[1] && strchr("$}\\", s[1])) r = put(o, s + 1, 1), s += 2;
		else if (*s == '\n') r = put(o, "\n", 1) || put(o, ind, nind), s++;
		else if (*s == '\t') r = put(o, "    ", 4), s++;
		else r = put(o, s, 1), s++;
		if (r) return -1;
	}
	return 0;
}

/* the blanks that start line l (core_first_nonblank() backs up onto the
   last of a blank line's outside Insert mode) */
static size_t indent(Editor *e, size_t l)
{
	size_t n, i = 0;
	const unsigned char *s = core_line(e, l, &n);
	while (i < n && memchr(" \t", s[i], 2)) i++;
	return i;
}

/* stop i of v is p, or in it */
static int in(const Stop *v, int i, int p)
{
	while (i >= 0 && i != p) i = v[i].up;
	return i >= 0;
}

/* each bare stop shows its number's placeholder: the stops after it move
   on and a stop around it grows */
static int fill(Out *o)
{
	for (int j = 0; j < o->nst; j++) {
		Stop *t = &o->st[j];
		for (int i = 0; t->idx >= 0 && t->a.at == t->z.at && i < o->nst; i++) {
			Stop *ph = &o->st[i];
			if (ph->idx != t->idx) continue;
			size_t n = ph->z.at - ph->a.at, at = t->a.at;
			char *c = malloc(n);
			int r = !c || (memcpy(c, o->s + ph->a.at, n), put_at(o, at, c, n));
			free(c);
			if (r) return -1;
			for (int k = 0; k < o->nst; k++) {
				Stop *u = &o->st[k];
				int on = k > j;   /* after it in the body, or in it */
				u->z.at += u->z.at > at || (u->z.at == at && on) || in(o->st, j, k) ? n : 0;
				u->a.at += u->a.at > at || (u->a.at == at && on) ? n : 0;
			}
		}
	}
	return 0;
}

/* o's stops are S's, its text now at byte at, in stop up */
static int take(Out *o, size_t at, int up)
{
	Stop *v = realloc(S.s, (size_t)(S.n + o->nst) * sizeof *v);
	for (int j = 0; v && j < o->nst; j++) {
		Stop *t = &v[S.n + j];
		*t = o->st[j];
		t->a.at += at, t->z.at += at, t->up = t->up < 0 ? up : t->up + S.n;
		if (t->place > 0) t->place += S.place;
	}
	if (v) S.s = v, S.n += o->nst, S.place += o->place + 1;   /* next to nothing before */
	free(o->s), free(o->st);
	return v ? 0 : -1;
}

/* a snippet of e's buffer, its text bytes [a, z) */
static void begin(Editor *e, size_t a, size_t z)
{
	S.e = e;
	S.b = e->buf;
	S.nr = e->buf->nr;
	S.ra = (Mark_){ a, 0 };
	S.rz = (Mark_){ z, 1 };
}

void snip_name(Editor *e, const size_t *at, int n, size_t len)
{
	Out o = { .up = -1 };
	size_t a = at[0], z = a;
	stop();
	for (int i = 0; i < n; i++) {
		int k = add(&o, KEY(1, 0, 0), at[i], 1);
		if (k >= 0) o.st[k].z.at += len;
		if (at[i] < a) a = at[i];
		if (at[i] + len > z) z = at[i] + len;
	}
	if (add(&o, 0, z, 1) < 0) { free(o.st); return; }
	begin(e, a, z);
	if (take(&o, 0, -1)) { stop(); return; }
	jump(e, 1, 0);
}

/* M.expand(): the snippet replaces bytes [a, z) (the word typed, or the
   selection sel that goes to $0).  In the blank being filled of another it
   goes on inside that one: its numbers, its end last, come between the
   blank's and the next (Neovim's ends the outer). */
static int expand(Editor *e, const char *body, size_t a, size_t z, const char *sel, size_t nsel)
{
	Stop c = { 0 };
	int cur = -1;
	if (S.b == e->buf) c = S.s[S.cur];
	Out o = { .sel = sel, .nsel = nsel, .base = indent(e, e->win->line), .up = -1 };
	if (c.idx && c.a.at <= a && z <= c.z.at) cur = S.cur;
	else stop();
	const unsigned char *l = core_line(e, e->win->line, &(size_t){ 0 });
	size_t nind = o.base;
	char ind[256];
	if (nind > sizeof ind) nind = sizeof ind;
	memcpy(ind, l, nind);
	const char *p = body;
	int r = parse(&o, &p, ind, nind, 0) || put(&o, "", 0) || fill(&o), has0 = 0, g = cur < 0 ? 0 : GRP(c.idx), m = GRP(o.max) + 1;
	for (int j = 0; j < o.nst; j++) has0 |= !o.st[j].idx;
	if (!r && !has0) {
		int k = add(&o, 0, o.n, 1);
		r = k < 0 || (sel && put_sel(&o, k));
	}
	if (r || core_edit(e, a, z - a, o.s, o.n)) { free(o.s); free(o.st); return -1; }
	if (cur >= 0) {
		for (int j = 0; j < S.n; j++) {
			Key *x = &S.s[j].idx;
			if (GRP(llabs(*x)) > g) *x += *x > 0 ? KEY(m, 0, 0) : -KEY(m, 0, 0);
		}
		for (int j = 0; j < o.nst; j++) {
			Key *x = &o.st[j].idx;
			*x = !*x ? KEY(g + m, 0, 1) : *x + (*x > 0 ? KEY(g, 0, 0) : -KEY(g, 0, 0));
		}
	} else {
		begin(e, a, a + o.n);
		S.tick = 1;   /* the expansion, which neither autocmd has seen */
	}
	set_cursor(e, a + o.n);
	if (take(&o, a, cur)) { stop(); return -1; }
	jump(e, 1, KEY(g + 1, 0, 0) - 1);   /* Session.new() starts before the first stop */
	return 0;
}

/* One more copy of the repeat key is a copy of, after its last, with name in
   it.  Its key, 0 none. */
static Key grow(Editor *e, Key key, const char *name)
{
	Key last = 0;
	int n = S.n;
	for (int i = 0; i < n; i++) if (S.s[i].idx < GONE && GRP(-S.s[i].idx) == GRP(key) && -S.s[i].idx > last) last = -S.s[i].idx;
	if (!last) return 0;
	for (int i = 0; i < n; i++) {
		if (S.s[i].idx != -last) continue;
		const char *ind = S.rep.s + S.s[i].rep, *p = ind + strlen(ind) + 1;
		size_t ni = strlen(ind), at = S.s[i].z.at;
		Out o = { .up = -1, .key = KEY(atoi(p), 1, 0), .name = name };
		int r = 0;
		for (p = strchr(p, '*') + 1; !r && *p != ':'; p++)
			if (*p == '\\' && p[1] == 'n') r = put(&o, "\n", 1) || put(&o, ind, ni), p++;
			else r = put(&o, p, 1);
		int k = r ? -1 : add(&o, 0, o.n, 1);
		if (k >= 0) o.up = k, o.st[k].rep = S.s[i].rep, p++, r = parse(&o, &p, ind, ni, 2) || fill(&o), o.st[k].z.at = o.n;
		/* the last copy's stops, in their order, but one copy on */
		for (int j = 0; j < o.nst; j++) {
			Key x = S.s[i + j].idx;
			o.st[j].idx = x + (x < 0 ? -KEY(0, 1, 0) : COPY(x) ? KEY(0, 1, 0) : 0);
		}
		/* what is in the last copy or before it stays, what it is in grows */
		for (int j = 0; j < S.n; j++) S.s[j].a.right = S.s[j].z.right = !in(S.s, j, i) && S.s[j].a.at >= at;
		for (int j = S.s[i].up; j >= 0; j = S.s[j].up) S.s[j].z.right = 1;
		if (r || k < 0 || core_edit(e, at, 0, o.s, o.n)) { free(o.s), free(o.st); return 0; }
		if (take(&o, at, S.s[i].up)) return 0;
		/* a number from outside the repeat has its text here too */
		for (int j = i; j < i + o.nst; j++) if (S.s[j].idx > 0 && !COPY(S.s[j].idx)) set_gravity(S.s[j].idx), mirror(e, j);
	}
	return last + KEY(0, 1, 0);
}

/* The copy key goes, with the join before it, or after the first one */
static void less(Editor *e, Key key)
{
	for (int i = 0; i < S.n; i++) {
		Stop *t = &S.s[i], *b = NULL, *n = NULL;
		if (t->idx != -key) continue;
		for (int j = 0; j < S.n; j++) {
			Stop *u = &S.s[j];
			if (u->idx >= GONE || u->rep != t->rep) continue;
			if (u->idx > t->idx && (!b || u->idx < b->idx)) b = u;
			if (u->idx < t->idx && (!n || u->idx > n->idx)) n = u;
		}
		size_t a = b ? b->z.at : t->a.at, z = !b && n ? n->a.at : t->z.at;
		core_edit(e, a, z - a, "", 0);
		for (int j = 0; j < S.n; j++) if (in(S.s, j, i)) S.s[j].idx = GONE;
	}
}

/* Tab, and Enter on a name: the next blank.  One of a repeat left empty
   goes, with its copy's text. */
static int go(Editor *e, int dir)
{
	Stop t = S.s[S.cur];
	if (dir > 0 && t.a.at == t.z.at) less(e, t.idx);
	return jump(e, dir, t.idx);
}

/* Davy's file names, <prefix>_<group>_<name>.sql: the first word that
   names a group, as a word of the catalogue's headings ("proc" files get
   the shared helpers); NULL for none */
static const char *group(const Buf *b)
{
	static const char *const g[] = { "layout", "default", "context", "badge", "task", "trigger", "handler", "process", "proc" };
	const char *p = b->path ? b->path : "", *w;
	for (const char *q = p; *q; q++) if (*q == '/' || *q == '\\') p = q + 1;
	for (w = p; *w; w += *w == '_') {
		size_t n = strcspn(w, "_.");
		for (size_t i = 0; i < sizeof g / sizeof *g; i++)
			if (n == strlen(g[i]) && !strncmp(w, g[i], n)) return i == 8 ? "helpers" : g[i];
		w += n;
		if (*w == '.') break;
	}
	return NULL;
}

/* 1 when heading h, up to its '(' or line end, has the word w */
static int heading_has(const char *h, const char *w)
{
	size_t n = strlen(w);
	for (const char *p = h; *p && *p != '(' && *p != '\n'; p++)
		if ((p == h || !alpha(p[-1])) && !strncasecmp(p, w, n) && !alpha(p[n])) return 1;
	return 0;
}

/* A candidate of the popup, its word as an offset into pool (of: an LSP
   item's index).  pri: the lower first, before the score: in the popup T-SQL's words that are neither
   reserved nor functions at 1, snippets after the rest (3), as
   blink.cmp's score_offset puts them after the server's items, and a
   snippet of the file's group (Davy's file names) before the others. */
typedef struct { size_t w, of; const char *kind, *menu; int pri; } Cand;
static Str pool, cands;
static int *pick, *score, npick, pickcap;
static struct { Buf *b; int nr, ok; size_t line, col; } W;   /* the word cands are for, ok: a popup, 2 show()'s */
#define CAND(v, i) (((Cand *)(v).s)[i])
#define NCAND(v) ((int)((v).n / sizeof(Cand)))

static int word(int c) { return c < 128 && (alpha((char)c) || digit((char)c) || c == '-' || c == '@' || c == '#'); }

/* the start of the word before the cursor, *l its line: T-SQL's (word(),
   from a letter, @ or #), else cmp's keyword (\h\w*) */
static size_t word_start(Editor *e, const unsigned char **l, int sql)
{
	size_t len, col = e->win->col, a = col;
	*l = core_line(e, e->win->line, &len);
	while (a && (sql ? word((*l)[a - 1]) : alpha((char)(*l)[a - 1]) || digit((char)(*l)[a - 1]))) a--;
	while (a < col && !alpha((char)(*l)[a]) && !(sql && ((*l)[a] == '@' || (*l)[a] == '#'))) a++;
	return a;
}

/* whether the cands are not for the word from a (W) */
static int fresh(const Editor *e, size_t a)
{
	return W.ok == 2 || W.b != e->buf || W.nr != e->buf->nr || W.line != e->win->line || W.col != a;
}

/* n bytes of w into the pool, NUL-terminated: their offset, or -1 */
static size_t intern(const char *w, size_t n)
{
	size_t at = pool.n;
	return str_add(&pool, w, n) || str_add(&pool, "", 1) ? (size_t)-1 : at;
}

static void cand(Str *to, const char *w, size_t n, size_t of, const char *kind, const char *menu, int pri)
{
	Cand c = { intern(w, n), of, kind, menu, pri };
	if (c.w != (size_t)-1) str_add(to, (const char *)&c, sizeof c);
}

/* nvim-cmp's matcher (matcher.lua, disallow_partial_fuzzy_matching on):
   the query is runs of w's characters, each starting a word part (after a
   character that is no letter or digit, or a capital after a small one).
   The score is the pickers' (match.c). */
static int parts(const char *q, size_t n, const char *w)
{
	size_t j = 0;
	for (const char *p = w; *p && j < n; p++) {
		int start = p == w || !(alpha(p[-1]) || digit(p[-1])) || (p[-1] != '_' && (*p | 32) != *p && (p[-1] | 32) == p[-1]);
		if (!start || (*p | 32) != (q[j] | 32)) continue;
		while (*p && j < n && (*p | 32) == (q[j] | 32)) p++, j++;
		p--;
	}
	return j == n;
}

static const char *qs;           /* the query rank() sorts for */
static size_t nqs;
static int given;               /* 1: the popup with nothing typed, in the given order (a table's columns); 2: a server's, by sortText */

/* [x] and "x" match as x does */
static const char *inner(const char *w) { return w + (*w == '[' || *w == '"'); }
static int exact(const char *w)
{
	const char *x = inner(w);
	return nqs && !strncasecmp(x, qs, nqs) && (!x[nqs] || (x > w && !x[nqs + 1]));
}

static const LspItem *lv;        /* the server's items, kept until its next answer */
static int lsp_on(const Buf *b) { return b->lsp && !ext(b, ".sql"); }

/* nvim-cmp's default comparators (exact, score, sort_text, length, order),
   pri before the score.  Its recently_used, locality and kind, between the
   score and sort_text, are left out: they would put their guess before
   clangd's (Davy, 2027-01-01, the CLion plan).  sort_text differs from cmp's
   twice, for clangd's own order, whose sortText ends in the name: an item
   without one goes by its label (LSP's rule; cmp skips the step unless both
   have one), so length is only for ours, and bytes are compared (cmp:
   vim.stricmp, without regard to case). */
static int by_rank(const void *x, const void *y)
{
	int i = *(const int *)x, j = *(const int *)y;
	const Cand *a = &CAND(cands, i), *b = &CAND(cands, j);
	int ea = exact(pool.s + a->w), eb = exact(pool.s + b->w);
	if (ea != eb) return eb - ea;
	if (a->pri != b->pri) return a->pri - b->pri;
	if (score[i] != score[j]) return score[j] > score[i] ? 1 : -1;
	int s = given == 2 ? strcmp(lv[a->of].sort, lv[b->of].sort) : 0;
	if (given) return s ? s : i - j;
	size_t la = strlen(pool.s + a->w), lb = strlen(pool.s + b->w);
	return la != lb ? la < lb ? -1 : 1 : i - j;
}

/* items: the cands that match the n bytes of q (n 0: all), best first;
   cmp: by nvim-cmp's word parts (the popup; 2: the server's items), else
   as snacks' picker */
static int rank(const char *q, size_t nq, int cmp)
{
	int n = NCAND(cands);
	if (n > pickcap) {
		int *p = realloc(pick, n * (sizeof *pick + sizeof *score + sizeof *items));
		if (!p) return 0;
		pick = p, score = p + n, items = (PumItem *)(score + n), pickcap = n;
	}
	char low[MATCH_MAX];
	if (cmp && nq < sizeof low) {   /* nvim-cmp ignores case, snacks' smartcase would not */
		for (size_t i = 0; i < nq; i++) low[i] = (char)(q[i] >= 'A' && q[i] <= 'Z' ? q[i] + 32 : q[i]);
		q = low;
	}
	if (nq && match_init(&m, q, nq)) return 0;
	npick = 0;
	for (int i = 0; i < n; i++) {
		const char *w = inner(pool.s + CAND(cands, i).w);
		const char *d = cmp && ext(E->buf, ".sql") ? strrchr(w, '.') : NULL;   /* schema.name by its name too: nmt is not nm.nmt's parts nm, t */
		score[i] = nq ? !cmp || parts(q, nq, w) || (d && parts(q, nq, d + 1)) ? match_score(&m, w, strlen(w), NULL, 0) : 0 : 1;
		if (score[i] > 0) pick[npick++] = i;
	}
	qs = q, nqs = cmp ? nq : 0, given = cmp == 2 ? 2 : cmp && !nq;   /* the picker keeps snip_get's order */
	if (npick) qsort(pick, npick, sizeof *pick, by_rank);
	for (int i = 0; i < npick; i++) {
		const Cand *c = &CAND(cands, pick[i]);
		items[i] = (PumItem){ pool.s + c->w, c->kind, c->menu };
	}
	return npick;
}

/* the catalogue's snippets as cands, the file's group's at pri - 1 and the
   rest at pri; task snippets only in a task file */
static void snippets(Editor *e, int pri)
{
	const char *g = group(e->buf);
	load();
	for (int i = 0; i < nsn; i++)
		if (!heading_has(sn[i].head, "task") || (g && !strcmp(g, "task")))
			cand(&cands, sn[i].name, strlen(sn[i].name), (size_t)-1, "Snippet", sn[i].desc, pri - (g && heading_has(sn[i].head, g)));
}

static const char *body_of(const char *name)
{
	for (int i = 0; i < nsn; i++) if (!strcmp(sn[i].name, name)) return sn[i].body;
	return NULL;
}

const char *snip_get(Editor *e, const char *q, size_t nq, int i, const char **desc, const char **body)
{
	static int n;
	if (!i) {
		W.b = NULL, pool.n = cands.n = 0;
		snippets(e, 0);
		n = rank(q, nq, 0);
	}
	if (i >= n) return NULL;
	*desc = items[i].menu;
	*body = body_of(items[i].word);
	return items[i].word;
}

static void idle(void *ctx)
{
	Editor *e = E;
	(void)ctx;
	if (e->pum && e->pum == items) loop_timer(idle, NULL, HOLD);   /* not under an open popup */
	else if (ext(e->buf, ".sql") && scope_indexed(e->buf) < 2) scope_index(e->buf), W.b = NULL;
}

static void again(void *ctx);
static void fits(void *ctx, const char *w, const char *kind, const char *menu, int pri, const char *body)
{
	(void)ctx, cand(&cands, w, strlen(w), body ? intern(body, strlen(body)) : (size_t)-1, kind, menu, pri);
}

/* The cands for the word at [a, z) of e's buffer: the names and words that
   fit there (scope.h), and with words the snippets after them.  0: no
   popup (in a comment or a string). */
static int collect(Editor *e, size_t a, size_t z)
{
	pool.n = cands.n = 0;
	int r = scope_names(e, a, z, fits, NULL);
	if (r & SCOPE_WORDS) snippets(e, 3);
	if (r & SCOPE_WAIT) loop_timer(again, NULL, 50);
	return r;
}

/* The popup for the word before the cursor (cmp's keyword pattern
   \h\w*\%(-\w*\)*, and @ and # names), or after a dot; it closes when there
   is none (all: it opens there too) or nothing matches.  The cands are collected when the word
   starts, and filtered as it grows (DESIGN.md: lists filtered locally). */
static void popup(Editor *e, int all)
{
	const unsigned char *l;
	size_t col = e->win->col, a = word_start(e, &l, 1);
	int n = 0;
	if (a < col || all || (a && l[a - 1] == '.')) {
		size_t ls = core_line_start(e, e->win->line);
		if (fresh(e, a))
			W.ok = collect(e, ls + a, ls + col), W.b = e->buf, W.nr = e->buf->nr, W.line = e->win->line, W.col = a;
		if (W.ok) n = rank((const char *)l + a, col - a, 1);
	} else W.b = NULL;
	core_pum(e, items, n, -1, a);
	if (!n && S.b) show(e);
}

/* A name that is all of a blank; text goes on after the others (a word, a
   function, an alias, a schema) */
static int whole(const char *kind) { return !!strstr("Table View Type Column Variable Procedure", kind); }

/* The popup at the blank jumped to (JetBrains' complete()): the names that
   fit in its place, or in a mirror's when they are none (@column in VALUES:
   the column's in INSERT's list) and match what is typed.  A key there
   lists all that fits, as anywhere, and these again when nothing does. */
static void show(Editor *e)
{
	int n = 0;
	size_t ls = core_line_start(e, e->win->line), a = S.s[S.cur].a.at, z = cursor(e);
	if (!ext(e->buf, ".sql") || e->ks.recording || a < ls || a > z || (unsigned)S.s[S.cur].idx == 1) return;   /* 1: the end of a snippet in a blank */
	E = e;
	W.ok = 2, W.b = e->buf;
	for (int i = 0; i < S.n && !n; i++) {
		Stop *t = &S.s[(S.cur + i) % S.n];
		if (t->idx != S.s[S.cur].idx) continue;
		collect(e, t->a.at, t->z.at);
		for (int j = 0; j < NCAND(cands); j++) if (whole(CAND(cands, j).kind)) CAND(cands, n) = CAND(cands, j), n++;
		cands.n = (size_t)n * sizeof(Cand);
	}
	for (int j = 0; j < S.n; j++) if (S.s[j].idx == S.s[S.cur].idx) S.s[j].table = n && !strcmp(CAND(cands, 0).kind, "Table");
	core_pum(e, items, rank((const char *)core_line(e, e->win->line, &(size_t){ 0 }) + a - ls, z - a, 1), -1, a - ls);
}

/* The server's names were on their way: the word's list again */
static void again(void *ctx)
{
	Editor *e = E;
	(void)ctx;
	int blank = W.ok == 2;
	if (W.b != e->buf || (blank ? !S.b : e->mode != MODE_INSERT)) return;   /* a blank's, and the snippet has ended */
	if (e->pum == items && e->pumsel >= 0) loop_timer(again, NULL, 50);   /* one is picked */
	else if (blank) show(e), core_changed = 1;
	else W.b = NULL, popup(e, 1), core_changed = 1;
}

static void close_pum(Editor *e)
{
	if (e->pum == items) core_pum(e, NULL, 0, -1, 0);
	W.b = NULL;
}

/* nvim-cmp's LSP source (cmp-nvim-lsp) in a buffer with a server, not
   SQL: the server is asked when a word starts (cmp's keyword \h\w*), at
   one of its trigger characters, on C-Space, when Backspace goes before
   the place asked about (VS Code's _context.column: that list lacks what
   the shorter word matches), and as the word grows while its last list was
   incomplete; else that list is filtered here.  A question about this word
   that is still out is waited for, not cancelled by the next key as VS
   Code does while a list is incomplete: clangd takes longer than a key,
   and no list came until the typing stopped.  Its items are the cands
   (pri 0, of: the index in lv). */
static int linc, grown;         /* linc: that list was incomplete, or none came yet; grown: the word has, unasked */
static size_t from;             /* the column last asked about */

static void lsp_show(Editor *e)
{
	const unsigned char *l;
	size_t a = word_start(e, &l, 0);
	int ok = W.ok && !fresh(e, a);
	core_pum(e, items, ok ? rank((const char *)l + a, e->win->col - a, 2) : 0, -1, a);
}

static void lsp_got(void *ctx, const LspItem *v, int n, int inc);

/* asks at the cursor; more: about the same word, grown */
static void lsp_ask(Editor *e, int trig, int more)
{
	from = e->win->col;
	grown = lsp_complete(e->buf->lsp, cursor(e), trig, more, lsp_got, e) == 1;
}

static void lsp_got(void *ctx, const LspItem *v, int n, int inc)
{
	Editor *e = ctx;
	if (n >= 0) {
		pool.n = cands.n = 0;
		for (int i = 0; i < n; i++) cand(&cands, v[i].word, strlen(v[i].word), (size_t)i, v[i].kind ? v[i].kind : "Text", v[i].menu, 0);
		lv = v, linc = inc, W.ok = n > 0;
	}
	if (e->mode != MODE_INSERT || W.b != e->buf) return;
	lsp_show(e), core_changed = 1;
	if (!inc) lsp_complete(e->buf->lsp, 0, 0, 0, NULL, NULL);   /* an older question's answer would lack what this list has */
	else if (grown) lsp_ask(e, 0, 1);
}

/* C-s: all there is to say about the item picked, else the first; again
   with on 0 takes it away */
static void details(Editor *e, int on)
{
	const char *s = on ? lv[CAND(cands, pick[e->pumsel < 0 ? 0 : e->pumsel]).of].info : NULL;
	core_float(e, s, s ? strlen(s) : 0, 1, NULL);
}

/* k: the key typed, 0 C-Space */
static void lsp_popup(Editor *e, int k)
{
	const unsigned char *l;
	size_t a = word_start(e, &l, 0), col = e->win->col;
	int trig = lsp_trigger(e->buf->lsp, k) ? k : 0, new = fresh(e, a);
	if (a == col && k && !trig) { close_pum(e); return; }
	if (new) W.ok = 0, W.b = e->buf, W.nr = e->buf->nr, W.line = e->win->line, W.col = a;
	if (!k) core_float(e, NULL, 0, 0, NULL);   /* C-s then shows the suggestion's, not only closes a signature's */
	if (new || trig || !k || col < from) linc = 1, lsp_ask(e, trig, 0);
	else if (linc) lsp_ask(e, 0, 1);
	lsp_show(e);
}

/* cmp's confirm: the item from its textEdit's start (else the word's) to
   the cursor.  The additional edits (clangd's #include) go first, through
   lsp_apply, so a snippet's selected placeholder stays where it is; cmp
   applies them after, the text is the same (they lie outside the word;
   PR 205's review: the word is found again from their places). */
static int lsp_accept(Editor *e, const LspItem *it, size_t a, size_t z)
{
	if (it->range) {
		size_t s = lsp_byte(e->buf->text, it->edits[0].l, it->edits[0].c);
		if (s <= z) a = s;
	}
	/* the word moves by what the additional edits before it add (they are
	   places in the text as it is now; one below it moves nothing) */
	size_t n = z - a, m = strlen(it->insert);
	long d = 0;
	for (int i = it->range; i < it->nedits; i++) {
		const LspEdit *x = &it->edits[i];
		size_t ea = lsp_byte(e->buf->text, x->l, x->c), ez = lsp_byte(e->buf->text, x->el, x->ec);
		if (ez <= a && ea <= ez) d += (long)strlen(x->text) - (long)(ez - ea);
	}
	if (it->nedits > it->range && lsp_apply(it->edits + it->range, it->nedits - it->range)) return -1;
	a = (size_t)((long)a + d), z = a + n;
	set_cursor(e, z);
	if (it->snippet) return expand(e, it->insert, a, z, NULL, 0);
	if (core_edit(e, a, n, it->insert, m)) return -1;
	set_cursor(e, a + m);
	return 0;
}

/* The Visual area's text (malloc'd, NULL out of memory), Visual mode ended;
   without one the cursor and no text */
static char *area(Editor *e, size_t *ap, size_t *zp)
{
	size_t a = cursor(e), z = a;
	if (e->ks.visual) {
		/* the Visual area (core_visual), for lines (also for a block) from
		   the first one's indent to the last one's break; never the text's
		   last break, as v$c */
		core_visual(e, &a, &z);
		if (e->ks.visual != 'v') a += indent(e, e->ks.vline < e->win->line ? e->ks.vline : e->win->line), z--;
		if (z >= text_len(e->buf->text)) z = text_len(e->buf->text) - 1;
		keys_feed(e, KEY_ESC, 0);
	}
	char *t = malloc(z - a + 1);
	if (t) text_read(e->buf->text, a, t, z - a);
	*ap = a, *zp = z;
	return t;
}

/* body in place of [a, z), t of n bytes at its $0 */
static int insert(Editor *e, const char *body, size_t a, size_t z, const char *t, size_t n)
{
	set_cursor(e, a);
	int r = expand(e, body, a, z, n ? t : NULL, n);
	if (!r && e->mode == MODE_INSERT) after(e, 1);   /* as snip_key after a key */
	return r;
}

int snip_insert(Editor *e, const char *name)
{
	load();
	const char *body = body_of(name);
	size_t a, z;
	if (!body) { core_msg(e, "no snippet %s", name); return -1; }
	char *t = area(e, &a, &z);
	int r = t ? insert(e, body, a, z, t, z - a) : -1;
	free(t);
	return r;
}

/* n bytes of t as a snippet's text: what the syntax would read is escaped,
   and each line after the first loses w blanks */
static int plain(Str *s, const char *t, size_t n, size_t w)
{
	size_t k = w;   /* blanks taken off this line */
	for (size_t i = 0; i < n; i++) {
		if (k < w && (t[i] == ' ' || t[i] == '\t')) { k++; continue; }
		k = t[i] == '\n' ? 0 : w;
		if ((memchr("$}\\", t[i], 3) && str_add(s, "\\", 1)) || str_add(s, t + i, 1)) return -1;
	}
	return 0;
}

int snip_manage(Editor *e, const char *name, int how)
{
	char f[4096];
	size_t a, z, n;
	char *t = area(e, &a, &z);
	Str s = { 0 }, b = { 0 };
	int r;
	if (!t) return -1;
	set_cursor(e, a);
	if (how == SNIP_NEW)
		r = plain(&s, t, z - a, indent(e, e->win->line)) || str_addz(&b, "\n```sql\n-- ${1:") || plain(&b, name, strlen(name), 0) || str_addz(&b, "} : ${2:what it does}\n$0\n```\n");
	else r = str_addf(&s, "```sql\n-- %s", name);
	free(t), t = NULL;
	catalogue(f, sizeof f);
	file_mkdirs(f);
	if (r || (core_buf_path(e, f) != e->buf && core_edit_file(e, f, 0))) goto out;   /* :e of a changed buffer refuses */
	n = text_len(e->buf->text);
	if (how == SNIP_NEW) {
		e->win->left = 0;   /* the last buffer's long line may have moved it: the name shows whole */
		if (!(r = insert(e, b.s + (n < 2), n < 2 ? 0 : n, n, s.s, s.n))) core_msg(e, ":w keeps the snippet");
		goto out;
	}
	r = -1;
	if (!(t = malloc(n + 1))) goto out;
	t[text_read(e->buf->text, 0, t, n)] = 0;
	char *p = t;
	while ((p = strstr(p, s.s)) && p[s.n] != '\n' && strncmp(p + s.n, " : ", 3)) p++;
	char *q = p ? strstr(p, "\n```") : NULL;
	if (!q) core_msg(e, "no snippet %s", name);
	else if (how == SNIP_EDIT) r = 0, core_goto(e, text_line_of(e->buf->text, (size_t)(p - t)) + 1, 0);
	else {
		q += 4, q += strspn(q, "\n");
		if (!(r = core_edit(e, (size_t)(p - t), (size_t)(q - p), "", 0))) core_goto(e, text_line_of(e->buf->text, (size_t)(p - t)), 0), core_msg(e, "%s is out: :w keeps it so, u brings it back", name);
	}
out:
	free(t), str_free(&s), str_free(&b);
	return r;
}

/* A picked item replaces the word: a snippet expands, a T-SQL word comes
   in capitals when the word typed has capitals only.  1: a whole() name. */
static int accept(Editor *e, int s)
{
	Cand c = CAND(cands, pick[s]);
	size_t a = core_line_start(e, e->win->line) + e->pumcol, z = cursor(e), n = strlen(pool.s + c.w);
	char *w = pool.s + c.w, t[MATCH_MAX];
	int big = 0, small = 0;
	close_pum(e);
	if (lsp_on(e->buf)) return lsp_accept(e, &lv[c.of], a, z);
	if (c.of != (size_t)-1) return expand(e, pool.s + c.of, a, z, NULL, 0);
	if (!strcmp(c.kind, "Snippet")) return expand(e, body_of(w), a, z, NULL, 0);
	for (size_t i = 0, m = text_read(e->buf->text, a, t, z - a < sizeof t ? z - a : sizeof t); i < m; i++)
		big |= t[i] >= 'A' && t[i] <= 'Z', small |= t[i] >= 'a' && t[i] <= 'z';
	/* a " or T-SQL's [ typed before a name goes with it, and what closes it */
	char q, y;
	if (*c.kind != 'K' && *c.kind != 'F' && a && text_read(e->buf->text, a - 1, &q, 1) && (q == '"' || (q == '[' && !scope_dialect(e->buf->text))))
		a--, z += text_read(e->buf->text, z, &y, 1) && y == (q == '[' ? ']' : q);
	if (big && !small && (*c.kind == 'K' || *c.kind == 'F'))
		for (char *p = w; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
	if (core_edit(e, a, z - a, w, n)) return -1;
	set_cursor(e, a + n);
	return whole(c.kind);
}

/* The popup's keys (cmp's preset.insert and Davy's Tab, S-Tab and Enter):
   1 taken, 0 not a popup key.  Once an item is picked or looked at the
   list stays as it is: an answer still out would take the choice away. */
static int pum_key(Editor *e, int k)
{
	int n = e->npum, s = e->pumsel, lsp = lsp_on(e->buf);
	switch (k) {
	case 14: case KEY_DOWN: case KEY_TAB: s = s + 1 < n ? s + 1 : -1; goto show;
	case 16: case KEY_UP: case KEY_S_TAB: s = s < 0 ? n - 1 : s - 1; goto show;
	case 19: if (!lsp) return 0;                             /* CTRL-S */
	show:
		if (lsp) lsp_complete(e->buf->lsp, 0, 0, 0, NULL, NULL);
		core_pum(e, items, n, s, e->pumcol);
		if (lsp && (k == 19 || e->pop)) details(e, k != 19 || !e->pop);
		return 1;
	case 5: close_pum(e); return 1;                          /* CTRL-E */
	case 25: if (s < 0) s = 0; break;                          /* CTRL-Y */
	case KEY_ENTER: if (s >= 0) break; close_pum(e); return 0;   /* only a picked item */
	default: return 0;
	}
	if (sel && e->ks.visual) sel = 0, keys_feed(e, 'c', 0);   /* the name replaces the placeholder */
	int name = accept(e, s) == 1;
	if (S.b && e->mode == MODE_INSERT) after(e, 1);   /* as a key: the blank's mirrors take the name */
	if (S.b && name && k == KEY_ENTER) go(e, 1);
	return 1;
}

/* whether the snippet's text holds the column nm, in a blank or not; a
   blank of tables does not count (the column status of the table status) */
static int written(const char *x, size_t n, const char *nm)
{
	size_t l = strlen(nm);
	for (size_t i = 0; i + l <= n; i++) {
		if (strncasecmp(x + i, nm, l) || (i && word(x[i - 1]) && x[i - 1] != '@') || (i + l < n && word(x[i + l]))) continue;
		int j = 0;
		while (j < S.n && !(S.s[j].table && S.s[j].a.at <= S.ra.at + i && S.ra.at + i < S.s[j].z.at)) j++;
		if (j == S.n) return 1;
	}
	return 0;
}

/* In a blank of a repeat: ',' one more name, unless in parentheses
   (decimal(10, 2)); '*' where nothing is typed, a copy for each column that
   fits and the snippet does not write, but those the server fills. */
static int more(Editor *e, int k)
{
	if (k == ',' && e->pum == items && e->pumsel >= 0) pum_key(e, 25);
	Stop t = S.s[S.cur];
	int vis = sel && e->ks.visual, empty = t.a.at == t.z.at, d = 0;
	Key to = 0;
	if (!vis && (e->mode != MODE_INSERT || cursor(e) != t.z.at || (k == '*' && !empty))) return 0;
	size_t a = k == ',' ? t.a.at : S.ra.at, n = (k == ',' ? t.z.at : S.rz.at) - a;
	char *x = malloc(n + 1);
	if (!x) return 0;
	text_read(e->buf->text, a, x, n);
	if (k == ',') {
		for (size_t i = 0; i < n; i++) d += (x[i] == '(') - (x[i] == ')');
		if (!d && !empty) to = grow(e, t.idx, "");
	} else {
		cands.n = 0;   /* show() makes none while a macro is recorded */
		show(e);
		for (int i = 0; i < NCAND(cands); i++) {
			const Cand *c = &CAND(cands, i);
			if (!strcmp(c->kind, "Column") && !(c->menu && strstr(c->menu, " generated")) && !written(x, n, pool.s + c->w)) to = grow(e, t.idx, pool.s + c->w);
		}
		if (to) less(e, t.idx & ~0xff);
	}
	free(x);
	if (!to) return k == ',' && empty;   /* a second comma */
	close_pum(e);   /* no new list while a macro is recorded */
	jump(e, 1, to - 1);
	return 1;
}

static int key(Editor *e, int k, int pending)
{
	E = e;
	if (ext(e->buf, ".sql") && !scope_indexed(e->buf)) loop_timer(idle, NULL, 0);   /* index it before a word starts */
	if (S.b && (S.b != e->buf || S.nr != e->buf->nr)) stop();   /* BufLeave */
	/* in a snippet Tab and S-Tab jump, or are themselves, popup or not
	   (blink.cmp's default keys, snippet_forward and fallback): a word
	   typed into a placeholder opens the popup */
	int tab = S.b && (k == KEY_TAB || k == KEY_S_TAB);
	if (tab) close_pum(e);
	/* letters typed ahead of this key, and so not mirrored yet (Neovim
	   loses them: TextChangedI waits for the last key) */
	if (S.b && e->mode == MODE_INSERT && (tab || k == ',') && S.ti != S.tick) sync(e);
	if (tab && S.b && go(e, k == KEY_TAB ? 1 : -1)) return 1;
	if (S.b && COPY(S.s[S.cur].idx) && (k == ',' || k == '*') && more(e, k)) return 1;
	if (e->pum && e->pum == items && pum_key(e, k)) return 1;
	int ins = e->mode == MODE_INSERT;
	if (sel && e->ks.visual) {
		/* select mode: a character or Enter replaces the selection,
		   Backspace empties it and stays in Insert mode (Davy's choice,
		   2026-12-27: Neovim's Normal mode ends the snippet), Esc leaves it;
		   other keys act as in Visual mode (Vim's visual.txt, Select mode);
		   <S-Tab> and CTRL-W do nothing there in Neovim (measured: CTRL-W
		   then x, v, a, CTRL-W, Del, Tab) */
		if (k == KEY_S_TAB || k == 23) return 1;
		int del = k == KEY_BS || k == KEY_DEL, typed = k == KEY_ENTER || k >= KEY_PASTE || (k >= ' ' && k != 127 && k < 0x110000);
		if (k == KEY_ESC || del || typed) {
			sel = 0;
			keys_feed(e, k == KEY_ESC ? k : 'c', 0);
			if (k == KEY_ESC) close_pum(e);
			if (!typed) { if (S.b) after(e, 0); return 1; }
		}
	}
	/* no popup while a macro is recorded (cmp's default): its keys would
	   not find the same list again */
	if (!S.b && (e->mode != MODE_INSERT || e->ks.recording || !(ext(e->buf, ".sql") || e->buf->lsp))) return 0;
	if (!k && ins && lsp_on(e->buf)) { lsp_popup(e, 0); return 1; }   /* Davy's C-Space: cmp.complete() */
	if (!k && ins && ext(e->buf, ".sql")) { popup(e, 1); return 1; }
	keys_feed(e, k, pending);
	if (S.b && !pending) after(e, ins);
	if (e->mode == MODE_INSERT && !pending && ext(e->buf, ".sql") && (word(k) || k == '.' || k == KEY_BS)) popup(e, 0);
	else if (e->mode == MODE_INSERT && !pending && lsp_on(e->buf) && (word(k) || k == KEY_BS || lsp_trigger(e->buf->lsp, k))) lsp_popup(e, k);
	else close_pum(e);
	return 1;
}

/* Lean's abbreviations as VS Code's Lean extension types them
   (vscode-lean4 99fbdb84, lean4-unicode-input: AbbreviationRewriter,
   TrackedAbbreviation, AbbreviationProvider; DESIGN.md: VS Code defines
   Lean's behaviour).  A '\' typed in a .lean buffer starts one; what is
   typed after it grows it while an abbreviation starts with its text.  It
   becomes its symbol when its text names exactly one (eager replacement),
   when a character no abbreviation goes on with is typed after it (that
   character stays), on Tab (lean4.input.convert), when the cursor leaves
   it, or when Insert mode ends (lean.nvim's InsertLeave: VS Code has no
   modes).  Each is tracked by where its text starts (after the '\') and its
   length, as VS Code's ranges, which every change moves (snip_edit).
   src/snip/conform/abbrev.py is these rules in Python; it recorded what
   tests/test_snip_abbrev.c replays. */
static const char *const ab[][2] = {
#include "abbrev.h"
};
enum { NAB = sizeof ab / sizeof *ab, KMAX = 32, NT = 4 };   /* KMAX: past the longest abbreviation (25) */
typedef struct { const Buf *b; size_t o, n; int fin; } Abbr;
static Abbr T[NT];
static int nt, busy;   /* busy: replace() writes (its '\' starts none: doNotTrackNewAbbr) */

/* findSymbolsByAbbreviationPrefix: how many abbreviations start with the n
   bytes of p, in *best the first of the shortest (its stable sort) */
static int starting(const char *p, size_t n, int *best)
{
	int c = 0;
	for (int i = 0; i < NAB; i++) {
		size_t l = strlen(ab[i][0]);
		if (l >= n && !memcmp(ab[i][0], p, n) && (!c++ || l < strlen(ab[*best][0]))) *best = i;
	}
	return c;
}

static void untrack(int i) { memmove(&T[i], &T[i + 1], (size_t)(--nt - i) * sizeof *T); }

/* processChange of each one tracked in b: bytes [p, p + l) of t became the
   m bytes s.  A change inside one (its edges too) changes its text, unless
   it is text after it that no abbreviation goes on with, which finishes it;
   a change before its '\' moves it; one over its '\' or its end ends it. */
static void track(const Buf *b, const Text *t, size_t p, size_t l, const char *s, size_t m)
{
	int hit = 0, x;
	char w[KMAX];
	for (int i = 0; i < nt; i++) {
		size_t o = T[i].o, n = T[i].n;
		if (T[i].b != b) continue;
		if (o <= p && p + l <= o + n) {
			if (p == o + n && (n + m > KMAX || (text_read(t, o, w, n), memcpy(w + n, s, m), !starting(w, n + m, &x)))) {
				T[i].fin = 1;
				continue;
			}
			T[i].fin = 0, T[i].n = n - l + m, hit = 1;
		} else if (p + l < o) T[i].o = o - l + m;
		else if (p < o + n) untrack(i--);
	}
	if (m == 1 && *s == '\\' && !hit && !busy && ext(b, ".lean")) {
		if (nt == NT) untrack(0);
		T[nt++] = (Abbr){ b, p + 1, 0, 0 };
	}
}

/* forceReplace of the i-th: its '\' and text become the replacement text
   (getReplacementText: the symbol of the first shortest abbreviation that
   starts with the longest start of the text any starts with, then the rest
   of the text), none: they stay.  The cursor moves with the change as the
   model moves it (VS Code's edit: hypothesis), then to $CURSOR's place if
   it ends the new text (moveSelections). */
static void replace(Editor *e, int i)
{
	size_t o = T[i].o, n = T[i].n, k = n < KMAX ? n : KMAX, at = cursor(e);
	char w[KMAX];
	int best = 0;
	text_read(e->buf->text, o, w, k);
	untrack(i);
	while (k && !starting(w, k, &best)) k--;
	if (!k) return;
	const char *y = ab[best][1], *c = strstr(y, "$CURSOR");
	size_t ny = strlen(y) - (c ? 7 : 0), m = ny + n - k;
	char *r = malloc(m);
	if (!r) return;
	memcpy(r, y, c ? (size_t)(c - y) : ny);
	if (c) memcpy(r + (c - y), c + 7, strlen(c + 7));
	text_read(e->buf->text, o + k, r + ny, n - k);
	busy = 1;
	int fail = core_edit(e, o - 1, n + 1, r, m);
	busy = 0;
	free(r);
	if (fail) return;
	if (at >= o + n) at = at - n - 1 + m;
	else if (at >= o) at = o - 1 + m;
	if (c && at == o - 1 + m) at = o - 1 + (size_t)(c - y);
	set_cursor(e, at);
}

/* After a change (its trigger): the finished and the unique ones are
   replaced; after the cursor moved (changeSelections) those it left, all
   of them out of Insert mode.  One in a buffer left is dropped, as typed
   (lean.nvim converts it on BufLeave; VS Code keeps it for when the
   editor is back), and in Replace mode none is kept (VS Code has none,
   and keys' Replace state holds what it overtyped).  Then the one left
   is underlined: the oldest (a second one stays only when a change from
   outside the keys puts a '\' right before one, the cursor between). */
void snip_after(Editor *e)
{
	int x;
	char w[KMAX];
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < nt; ) {
			size_t o = T[i].o, n = T[i].n, at = cursor(e);
			if (T[i].b != e->buf || e->ks.replace) { untrack(i); continue; }
			int go = pass ? e->mode != MODE_INSERT || at + 1 < o || at > o + n
			              : T[i].fin || (n <= KMAX && (text_read(e->buf->text, o, w, n), starting(w, n, &x) == 1 && strlen(ab[x][0]) == n));
			if (go) replace(e, i);
			else i++;
		}
	e->under.b = nt ? e->buf : NULL;
	if (nt) e->under.a = T[0].o - 1, e->under.z = T[0].o + T[0].n;
}

/* every one of e's buffer replaced (the others snip_after drops) */
static void convert(Editor *e)
{
	for (int i = nt; i--; )
		if (T[i].b == e->buf) replace(e, i);
}

/* leaving Insert mode converts before the cursor steps back (one is
   tracked only in Insert mode: snip_after) */
void snip_before(Editor *e, int k)
{
	if (nt && (k == KEY_ESC || k == KEY_CTRL_C)) convert(e);
}

int snip_key(Editor *e, int k, int pending)
{
	int on = 0;
	for (int i = 0; i < nt; i++) on |= T[i].b == e->buf;
	/* Tab converts (lean4.input.convert, over the popup and a snippet's Tab) */
	if (on && k == KEY_TAB) {
		convert(e);
		snip_after(e);
		close_pum(e);
		return 1;
	}
	return key(e, k, pending);
}

/* \\ in a Lean file: how to type each symbol the text at the cursor
   starts with, as VS Code's hover over it says (AbbreviationHoverProvider:
   findSymbolsIn, collectAllAbbreviations; not its "can be auto-closed
   with" line), in lean.nvim's float */
void snip_lookup(Editor *e)
{
	char w[KMAX], s[1024];   /* the longest text is 197 bytes (each symbol tried) */
	size_t n = text_read(e->buf->text, cursor(e), w, sizeof w), k = 0;
	for (int i = 0, j; i < NAB; i++) {
		size_t l = strlen(ab[i][1]);
		if (l > n || memcmp(ab[i][1], w, l)) continue;
		for (j = 0; strcmp(ab[j][1], ab[i][1]); j++) ;
		if (j < i) continue;   /* said at its first abbreviation */
		k += (size_t)snprintf(s + k, sizeof s - k, "%sType %s using", k ? "\n\n" : "", ab[i][1]);
		for (; j < NAB; j++)
			if (!strcmp(ab[j][1], ab[i][1])) k += (size_t)snprintf(s + k, sizeof s - k, "%s\\%s", j > i ? " or " : " ", ab[j][0]);
	}
	if (k) core_float(e, s, k, 0, NULL);
}
