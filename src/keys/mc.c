/* Multiple cursors: Neovim 0.13's multicursor (mcursor.c, mcursor.lua).
   The cursors are the buffer's (Buf.mc: byte offsets that the core moves
   with every edit, as extmarks).  A typed command that changed the text
   cascades at its end (mc_clock_edge()): the command again at each cursor,
   as dot-repeat replays it (its redo buffer, the atom), or as typed when
   it ran a register or went through Visual mode (the composite), in a
   sandbox that gives the primary cursor back its place, view, registers,
   marks and redo buffer
   (mc_sandbox_enter() and _leave()).  Undo takes them all in one step: the
   primary's undo group is still open. */
#include <stdio.h>
#include "loop.h"
#include "k.h"

int mc_replay;              /* a cascade runs (v:cascading) */
static Buf *ob;             /* the buffer the typed command began in */
static Win *ow;             /* the window a cascade began in */
static size_t over;         /* the id of the cursor the primary stood on then (the overlap), or 0 */
int mc_ran_reg;             /* it ran a register (do_execreg()) */
static int *ck, nck, cck;   /* its typed keys */
static int ins;             /* one of them was typed in Insert mode */
static int vis;             /* one of them in Visual mode */
int mc_edit;                /* it set the redo buffer (prep_redo()) */
static unsigned long tick0;  /* b:changedtick then */

static MCursor *at(void) { return (MCursor *)B->mc.s; }
long mc_n(void) { return (long)(B->mc.n / sizeof(MCursor)); }

/* mc_mark_at(): the cursor at byte a, from i on, or -1 */
static long mark_at(size_t a, long i)
{
	for (; i < mc_n(); i++) if (at()[i].at == a) return i;
	return -1;
}

static size_t id;            /* extmark ids: one more for every cursor placed */

/* B->mc is in the marktree's order, which decides which of two cursors at
   one place is first: by place, a moved mark before those at its new place
   (marktree_move(): so in one leaf of the tree, hypothesis past a dozen
   marks); a new one meets none there (mc_on_extmark_set()) */
static void put(MCursor c)
{
	long j = 0, n = mc_n();
	while (j < n && at()[j].at < c.at) j++;
	if (str_add(&B->mc, (const char *)&c, sizeof c)) return;
	memmove(at() + j + 1, at() + j, (size_t)(n - j) * sizeof c);
	at()[j] = c;
}

static MCursor cut(long i)
{
	MCursor c = at()[i];
	memmove(at() + i, at() + i + 1, (size_t)(mc_n() - i - 1) * sizeof c);
	B->mc.n -= sizeof c;
	return c;
}

/* a replay never reaches Q, gQ or <C-n> (a register refuses them, Visual
   Q beeps, a replay takes no maps), so none is added in a cascade as
   mc_on_extmark_set() refuses it */
static void add(size_t a) { put((MCursor){ a, ++id }); }


/* mc_mark_upd() */
static void move(long i, size_t a)
{
	if (at()[i].at == a) return;
	MCursor c = cut(i);
	c.at = a, put(c);
}

/* the overlap to the primary's place */
static void sync(size_t a)
{
	for (long i = 0; i < mc_n(); i++) if (at()[i].id == over) { move(i, a); return; }
}

/* mc_cleanup(): the later of two cursors at one place goes, and with
   primary one at the primary cursor's, but for the overlap */
static void dedupe(const size_t *primary)
{
	for (long i = 0; i < mc_n(); i++)
		if ((primary && *primary == at()[i].at && at()[i].id != over) || mark_at(at()[i].at, 0) != i) cut(i--);
}

/* byte offsets */
static int byte_cmp(const void *x, const void *y)
{
	size_t a = *(const size_t *)x, b = *(const size_t *)y;
	return (a > b) - (a < b);
}

/* nv_Q(): toggles a cursor here; 1Q adds only, 2Q removes only */
void mc_Q(long count0)
{
	size_t a = pos_byte(cur());
	long i = mark_at(a, 0);
	if (i >= 0 && count0 != 1) cut(i);
	else if (i < 0 && count0 != 2) add(a);
}

/* CTRL-L clears the cursors: mc_ns_cleared() keeps them, with the
   primary cursor first, for gQ */
