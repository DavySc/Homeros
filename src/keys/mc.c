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

static Buf *ob;             /* the buffer the typed command began in */
static Win *ow;             /* the window a cascade began in */
static size_t over;         /* the id of the cursor the primary stood on then (the overlap), or 0 */
int mc_ran_reg;             /* it ran a register (do_execreg()) */
int mc_anchor;              /* an insert span starts at its anchor, which may be past the line's end (Neovim's State = MODE_INSERT) */
static int *ck, nck, cck;   /* its typed keys */
static int ins;             /* one of them was typed in Insert mode */
static int vis;             /* one of them in Visual mode; bit 2: the mouse or a scroll made or moved the selection (Neovim's kVatomVoid) */
static int roll;            /* the last one is the mouse's or a scroll's, not another command's character */
static size_t was;          /* where the cursor was before it in Visual mode, else SIZE_MAX */
int mc_edit;                /* it set the redo buffer (prep_redo()) */
static unsigned long tick0;  /* b:changedtick then */
/* the insert-cascade (mc_ins_span): what is typed shows at every cursor as
   it is typed (a preview, the same text at each), and runs there in spans:
   the command that began the insert once it has, the keys a preview cannot
   show (BS, arrows, ...) as they are typed, the rest at Esc.  from: the
   first of the typed keys not run yet; k: the temps past the end of
   B->mclast, where each preview begins (left gravity: an id past
   SIZE_MAX / 2, core_mc_follow()) and ends, then the primary's own text
   (the last two); tick, at: the text and the cursor before the last key;
   ctrl_o: 1 after i_CTRL-O, whose insert may begin another when its
   command is done; 2 when that insert does not run at the cursors */
static struct { int on, first, joined, dead, ctrl_o, leap; long from; size_t k, at; unsigned long tick; } sp;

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
   one place is first: by place, and a moved one before those at its new
   place, but after the overlap.  (marktree_put() puts it after the first
   mark there, which at a cursor that ran is one of its own, '[, '] or '^:
   ctx_save().)  A new one meets none there (mc_on_extmark_set()) */