void mc_clear(void)
{
	if (!mc_n()) return;
	B->mclast.n = 0;
	MCursor a = { pos_byte(cur()), 0 };
	str_add(&B->mclast, (const char *)&a, sizeof a);
	str_add(&B->mclast, B->mc.s, B->mc.n);
	B->mc.n = 0;
	over = 0;
}

/* the cursors gQ restores: the primary's place, then theirs in the
   marktree's order */
static long last(MCursor **v)
{
	*v = (MCursor *)B->mclast.s;
	return (long)(B->mclast.n / sizeof **v);
}

/* gQ: mcursor.lua's restore(), the cursors CTRL-L cleared last and the
   primary cursor's place then, those on the lines there still are */
void mc_restore(void)
{
	if (E->ks.recording || E->ks.executing) { beep(); return; }
	if (mc_n()) { core_msg(E, "gQ: multicursor session is active"); return; }
	MCursor *v;
	size_t end = text_line_start(B->text, (size_t)nlines());
	long n = last(&v);
	for (long i = 1; i < n; i++) if (v[i].at < end && mark_at(v[i].at, 0) < 0) add(v[i].at);
	if (n && v[0].at < end) setcur(pos_at(v[0].at)), check_cursor(), set_curswant = 1;
}

/* ]C [C: mcursor.lua's jump(), count cursors on (wrapping), or with no
   cursors to those CTRL-L cleared last (the primary's place too) */
int mc_jump(int fwd, long count)
{
	MCursor *v = at();
	size_t end = text_line_start(B->text, (size_t)nlines());
	long n = mc_n();
	if (!n) n = last(&v);
	static Str q;   /* grows to the most cursors, then stays */
	q.n = 0;
	for (long i = 0; i < n; i++) if (v[i].at < end) str_add(&q, (const char *)&v[i].at, sizeof v[i].at);
	size_t *p = (size_t *)q.s;
	long k = (long)(q.n / sizeof *p);
	if (k) qsort(p, (size_t)k, sizeof *p, byte_cmp);
	long u = 0;
	for (long i = 0; i < k; i++) if (!u || p[i] != p[u - 1]) p[u++] = p[i];
	if (!u) return 0;
	size_t c = pos_byte(cur());
	long steps = (count - 1) % u, i, idx;
	if (fwd) {
		for (i = 0; i < u && p[i] <= c; i++) {}
		idx = (i + steps) % u;
	} else {
		for (i = u - 1; i >= 0 && p[i] >= c; i--) {}
		idx = ((i - steps) % u + u) % u;
	}
	setpcmark();
	setcur(pos_at(p[idx]));
	check_cursor();
	set_curswant = 1;
	return 1;
}

/* Davy's <C-n> (my-nvim multicursor.lua): a cursor here, the word under
   the cursor the search pattern (as * makes it), then n (keys.c); 0 on no
   word */
int mc_next(void)
{
	char pat[IDENT_PAT];
	if (ident_pat(pat, 0, '*') < 0) return 0;
	search_set(pat);
	if (mark_at(pos_byte(cur()), 0) < 0) add(pos_byte(cur()));
	return 1;
}

/* an edit that splices the cursors itself (core_mc_follow()), as
   do_join() does: mc_hold(1) keeps them as they are and mc_hold(0) puts
   them back after the edit, whose own following they skip */

void mc_hold(int on)
{
	static Str h[2];
	Str *m[2] = { &B->mc, &B->mclast };
	for (int k = 0; k < 2; k++)
		if (on) h[k].n = 0, str_add(&h[k], m[k]->s, m[k]->n);
		else if (m[k]->n && h[k].n == m[k]->n) memcpy(m[k]->s, h[k].s, m[k]->n);
}

static void typed(int k)
{
	if (nck == cck) {
		int *t = realloc(ck, (size_t)(cck * 2 + 16) * sizeof *ck);
		if (!t) return;
		ck = t, cck = cck * 2 + 16;
	}
	ck[nck++] = k;
}

/* keys_feed() tells every typed key; at a command's first, where the
   command begins */
void mc_typed(int k, int start)
{
	if (start) {
		long o = mark_at(pos_byte(cur()), 0);
		ob = B, over = o < 0 ? 0 : at()[o].id, mc_ran_reg = nck = mc_edit = ins = vis = 0, tick0 = B->tick;
	}
	ins |= E->mode == MODE_INSERT;
	vis |= VIsual_active;
	if (k < KEY_PASTE) typed(k);
	else if (mc_n()) paste_each(typed);   /* its text, which only a replay needs */
}

/* mc_sandbox_enter() and _leave(): what the primary cursor keeps.  Its
   place and the view's top line follow the replays' edits as cursors do
   (mc_track_upd(): two more past gQ's, which also follow, while they run) */
typedef struct { size_t want, left, skipcol; int curswant, busy; Pos op[2]; Mark m[3]; } Sandbox;

static void enter(Sandbox *s)
{
	*s = (Sandbox){ W->want, W->left, W->skipcol, set_curswant, redo_busy, { b_op_start, b_op_end },
	                { B->mark[MARK_LT], B->mark[MARK_GT], B->mark[MARK_CARET] } };
	MCursor t[2] = { { pos_byte(cur()), 0 }, { text_line_start(B->text, W->top), 0 } };
	str_add(&B->mclast, (const char *)t, sizeof t);
	redo_keep(1);
	regs_keep(1);
	mc_replay = 1;
}

/* a replay left the cascade's window or buffer (a register that closes
   its window, :e): the cascade stops there (bufref_valid()) */
static int home(void) { return B == ob && W == ow; }

static void leave(Sandbox *s)
{
	mc_replay = 0;
	regs_keep(0);
	redo_keep(0);
	for (Buf *b = E->bufs; b; b = b->next)
		if (b == ob) b->mclast.n -= 2 * sizeof(MCursor);
	if (!home()) return;
	MCursor *t = (MCursor *)(B->mclast.s + B->mclast.n);
	setcur(pos_at(t[0].at));
	check_cursor();
	core_set_top(W, (size_t)pos_at(t[1].at).lnum);
	W->want = s->want, W->left = s->left, W->skipcol = s->skipcol, set_curswant = s->curswant;
	redo_busy = s->busy;
	b_op_start = s->op[0], b_op_end = s->op[1];
	B->mark[MARK_LT] = s->m[0], B->mark[MARK_GT] = s->m[1], B->mark[MARK_CARET] = s->m[2];
}

/* mc_execute(): the atom at cursor i, as feedkeys(…, "x") runs it */
static void execute(long i, const int *k, long n)
{
	setcur(pos_at(at()[i].at));
	check_cursor();
	set_curswant = 1;
	regs_keep(2);
	keys_run(k, n, mc_ran_reg || vis);
	if (home()) move(i, pos_byte(cur()));
}

/* mc_clock_edge() and mc_cascade(): at a typed command's end, one that
   changed the text runs again at every cursor */
void mc_clock_edge(void)
{
	if (E->mode != MODE_NORMAL || VIsual_active || normal_pending()) return;   /* not the command's end yet */
	/* atom_cmd_end()'s effect: a redoable command that edited (Neovim's
	   other effect, a register written, comes with each cursor's own
	   registers: no command here writes one without an edit) */
	int edit = mc_edit && B == ob && B->tick != tick0;
	mc_edit = 0;
	/* an insert that changed nothing: the overlap still follows the
	   primary, which Esc moved (mc_ins_cascade_end()) */
	if (!edit && ins && B == ob) sync(pos_byte(cur()));
	if (!edit || !mc_n()) return;
	const int *k = ck;
	long n = nck;
	/* a Visual command runs again as typed: its redo buffer holds the
	   selection's size, not its text object (Neovim replays the spans) */
	if (!mc_ran_reg && !vis) n = redo_get(&k);
	int *atom = malloc((size_t)(n ? n : 1) * sizeof *atom);
	if (!atom) return;
	if (n) memcpy(atom, k, (size_t)n * sizeof *atom);   /* k may be NULL */
	dedupe(NULL);
	/* the overlap moves with the primary: its edit may have moved it */
	sync(pos_byte(cur()));
	Sandbox s;
	ow = W;
	enter(&s);
	/* in the order they were placed (mc_cursors), the ids' */
	for (size_t done = 0; !loop_breakcheck();) {
		long j = -1;
		for (long i = 0; home() && i < mc_n(); i++) if (at()[i].id > done && (j < 0 || at()[i].id < at()[j].id)) j = i;
		if (j < 0) break;
		done = at()[j].id;
		if (done != over) execute(j, atom, n);
	}
	leave(&s);
	free(atom);
	if (!home()) return;
	size_t p = pos_byte(cur());
	dedupe(&p);
	sync(p);
}