static void put(MCursor c)
{
	long j = 0, n = mc_n();
	while (j < n && (at()[j].at < c.at || (at()[j].at == c.at && at()[j].id == over))) j++;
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

/* the cursor placed next after id d, in the order they were placed
   (mc_cursors), the ids'; -1 when none */
static long after(size_t d)
{
	long j = -1;
	for (long i = 0; i < mc_n(); i++) if (at()[i].id > d && (j < 0 || at()[i].id < at()[j].id)) j = i;
	return j;
}

/* mc_cleanup(): the later of two cursors at one place goes, and with
   primary one at the primary cursor's, but for the overlap; in the order
   they were placed, so an overlap that a cursor reached can go first */
static void dedupe(const size_t *primary)
{
	size_t d = 0;
	for (long i; (i = after(d)) >= 0;) {
		d = at()[i].id;
		if ((primary && *primary == at()[i].at && d != over) || mark_at(at()[i].at, 0) != i) cut(i);
	}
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
	search_set(pat, '/');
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

/* k takes the insert elsewhere (start_arrow()): a click, a page key, or an
   arrow right after one */
static int page(int k) { return k == KEY_PGUP || k == KEY_PGDN; }
static int mouse(int k) { return k >= KEY_MOUSE && k < KEY_PASTE; }
/* (in Insert mode CTRL-D and the like are editing keys) */
static int scroll(int k)
{
	return mouse(k) || page(k) || (E->mode == MODE_NORMAL && (k == 2 || k == 4 || k == 5 || k == 6 || k == 21 || k == 25));   /* CTRL-B D E F U Y */
}
static int arrow(int k) { return (k >= KEY_UP && k <= KEY_RIGHT) || k == KEY_HOME || k == KEY_END; }
static int leap(int k)
{
	return page(k) || mouse(k) || (sp.leap && arrow(k));
}
static void restart(void);

/* keys_feed() tells every typed key; at a command's first, where the
   command begins */
void mc_typed(int k, int start)
{
	if (start) {
		long o = mark_at(pos_byte(cur()), 0);
		ob = B, over = o < 0 ? 0 : at()[o].id, mc_ran_reg = nck = mc_edit = ins = vis = sp.dead = 0, tick0 = B->tick;
	}
	ins |= E->mode == MODE_INSERT;
	vis |= VIsual_active;
	roll = scroll(k) && normal_mappable(0);
	was = VIsual_active ? pos_byte(cur()) : SIZE_MAX;
	if (!leap(k) && k != KEY_ESC && k != KEY_CTRL_C && k != 15) restart();
	if (k >= KEY_PASTE) {   /* its text, which only a replay needs */
		if (mc_n()) paste_each(typed);
		return;
	}
	/* CTRL-A and CTRL-@ as the keys they insert, as the redo buffer holds
	   them: a replay after the insert's end would take its own text */
	const int *q = &k;
	long n = 1, esc = 0;
	int w = E->mode == MODE_INSERT ? ins_waiting() : -1;
	if (w == 7 || (!w && k == 7)) n = roll = 0;   /* CTRL-G and its key never reach the redo buffer (ins_ctrl_g()) */
	else if (!w && (k == 1 || k == 0)) {
		n = last_insert_keys(&q);
		if (n < 0) n = 0;
		esc = !k;   /* CTRL-@ ends the insert */
	}
	for (long i = 0; i < n + esc; i++) typed(i < n ? q[i] : KEY_ESC);
}

/* mc_sandbox_enter() and _leave(): what the primary cursor keeps.  Its
   place, the view's top line and the selection follow the replays' edits as
   cursors do (mc_track_upd(): three more past gQ's, which also follow, while they run) */
typedef struct { size_t want, left, skipcol; int curswant, busy, mode, active, vmode; Pos op[2]; Mark m[3]; } Sandbox;

static void enter(Sandbox *s)
{
	*s = (Sandbox){ W->want, W->left, W->skipcol, set_curswant, redo_busy, E->mode, VIsual_active, VIsual_mode, { b_op_start, b_op_end },
	                { B->mark[MARK_LT], B->mark[MARK_GT], B->mark[MARK_CARET] } };
	MCursor t[3] = { { pos_byte(cur()), 0 }, { text_line_start(B->text, W->top), 0 }, { VIsual_active ? pos_byte(VIsual) : 0, 0 } };
	str_add(&B->mclast, (const char *)t, sizeof t);
	redo_keep(1);
	regs_keep(1);
	ins_state(1);
	E->mode = MODE_NORMAL;
	VIsual_active = 0;   /* in Neovim 0.13 the first cursor begins in the primary's Visual mode, which loses its text */
	core_mc_replay = 1;
}

/* a replay left the cascade's window or buffer (a register that closes
   its window, :e): the cascade stops there (bufref_valid()) */
static int home(void) { return B == ob && W == ow; }

static void leave(Sandbox *s)
{
	core_mc_replay = 0;
	ins_state(0);
	E->mode = s->mode;
	regs_keep(0);
	redo_keep(0);
	for (Buf *b = E->bufs; b; b = b->next)
		if (b == ob) b->mclast.n -= 3 * sizeof(MCursor);
	if (!home()) return;
	MCursor *t = (MCursor *)(B->mclast.s + B->mclast.n);
	setcur(pos_at(t[0].at));
	check_cursor();
	core_set_top(W, (size_t)pos_at(t[1].at).lnum);
	if (s->active) VIsual_active = 1, VIsual_mode = s->vmode, VIsual = pos_at(t[2].at);
	W->want = s->want, W->left = s->left, W->skipcol = s->skipcol, set_curswant = s->curswant;
	redo_busy = s->busy;
	b_op_start = s->op[0], b_op_end = s->op[1];
	B->mark[MARK_LT] = s->m[0], B->mark[MARK_GT] = s->m[1], B->mark[MARK_CARET] = s->m[2];
}

/* mc_execute(): the atom at cursor i, as feedkeys(…, "x") runs it; an
   insert span from its anchor, which may be one past the line's end
   (check_pos(), not check_cursor()), to its '^ mark (where the next span
   inserts); a cursor whose entry command beeped and changed nothing goes
   ("ct;" with no ;: only an entry beeps, as no key in Insert mode does here) */
static void execute(long i, const int *k, long n, int span)
{
	setcur(pos_at(at()[i].at));
	if (!span) check_cursor();
	set_curswant = 1;
	regs_keep(2);
	int b0 = beeped, b;
	unsigned long t = B->tick;
	beeped = 0, mc_anchor = span;
	keys_run(k, n, !span && (mc_ran_reg || vis));
	b = beeped, beeped |= b0;
	if (!home()) return;
	if (span && b && B->tick == t) { cut(i); return; }
	Mark c = B->mark[MARK_CARET];
	move(i, span ? pos_byte((Pos){ (long)c.line, (long)c.col, 0 }) : pos_byte(cur()));
}

/* mc_cascade(): the keys again at every cursor but the overlap, in the
   order they were placed (mc_cursors), the ids' */
static void cascade(const int *k, long n, int span)
{
	dedupe(NULL);
	/* the overlap moves with the primary: its edit may have moved it */
	sync(pos_byte(cur()));
	Sandbox s;
	ow = W;
	enter(&s);
	size_t d = 0;
	for (long j; !loop_breakcheck() && home() && (j = after(d)) >= 0;)
		if ((d = at()[j].id) != over) execute(j, k, n, span);
	leave(&s);
	sp.joined = 0;   /* the next span decides whether its replays may join lines */
	if (!home()) return;
	size_t p = pos_byte(cur());
	dedupe(&p);
	sync(p);
}

/* ---- zq{motion}: a cursor at each step of a motion (mc_zq()) ---- */

static Zq zq;   /* what zq asked for, once its command is over */
static int zq_on;
void mc_zq(const Zq *q) { zq = *q, zq_on = 1; }

/* mc_zq_step(): keys k from p, silently, leaving no jump and with the
   primary's curswant; 0 when they beeped */
static int step_at(Pos *p, const int *k, long n)
{
	setcur(*p);
	set_curswant = 0;
	int b = beeped;
	beeped = 0, keepjumps++;
	keys_run(k, n, 0);
	keepjumps--;
	*p = cur();
	int ok = !beeped;
	beeped = b;
	return ok;
}

static int step(Pos *p) { return step_at(p, zq.k, zq.n); }

/* mc_zq_target()'s start for a search: the match gn selects at p */
static int match(Pos *p)
{
	if (!step_at(p, (const int[]){ 'g', 'n', KEY_ESC }, 3)) return 0;
	getmark('<', p);
	return 1;
}

static int le(Pos a, Pos b) { return !lt(b, a); }

/* mc_zq_first(): where the motion lands from just before b[0] ("w", "l"),
   or on its line at the column it keeps ("j"), else from b[0] itself;
   0 for none in b */
static int first(const Pos *b, Pos *st)
{
	Pos start = b[0], s = start;
	long want = curswant();
	int bof = dec(&s) < 0, got = 0, ok;
	if (!bof) {
		ww_right = 1;   /* just before a line's start is the line above */
		ok = step(&s);
		ww_right = 0;
		W->want = (size_t)want;
		if (ok && le(start, s) && le(s, b[1])) *st = s, got = 1;
	}
	setcur(start);
	check_cursor_col();
	Pos from = cur();
	s = from;
	ok = step(&s);
	if (ok && s.lnum > from.lnum && !set_curswant) {
		Pos c = { from.lnum, col_of_vcol(from.lnum, curswant(), 0), 0 };
		if (le(start, c) && le(c, b[1]) && (!got || lt(c, *st))) *st = c, got = 1;
	}
	W->want = (size_t)want;
	if (got) return 1;
	if (!ok && !zq.lines && eq(from, start)) return 0;   /* fails from the start ("fx" with no x) */
	Pos m = start;
	if ((bof && (!zq.search || (match(&m) && eq(m, start)))) || !ok || eq(s, from)) { *st = start; return 1; }
	*st = s;
	return le(start, s) && le(s, b[1]);
}

/* mc_zq_run(): a cursor at f, then at each repeat of the motion, until it
   fails, stops advancing, passes end or (around the buffer) f again */
static long run(Pos end, Pos f)
{
	int wrapped = 0;
	long placed = 0;
	size_t want = W->want;
	for (Pos st = f; !loop_breakcheck();) {
		if (mark_at(pos_byte(st), 0) < 0) add(pos_byte(st));
		placed++;
		Pos prev = st, from = st;
		int ok = step(&st);
		if (ok && eq(st, from) && inc(&from) != -1) st = from, ok = step(&st);   /* "ti" before an i: again from the next character */
		if (!ok || eq(st, prev) || eq(st, from)) break;
		if (lt(st, prev)) {   /* around the end ('wrapscan'), or backward */
			if (end.lnum < MAXCOL || wrapped) break;
			wrapped = 1;
		}
		if (wrapped ? le(f, st) : lt(end, st)) break;
	}
	W->want = want;   /* the next block line's from the primary's */
	return placed;
}

void mc_zq_steps(void)
{
	if (!zq_on) return;
	zq_on = 0;
	char msg[sizeof E->msg];
	memcpy(msg, E->msg, sizeof msg);
	int err = core_error;
	Pos o = cur(), f = { -1, 0, 0 }, st;
	long placed = 0;
	Sandbox s;
	ow = W, ob = B;
	enter(&s);
	search_keep(1);
	if (zq.b[1].lnum == MAXCOL && zq.search) {
		if (st = o, match(&st)) f = st, placed = run(zq.b[1], f);
	} else if (!zq.block) {
		if (first(zq.b, &f)) placed = run(zq.b[1], f);
	} else for (long l = zq.b[0].lnum; l <= zq.b[1].lnum; l++) {
		/* each line's part of the block: from its left column, or a short
		   line's end, as v_b_A */
		long c = col_of_vcol(l, zq.vc[0], 1);
		Pos ln[2] = { { l, c, 0 }, { l, zq.vc[1] == MAXCOL || c >= ml_len(l) ? MAXCOL : col_of_vcol(l, zq.vc[1], 0), 0 } };
		if (first(ln, &st)) {
			if (f.lnum < 0) f = st;
			placed += run(ln[1], st);
		}
	}
	search_keep(0);
	leave(&s);
	if (placed) {
		/* not on a step: to the first; where the command ran, as Insert's
		   CTRL-O puts a line's end back past its last character */
		if (mark_at(pos_byte(zq.at), 0) < 0) o = f, set_curswant = 1;
		/* gv selects its target: the match there, else its character or line */
		int t[] = { 'g', 'n', KEY_ESC }, sc = set_curswant;
		if (!zq.search) t[0] = zq.lines ? 'V' : 'v', t[1] = KEY_ESC;
		Pos p = o;
		int md = E->mode;   /* from Insert's CTRL-O, the keys are Normal mode's */
		E->mode = MODE_NORMAL, ins_state(1);
		step_at(&p, t, 3 - !zq.search);
		ins_state(0), E->mode = md;
		setcur(o), set_curswant = sc;
		no_hlsearch = 1;   /* :nohlsearch, so the cursors show (#41629) */
	}
	memcpy(E->msg, msg, sizeof msg);
	core_error = err;
}

/* mc_ins_join() and mc_ins_replay_can_join(): a replayed BS or Del joins
   lines only if the primary's own span did (it could collapse other
   cursors' lines into one) */
int mc_join(void)
{
	if (!core_mc_replay) sp.joined = 1;
	return sp.joined;
}

int mc_ins_replaying(void) { return core_mc_replay && sp.on; }

static MCursor *tmp(void) { return (MCursor *)(B->mclast.s + B->mclast.n) - sp.k; }

/* a region, empty at a (mc_region_mark_set()) */
static void push(size_t a)
{
	MCursor t[2] = { { a, SIZE_MAX }, { a, 0 } };
	str_add(&B->mclast, (const char *)t, sizeof t);
	sp.k += 2;
}

/* ml_region_text(): bytes [a, z) of the text into s, which only grows */
static void region(Str *s, size_t a, size_t z)
{
	char b[256];
	s->n = 0;
	str_add(s, "", 0);
	for (size_t k = 1; a < z && k; a += k) k = text_read(B->text, a, b, z - a < sizeof b ? z - a : sizeof b), str_add(s, b, k);
}

/* mc_ins_preview_rebase(): the primary's region and the previews start
   empty at the cursors */
static void rebase(void)
{
	B->mclast.n -= sp.k * sizeof(MCursor);
	sp.k = 0;
	for (long i = 0; i < mc_n(); i++) if (at()[i].id != over) push(at()[i].at);
	push(pos_byte(cur()));
}

/* mc_ins_preview_set(): text s, n bytes, as every preview (the first
   one's text tells whether it changed), the primary cursor kept on its
   text; a cursor goes only in a cascade, which a rebase() follows */
static void preview(const char *s, size_t n)
{
	static Str was;
	region(&was, tmp()[0].at, tmp()[1].at);
	if (was.n == n && !memcmp(was.s, s, n)) return;
	MCursor t = { pos_byte(cur()), 0 };
	str_add(&B->mclast, (const char *)&t, sizeof t);
	sp.k++;
	core_mc_replay = 1;
	for (size_t f = 0; f + 3 < sp.k; f += 2) core_edit(E, tmp()[f].at, tmp()[f + 1].at - tmp()[f].at, s, n);
	core_mc_replay = 0;
	B->mclast.n -= sizeof t;
	sp.k--;
	setcur(pos_at(((MCursor *)(B->mclast.s + B->mclast.n))->at));
}

/* mc_drop() (a reload, a buffer filled anew) took the temps with the
   cursors: the session ends (Neovim's previews go with the namespace) */
static int live(void)
{
	if (sp.on && B->mclast.n < sp.k * sizeof(MCursor)) sp.on = 0, sp.k = 0, sp.dead = 1;
	return sp.on;
}

/* mc_ins_cascade_restart(): at the first key typed after a jump
   (stop_arrow()) the previews' text stays, and with the primary inside its
   own, each cursor goes to that place in its preview */
static void restart(void)
{
	if (!sp.leap || !live()) return;
	size_t c = pos_byte(cur()), a = tmp()[sp.k - 2].at;
	if (c >= a && c < tmp()[sp.k - 1].at)
		for (long i = 0, f = 0; i < mc_n(); i++) if (at()[i].id != over) move(i, tmp()[f].at + c - a), f += 2;
	rebase();
	sp.from = nck;
}

/* the keys from the first not run yet, after i, as an insert span */
static void flush(int esc)
{
	long n = nck - sp.from;
	int *k = malloc((size_t)(n + 2) * sizeof *k);
	if (!k) return;
	k[0] = 'i';
	memcpy(k + 1, ck + sp.from, (size_t)n * sizeof *k);
	if (esc) k[++n] = KEY_ESC;
	sp.from = nck;
	preview("", 0);
	cascade(k, n + 1, 1);
	free(k);
	sp.first = 0;
}

/* keys a preview cannot show (kKeyInsFlush): ones that delete, shift an
   indent, or move the insertion point */
static int nonliteral(int k)
{
	return k == KEY_BS || k == 8 || k == 23 || k == 21 || k == 4 || k == 20 || k == 18
	    || k == KEY_DEL || arrow(k);
}

/* mc_ins_cascade(): after each key in Insert mode; the first time, the
   command that began the insert (but not while an autoindent waits: the
   replay's Esc would take it away) */
static void ins_step(void)
{
	if (!sp.on) {
		/* after CTRL-O the insert that resumes runs at the cursors, from
		   where its commit left them, only if the command edited (the
		   command itself does not: Neovim's clock edge waits for the
		   insert) */
		if (sp.ctrl_o == 1) {
			sp.ctrl_o = B->tick == tick0 ? 2 : 0;
			if (sp.ctrl_o) sp.dead = 1;
			else ck[0] = 'i', nck = 1;
		}
		if (sp.dead || B != ob || !mc_n() || mc_ran_reg || vis || !ins_plain()) { sp.dead = 1; return; }
		sp.on = sp.first = 1, sp.joined = sp.leap = 0, sp.k = 0;
		/* one undo step, which keeps the cursors' places from before the
		   replays move them (u_save(lo - 1, hi + 1): the lines need no
		   naming, each edit records its own bytes) */
		core_u_save(E, W->line);
	}
	if (sp.first) {
		if (did_ai_flag) return;
		int *k = malloc((size_t)(nck + 1) * sizeof *k);
		if (!k) return;
		memcpy(k, ck, (size_t)nck * sizeof *k);
		k[nck] = KEY_ESC;
		sp.from = nck;
		cascade(k, nck + 1, 1);
		free(k);
		sp.first = 0;
		rebase();
		return;
	}
	/* not while CTRL-R or CTRL-V waits for its next key: the
	   span would end inside it */
	if (ins_waiting()) return;
	for (long i = sp.from; i < nck; i++)
		if (nonliteral(ck[i])) { flush(1); rebase(); return; }
	static Str t;
	region(&t, tmp()[sp.k - 2].at, tmp()[sp.k - 1].at);
	preview(t.s, t.n);
}

/* the redo buffer the spans come from has no jump, nor a BS, an arrow, a
   click or a page key that did nothing (ins_bs() and ins_left() beep first) */
static void ins_cascade(void)
{
	live();
	int c = nck ? ck[nck - 1] : 0;
	if (sp.on) {
		int none = page(c) ? beeped : B->tick == sp.tick && pos_byte(cur()) == sp.at
		    && (mouse(c) || c == KEY_BS || c == 8 || c == 23 || c == 21 || (c >= KEY_UP && c <= KEY_RIGHT));
		if (!none) sp.leap = leap(c);
		if (none || sp.leap) nck--;
	} else if (roll) nck--;   /* nor one that runs whole at its end a key that moves the primary alone */
	ins_step();
	sp.tick = B->tick, sp.at = pos_byte(cur()), beeped = 0;
}

/* mc_ins_commit(): at the insert's end the rest of it runs at the cursors,
   which then step back one character as Esc moved the primary (never to
   the line before); an insert whose entry never ran (an autoindent waited
   all along) is the command's to cascade whole.  0: that, 1: done */
static int commit(void)
{
	int c = nck > sp.from ? ck[nck - 1] : 0, esc = c == KEY_ESC || c == KEY_CTRL_C || c == 15, first = sp.first;
	sp.on = 0;   /* the commit's replays are not a session's spans (i_CTRL-O ends one as Esc does) */
	if (!first && esc) {
		ck[nck - 1] = KEY_ESC;
		flush(0);
		size_t d = 0;
		for (long j; (j = after(d)) >= 0;) {
			Pos p = pos_at(at()[j].at);
			if ((d = at()[j].id) != over && p.col > 0) dec(&p), move(j, pos_byte(p));
		}
	}
	B->mclast.n -= sp.k * sizeof(MCursor);
	return !first;
}

/* p on a character of its line, or at the line's end if it was there (eol) */
static Pos onto(Pos p, int eol)
{
	setcur(p);
	check_cursor();
	p = cur();
	if (!eol && !gchar_cursor() && p.col) dec(&p);
	return p;
}

/* mc_clock_edge(): at a typed command's end, one that changed the text
   runs again at every cursor; in Insert mode, mc_ins_cascade() */
void mc_clock_edge(void)
{
	/* the Ctrl-C that ended the command (an insert) has done its work
	   there, as mc_cascade() takes got_int; one typed before it or while
	   the replays run still stops them */
	if (nck && ck[nck - 1] == KEY_CTRL_C) loop_int = 0;
	/* what the mouse or a scroll selected is the primary's alone: no
	   command on it runs at the cursors.  From Insert mode a drag or a
	   double click ends the insert, which runs there first */
	if (VIsual_active && roll && pos_byte(cur()) != was) {
		ck[nck - 1] = KEY_ESC;
		Pos p = cur(), v = VIsual;
		int pe = !gchar_cursor(), ve = (setcur(v), !gchar_cursor());
		setcur(p);
		/* what shows at the cursors is typed again in its place: the
		   selection keeps its lines and columns; else it keeps to its
		   text */
		if (live()) commit();
		else {
			if (vis == 1 && ins && mc_edit && B == ob && mc_n()) cascade(ck, nck, 0);
			p = cur(), v = VIsual;
		}
		VIsual = onto(v, ve);
		setcur(onto(p, pe));
		vis |= 2;
	}
	/* zq's motion has run, from Insert's CTRL-O too: the insert resumed
	   (Neovim places them in the operator, before it does) */
	if (!VIsual_active && !normal_pending()) mc_zq_steps();
	if (E->mode == MODE_INSERT && !VIsual_active) { ins_cascade(); return; }
	if (E->mode != MODE_NORMAL || VIsual_active || normal_pending()) return;   /* not the command's end yet */
	/* atom_cmd_end()'s effect: a redoable command that edited (Neovim's
	   other effect, a register written, comes with each cursor's own
	   registers: no command here writes one without an edit) */
	int edit = mc_edit && B == ob && B->tick != tick0;
	mc_edit = 0;
	if (live() && commit() && !restart_edit) return;
	/* an insert i_CTRL-O ends or resumes never runs whole at the cursors
	   (atom_ins_end(): busy, an incomplete session) */
	if (restart_edit) { sp.ctrl_o = 1; return; }
	if (sp.ctrl_o) {
		sp.ctrl_o = 0;
		if (ins) return;
	}
	/* an insert that changed nothing: the overlap still follows the
	   primary, which Esc moved (mc_ins_cascade_end()) */
	if (!edit && ins && B == ob) sync(pos_byte(cur()));
	if (!edit || !mc_n() || vis & 2) return;
	const int *k = ck;
	long n = nck;
	/* a Visual command runs again as typed: its redo buffer holds the
	   selection's size, not its text object (Neovim replays the spans) */
	if (!mc_ran_reg && !vis) n = redo_get(&k);
	int *atom = malloc((size_t)(n ? n : 1) * sizeof *atom);
	if (!atom) return;
	if (n) memcpy(atom, k, (size_t)n * sizeof *atom);   /* k may be NULL */
	cascade(atom, n, 0);
	free(atom);
}
