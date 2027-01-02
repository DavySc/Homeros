/* Insert and Replace mode: Neovim 0.12's edit.c (insert_enter(),
   insert_handle_key(), insertchar(), ins_bs(), ins_tab(), ins_eol(),
   ins_esc(), stop_insert(), stop_arrow(), start_arrow()) and the parts of
   change.c it calls (ins_char_bytes(), open_line()), with FEATURES.md's
   settings: autoindent, expandtab, shiftwidth and softtabstop 4 (2 in
   Racket, tabs in Go: sw(), put_white()), smarttab, backspace=indent,eol,start.  Neovim 0.12's
   default mappings of CTRL-W and CTRL-U to "<C-G>u" before them are built
   in. */
#include <stdlib.h>
#include <string.h>
#include "k.h"
#include "uni.h"

enum { BACKSPACE_CHAR = 1, BACKSPACE_WORD, BACKSPACE_WORD_NOT_SPACE, BACKSPACE_LINE };

int restart_edit, arrow_used, did_ai_flag;
int ins_at_eol;
static int cmdchar_s, did_restart_edit, update_Insstart_orig, ins_need_undo;
static int can_cindent;   /* no 'indentkeys' after a hand-made indent */
static int inserted_space, lastc, wait_for, batch_len, check_owed;
static long count_s, ai_col, new_insert_skip, o_lnum;
static Pos Insstart, Insstart_orig;

/* the keys of the last insert (Neovim's last_insert: the redo buffer at its
   end), and how many of them are the command that started it */
static int *last_ins;
static long last_ins_n, last_ins_skip;

void edit_reset(void) { free(last_ins); last_ins = NULL; last_ins_n = last_ins_skip = 0; check_owed = 0; }

static int replacing(void) { return E->ks.replace; }
/* an insert multiple cursors may run in spans (mc_ins_cascade_start()):
   no count, also none on c ("3S", "c2w": change_count), not Replace mode */
long change_count;
int ins_plain(void) { return count_s <= 1 && change_count <= 1 && !replacing(); }

/* ---- the replace stack: what Replace mode overtyped, for BS ---- */

static char *rs;
static long rs_n, rs_cap;

static void replace_push(const char *s, long n)
{
	if (rs_n + n > rs_cap) {
		long c = (rs_n + n) * 2 + 16;
		char *t = realloc(rs, (size_t)c);
		if (!t) return;
		rs = t;
		rs_cap = c;
	}
	memcpy(rs + rs_n, s, (size_t)n);
	rs_n += n;
}

static void replace_push_nul(void) { replace_push("", 1); }

/* replace_pop_if_nul(): -1 empty, else the top byte, popped if NUL */
static int replace_pop_if_nul(void)
{
	if (!rs_n) return -1;
	int c = (unsigned char)rs[rs_n - 1];
	if (c == 0) rs_n--;
	return c;
}

/* replace_join(): remove the off'th NUL from the top */
static void replace_join(int off)
{
	for (long i = rs_n; --i >= 0;)
		if (rs[i] == 0 && off-- <= 0) {
			memmove(rs + i, rs + i + 1, (size_t)(rs_n - i - 1));
			rs_n--;
			return;
		}
}

/* ins_str(): past the text with 'virtualedit' the gap fills with spaces */
static void ins_bytes(const char *s, long n)
{
	if (virtual_active() && cur().coladd > 0) coladvance_force(getviscol());
	replace_bytes((long)W->line, (long)W->col, 0, s, n);
	W->col += (size_t)n;
}

/* mb_replace_pop_ins(): insert the character on top; its utf_head_off()
   stops at the entry's NUL and steps by cluster, so a ZWJ emoji comes back
   whole, not one code point before the cursor at a time */
static void mb_replace_pop_ins(void)
{
	long e = rs_n - 1;
	while (e > 0 && rs[e - 1]) e--;
	long i = e + (long)uni_gprev((const unsigned char *)rs + e, (size_t)(rs_n - e), (size_t)(rs_n - e));
	long n = rs_n - i;
	rs_n = i;
	ins_bytes(rs + i, n);
}

static void replace_pop_ins(void)
{
	while (replace_pop_if_nul() > 0) {
		mb_replace_pop_ins();
		dec_cursor();
	}
}

static int del_char(int fixpos)
{
	long l = (long)W->line, n = ml_len(l), c = (long)(W->col = (size_t)head(ml_get(l), (long)W->col));   /* mb_adjust_cursor(): I stops on a blank's combining mark */
	if (c >= n) return 0;
	long k = clen(ml_get(l), n, c);
	/* del_bytes(): taking off the last character backs up, before the edit */
	if (fixpos && c > 0 && c + k >= n && !restart_edit) W->col = (size_t)head(ml_get(l), c - 1);
	replace_bytes(l, c, k, "", 0);
	return 1;
}

static void replace_do_bs(void)
{
	int cc = replace_pop_if_nul();
	if (cc > 0) {
		del_char(0);
		replace_pop_ins();
	} else if (cc == 0) del_char(0);
}

/* ---- inserting ---- */

void ins_char_bytes(const char *s, long n)
{
	if (virtual_active() && cur().coladd > 0) coladvance_force(getviscol());   /* break tabs */
	long l = (long)W->line, c = (long)W->col, len = ml_len(l), old = 0;
	if (replacing()) {
		if (c < len) old = clen(ml_get(l), len, c);
		replace_push_nul();
		replace_push(ml_get(l) + c, old);
	}
	replace_bytes(l, c, old, s, n);
	W->col += (size_t)n;
}

static void ins_char(int c)
{
	char b[4];
	ins_char_bytes(b, uni_put((unsigned char *)b, (unsigned)c));
}

static int inindent(void)
{
	const char *s = ml_get((long)W->line);
	long i = 0;
	while (s[i] == ' ' || s[i] == '\t') i++;
	return i >= (long)W->col;
}

/* stop_arrow(): before a change; after a cursor key a new insert starts;
   -1 while u_save_cursor() refuses (E21), and the change is not made */
static int stop_arrow(void)
{
	if (arrow_used) {
		Insstart = cur();
		if (Insstart.col > Insstart_orig.col && !ins_need_undo) update_Insstart_orig = 0;
		if (!u_save_cursor()) arrow_used = ins_need_undo = 0;
		ai_col = 0;
		redo_reset();
		redo_add_str("1i");      /* pretend an insert started */
		new_insert_skip = 2;
	} else if (ins_need_undo && !u_save_cursor()) ins_need_undo = 0;
	return arrow_used || ins_need_undo ? -1 : 0;
}

static void stop_insert(Pos end, int esc, int nomove);

/* start_arrow(): a cursor key ends the insert, as Esc would for undo and redo */
static void start_arrow(Pos end)
{
	if (!arrow_used) {
		redo_append(KEY_ESC);
		stop_insert(end, 0, 0);
		arrow_used = 1;
	}
}

/* ins_mouse(), ins_mousescroll(): a click or wheel that moved the cursor ends the insert as a cursor
   key does, in the window the insert was in.  Neovim passes no end there
   when the window changed; tpos is the same here, as that window's cursor
   stays on its line, so no autoindent goes, and the marks it sets are set
   again before they can be read (measured: 33 cases with `[ `] '] after,
   also through CTRL-O) */
static void ins_mouse(int c)
{
	Win *old = W, *w;
	Pos tpos = cur();
	if (!(is_wheel(c) ? do_mousescroll(NULL, c) : do_mouse(NULL, c))) return;
	w = W;
	E->win = old, E->buf = old->buf;
	start_arrow(tpos);
	E->win = w, E->buf = w->buf;
}

static void stop_insert(Pos end, int esc, int nomove)
{
	redo_busy = 0;            /* stop_redo_ins() */
	rs_n = 0;
	const int *k;
	long n = redo_get(&k), added = n - new_insert_skip;
	if (!did_restart_edit || added > 0) {
		free(last_ins);
		last_ins = malloc(sizeof(int) * (size_t)(n + 1));
		if (last_ins) memcpy(last_ins, k, sizeof(int) * (size_t)n);
		last_ins_n = last_ins ? n : 0;
		last_ins_skip = added < 0 ? 0 : new_insert_skip;
	}
	/* after an unused autoindent, its blanks go and the cursor comes back
	   (not at an insert span's Esc, which ends its replay early) */
	if (!arrow_used && !nomove && did_ai_flag && !mc_ins_replaying() && (esc || (long)W->line != end.lnum) && end.lnum < nlines()) {
		Pos tpos = cur();
		long prev_col = end.col;
		int cc;
		setcur(end);
		check_cursor_col();
		for (;;) {
			if (gchar_cursor() == 0 && W->col > 0) W->col--;
			cc = gchar_cursor();
			if (cc != ' ' && cc != '\t') break;
			if (!del_char(1)) break;
		}
		if ((long)W->line != tpos.lnum) setcur(tpos);
		else if ((long)W->col < prev_col) {
			Pos t = cur();
			t.col++;
			if (cc != 0 && gchar(t) == 0) W->col++;
		}
	}
	did_ai_flag = 0;
	b_op_start = Insstart;
	b_op_start_orig = Insstart_orig;
	b_op_end = end;
}

/* insertchar(): one typed character */
static void insertchar(int c, int pending, int ctrlv)
{
	did_ai_flag = 0;
	ins_char(c);
	if (ctrlv && c >= '0' && c <= '9') {
		/* redo_literal(): after CTRL-V a digit is read as a code */
		redo_append('0');               /* "%03d" of 48 to 57 */
		redo_append('0' + c / 10);
		redo_append('0' + c % 10);
	} else redo_append(c);
	if (ctrlv) { batch_len = 0; return; }
	/* typeahead of one-byte characters goes in as one string, with no
	   further keys handled (inserted_space stays) */
	int special = c < ' ' || c >= 0x7f || c == '0' || c == '^';
	batch_len = !special && pending && !replacing() && !go_buf() ? batch_len + 1 : 0;
	if (batch_len > 1) changed((long)W->line, (long)W->col - batch_len);
	if (batch_len >= 100) batch_len = 0;   /* INPUT_BUFLEN */
}

/* open_line(dir) with 'autoindent', from Insert mode (Enter) or Normal mode
   (o and O, dir BACKWARD for O) */
/* the indent before "^ CTRL-D", which the next line gets back (Neovim's
   old_indent, open_line()'s second_line_indent) */
long old_indent;

static void change_indent(long n);

static int open_line(int dir)
{
	long l = (long)W->line, c = (long)W->col, len = ml_len(l);
	const char *s = ml_get(l);
	int insert = E->mode == MODE_INSERT, trunc = dir == FORWARD && did_ai_flag;
	/* the indent of the text before the cursor (p_extra cut it off), byte
	   by byte as get_indent_str() counts it */
	long ind = 0, rest = len;
	for (long i = 0; (!insert || i < c) && (s[i] == ' ' || s[i] == '\t'); i++) ind += s[i] == '\t' ? 8 - ind % 8 : 1;
	if (!ind && insert) ind = old_indent;
	ai_col = 0;
	char *line = malloc((size_t)len + 1);
	if (!line) return 0;
	memcpy(line, s, (size_t)len + 1);
	long extra = len;          /* p_extra: the text that moves to the new line */
	if (insert) {
		extra = c;
		if (replacing()) replace_push_nul();
		while (extra < len && whitechar(line, len, extra)) {
			if (replacing()) replace_push(line + extra, 1);
			extra++;
		}
	}
	/* Enter ('formatoptions' r) after a comment leader: get_leader_len() of
	   the text before the cursor with Racket's 'comments' :;;;;,:;;;,:;;,:;
	   (no flags, so one part, no nesting); the new line gets it, and the
	   white space after it, after its own indent, and no Lisp indent */
	long lead = insert && lisp() ? comment_leader(line, c, 1) : 0, lw = 0;
	while (lead && (line[lw] == ' ' || line[lw] == '\t')) lw++;
	lead -= lw;
	char *nl = malloc((size_t)(ind + lead + len) + 2);   /* and a \n below */
	if (!nl) { free(line); return 0; }
	ind = put_white(nl, 0, ind);   /* its bytes from here */
	long nl_len = ind + lead + (insert ? len - extra : 0);
	memcpy(nl + ind, line + lw, (size_t)lead);
	if (insert) memcpy(nl + ind + lead, line + extra, (size_t)(len - extra));
	if (dir == BACKWARD) {
		nl[nl_len] = '\n';
		replace_bytes(l, 0, 0, nl, nl_len + 1);
	} else {
		if (trunc || insert) {
			rest = insert ? c : len;
			if (trunc) while (rest > 0 && (line[rest - 1] == ' ' || line[rest - 1] == '\t')) rest--;
		}
		/* one edit: the end of this line becomes the new line; when it
		   keeps all its text the new line goes in after its break, so the
		   core sees a line appended below it, also when it is empty
		   (appended_lines_mark(): "x" V d o Esc gv stays on line 1) */
		char *b = malloc((size_t)nl_len + 2);
		/* the cursors move as extmarks do in Insert mode: the white space
		   around the cursor goes and the break and indent go in where it
		   began (open_line()'s extmark_splice()) */
		int splice = trunc || insert;
		size_t a = core_line_start(E, (size_t)l) + (size_t)rest;
		if (splice) mc_hold(1);
		if (b) {
			if (rest == len && !(insert && len)) {
				memcpy(b, nl, (size_t)nl_len);
				b[nl_len] = '\n';
				core_edit(E, core_line_start(E, (size_t)l + 1), 0, b, (size_t)nl_len + 1);
				buf_changed();
			} else if (rest || ind) {
				/* only the white space after the break goes, and the
				   break and indent come in: what follows keeps its marks,
				   as Neovim's open_line() splices extmarks (a snippet's
				   stops; package 5's, agreed) */
				b[0] = '\n';
				memcpy(b + 1, nl, (size_t)(ind + lead));
				replace_bytes(l, rest, extra - rest, b, ind + lead + 1);
			} else {
				/* a bare break at column 0 would be a line put above, which
				   moves this line's marks down: its text goes and comes
				   back as a line appended below (ml_append() after this
				   line: m' on "  " then r<CR> `` stays on line 1) */
				core_changing = 1;   /* changed() below is its one place in the change list */
				replace_bytes(l, 0, len, "", 0);
				append_lines(l, nl, nl_len);
			}
			free(b);
			if (rest != len || insert || trunc) changed(l, insert ? c : rest);   /* the line cut short */
		}
		if (splice) mc_hold(0), core_mc_follow(B, a, (size_t)(extra - rest), (size_t)(1 + ind + lead));
		l++;
	}
	free(line);
	free(nl);
	setcur((Pos){ l, ind + lead, 0 });
	ai_col = ind;
	if (replacing()) for (long i = 0; i < ind + lead; i++) replace_push_nul();
	did_ai_flag = 1;
	if ((lisp() && !lead) || go_buf()) {
		fix_indent();
		const char *s = ml_get(l);
		for (ai_col = 0; s[ai_col] == ' ' || s[ai_col] == '\t'; ai_col++) {}
	}
	return 1;
}

/* o and O (n_opencmd()): nothing when u_save() refuses (E21), as there */
int open_cmd(int dir)
{
	return !u_save(W->line + (dir == FORWARD), W->line + (dir == FORWARD)) && open_line(dir);
}

static void ins_eol(void)
{
	if (stop_arrow()) return;
	if (replacing()) replace_push_nul();
	/* on the NUL if coladd is past the last character (after CTRL-O) */
	if (virtual_active() && cur().coladd > 0) coladvance(getviscol());
	redo_append('\n');
	open_line(FORWARD);
	old_indent = 0;
	can_cindent = 1;
}

/* K_PASTE_START and vim.paste() in Insert mode: put as it is, no key of it
   typed, so no indent; in Replace mode it takes the place of as many bytes
   as its lines have, and the cursor stays */
static void ins_paste(void)
{
	if (replacing()) {
		long n = pasted.n, left = ml_len((long)W->line) - (long)W->col;
		for (long i = 0; i < pasted.n; i++) n -= pasted.s[i] == '\n';
		if (!u_save_cursor()) replace_text((long)W->line, (long)W->col, n < left ? n : left, pasted.s, pasted.n);
	} else put_pasted(BACKWARD, PUT_CURSEND);
	paste_each(redo_append);
}

static int ins_tab(void)
{
	if (stop_arrow()) return 0;
	did_ai_flag = 0;
	redo_append('\t');
	/* smarttab in the indent uses 'shiftwidth', elsewhere 'softtabstop':
	   both sw() */
	long w = sw(), v = getviscol(), temp = w - v % w;   /* get_nolist_virtcol(): with coladd */
	ins_char(' ');
	while (--temp > 0) {
		ins_bytes(" ", 1);
		if (replacing()) replace_push_nul();
	}
	return 0;
}

static int ins_bs(int c, int mode)
{
	if (is_empty_buf() || (W->line == 0 && W->col == 0) || (W->col == 0 && !mc_join()) || stop_arrow()) return 0;
	int in_indent = inindent(), did = 0, fix = 0;
	if (in_indent) can_cindent = 0;
	/* 'virtualedit': BS eats a virtual space, CTRL-W all of them, CTRL-U
	   all of them and goes on */
	Pos p = cur();
	if (p.coladd > 0) {
		if (mode == BACKSPACE_CHAR) { p.coladd--; setcur(p); return 1; }
		p.coladd = 0;
		setcur(p);
		if (mode == BACKSPACE_WORD) return 1;
	}
	if (W->col == 0) {
		long lnum = Insstart.lnum;
		if ((long)W->line == lnum) {
			Insstart.lnum--;
			Insstart.col = ml_len(Insstart.lnum);
		}
		int cc = -1;
		if (replacing()) cc = replace_pop_if_nul();
		if (replacing() && (long)W->line <= lnum) dec_cursor();
		else {
			int temp = gchar_cursor();
			W->line--;
			do_join(2, 0, 0);
			if (temp == 0 && gchar_cursor() != 0) inc_cursor();
			if (replacing()) {
				while (cc > 0) {
					size_t save = W->col;
					mb_replace_pop_ins();
					W->col = save;
					cc = replace_pop_if_nul();
				}
				replace_pop_ins();
			}
		}
		did_ai_flag = 0;
	} else {
		long mincol = 0;
		if (mode == BACKSPACE_LINE) {   /* 'autoindent': keep the indent */
			size_t save = W->col;
			beginline(BL_WHITE);
			if (W->col < save) mincol = (long)W->col, fix = 1;
			W->col = save;
		}
		const char *s = ml_get((long)W->line);
		long col = (long)W->col;
		if (mode == BACKSPACE_CHAR
		    && (in_indent || go_buf() ? in_indent : s[col - 1] == '\t' || (s[col - 1] == ' ' && (!inserted_space || arrow_used)))) {
			/* back to the previous multiple of 'shiftwidth' (smarttab, in
			   the indent) or 'softtabstop' (both sw()) */
			inserted_space = 0;
			long l = (long)W->line, vcol = 0, space_vcol = 0, space_col = 0, i = 0;
			int prev_space = 0;
			while (i < col) {
				int cur_space = s[i] == ' ' || s[i] == '\t';
				if (!prev_space && cur_space) { space_col = i; space_vcol = vcol; }
				long k = clen(s, ml_len(l), i);
				vcol = vcol_of(l, i + k);
				i += k;
				prev_space = cur_space;
			}
			long want = vcol > 0 ? vcol - 1 : 0;
			want -= want % sw();
			for (;;) {
				long k = clen(s, ml_len(l), space_col);
				long size = vcol_of(l, space_col + k) - vcol_of(l, space_col);
				if (space_vcol + size > want) break;
				space_vcol += size;
				space_col += k;
			}
			while ((long)W->col > space_col) {
				dec_cursor();
				if (replacing()) {
					if ((long)W->line != Insstart.lnum || (long)W->col >= Insstart.col) replace_do_bs();
				} else del_char(0);
			}
			for (; space_vcol < want; space_vcol++) {
				if ((long)W->line == Insstart_orig.lnum && (long)W->col < Insstart_orig.col) Insstart_orig.col = (long)W->col;
				ins_bytes(" ", 1);
				if (replacing()) replace_push_nul();
			}
		} else {
			int cclass = cls_of(gchar_cursor()), temp = 0;
			do {
				dec_cursor();
				int cc = gchar_cursor(), prev = cclass;
				cclass = cls_of(cc);
				int space = cc == ' ' || (cc >= 9 && cc <= 13);
				if (mode == BACKSPACE_WORD && !space) {
					mode = BACKSPACE_WORD_NOT_SPACE;
					temp = cls_of(cc) >= 2;
				} else if (mode == BACKSPACE_WORD_NOT_SPACE && (space || (cls_of(cc) >= 2) != temp || prev != cclass)) {
					inc_cursor();
					break;
				}
				if (replacing()) replace_do_bs();
				else del_char(0);
				if (mode == BACKSPACE_CHAR) break;
			} while ((long)W->col > mincol && ((long)W->line != Insstart_orig.lnum || (long)W->col != Insstart_orig.col));
		}
		did = 1;
	}
	if (W->col <= 1) did_ai_flag = 0;
	if (fix) fix_indent();   /* CTRL-U after the indent: 'lisp' redoes it */
	redo_append(c);
	if ((long)W->line == Insstart_orig.lnum && (long)W->col < Insstart_orig.col) Insstart_orig.col = (long)W->col;
	return did;
}

/* ins_del(): the character under the cursor, or the line break after it
   ('backspace' eol) joining without a space */
static void ins_del(void)
{
	if (stop_arrow()) return;
	if (gchar_cursor() == 0) {
		size_t col = W->col;
		/* on the last line the join fails; stop_arrow() has made the undo
		   step already, so redo is lost as in Neovim */
		if ((long)W->line + 1 < nlines() && mc_join()) { do_join(2, 0, 0); W->col = col; }
	} else del_char(0);
	did_ai_flag = 0;
	redo_append(KEY_DEL);
}

/* CTRL-T and CTRL-D: change_indent() by one 'shiftwidth', rounded */
static void ins_shift(int c)
{
	if (stop_arrow()) return;
	redo_append(c);
	long l = (long)W->line;
	if (c == 4 && (lastc == '0' || lastc == '^') && W->col > 0) {
		W->col--;
		del_char(0);
		if (replacing()) replace_pop_ins();
	}
	long ind = get_indent(l), n, w = sw();
	if (c == 4 && lastc == '^') old_indent = ind;
	if (c == 4 && (lastc == '0' || lastc == '^')) n = 0;
	else if (c == 4) n = ind % w ? ind - ind % w : (ind >= w ? ind - w : 0);
	else n = ind - ind % w + w;
	change_indent(n);
	if (did_ai_flag && !linewhite(l)) did_ai_flag = 0;
	can_cindent = 0;
}

/* change_indent(INDENT_SET, n): the cursor line's indent becomes n, the
   cursor staying on its character (in the indent: as far from the text) */
static void change_indent(long n)
{
	long l = (long)W->line;
	long vcol = getviscol(), start_col = (long)W->col;
	long new_cursor_col = (long)W->col;
	beginline(BL_WHITE);
	new_cursor_col -= (long)W->col;
	long insstart_less = (long)W->col;
	if (new_cursor_col < 0) vcol = get_indent(l) - vcol;
	if (new_cursor_col > 0) start_col = -1;
	set_indent(l, n);
	beginline(BL_WHITE);
	insstart_less -= (long)W->col;
	if (new_cursor_col >= 0) {
		if (new_cursor_col == 0) insstart_less = MAXCOL;
		new_cursor_col += (long)W->col;
	} else {
		/* the cursor was in the indent: keep its distance from the text */
		vcol = get_indent(l) - vcol;
		long end_vcol = vcol < 0 ? 0 : vcol;
		const char *s = ml_get(l);
		long len = ml_len(l), i = 0;
		vcol = 0;
		if (len) {
			for (;;) {
				long k = clen(s, len, i), next = vcol_of(l, i + k);
				if (next > end_vcol) break;
				vcol = next;
				i += k;
				if (i >= len) break;
			}
		}
		new_cursor_col = i;
		if (vcol != end_vcol) {
			W->col = (size_t)i;
			for (long k = vcol; k < end_vcol; k++) ins_bytes(" ", 1);
			new_cursor_col += end_vcol - vcol;
		}
		insstart_less = MAXCOL;
	}
	W->col = (size_t)(new_cursor_col < 0 ? 0 : new_cursor_col);
	set_curswant = 1;
	core_set_top(W, W->top);   /* changed_cline_bef_curs(): update_topline() looks again */
	if ((long)W->line == Insstart.lnum && Insstart.col != 0)
		Insstart.col = Insstart.col <= insstart_less ? 0 : Insstart.col - insstart_less;
	ai_col = ai_col <= insstart_less ? 0 : ai_col - insstart_less;
	if (replacing() && start_col >= 0) {
		for (; start_col > (long)W->col; start_col--) replace_join(0);
		for (; start_col < (long)W->col; start_col++) replace_push_nul();
	}
}

/* fix_indent(): fixthisline(), of get_lisp_indent with 'lisp' (and
   'autoindent'), of 'indentexpr' in Go */
void fix_indent(void)
{
	long n = lisp() ? get_lisp_indent((long)W->line) : go_buf() ? go_indent((long)W->line) : -1;
	if (n < 0) return;
	change_indent(n);
	if (linewhite((long)W->line)) did_ai_flag = 1;   /* the indent goes if the line stays empty */
}

/* ---- starting and ending ---- */

static int restart_save, restore_restart;

/* invoke_edit(): "a<C-O>a" does not nest Insert mode, but "a<C-O>." and
   "a<C-O>rx" go back to it once their insert ends */
void invoke_edit(int cmdchar, long count, int repl)
{
	int r = repl || !stuff_empty() ? restart_edit : 0;
	restart_edit = 0;
	edit_start(cmdchar, count);
	edit_restart(r);
}

/* the Insert mode just started ends back in Insert mode r (0: Normal) */
void edit_restart(int r)
{
	restart_save = r;
	restore_restart = 1;
}

/* edit(cmdchar, startln, count): cmdchar 0 for an operator (c, block I
   and A), where the redo buffer is the operator's */
void edit_start(int cmdchar, long count)
{
	restore_restart = 0;
	old_indent = 0;
	int startln = cmdchar == 'o' || cmdchar == 'O';
	did_restart_edit = restart_edit;
	update_Insstart_orig = 1;
	Insstart = cur();
	if (startln) Insstart.col = 0;
	if (!did_ai_flag) ai_col = 0;
	if (cmdchar) change_count = 0;
	if (cmdchar && !restart_edit) {
		redo_reset();
		redo_num_append(count);
		redo_append(cmdchar);
		if (cmdchar == 'g') redo_append('I');
		else if (cmdchar == 'r') count = 1;
	}
	cmdchar_s = cmdchar;
	count_s = count;
	E->mode = MODE_INSERT;
	E->ks.replace = cmdchar == 'R';
	if (restart_edit && stuff_empty()) {
		arrow_used = 1;
		restart_edit = 0;
		/* after CTRL-O at the end of line, back after it */
		update_curswant();
		long l = (long)W->line, len = ml_len(l), c = (long)W->col;
		long v = W->want == WANT_EOL ? MAXCOL : (long)W->want;
		if (((ins_at_eol && l == o_lnum) || v > vcol_of(l, c)) && c < len) {
			long k = clen(ml_get(l), len, c);
			if (c + k >= len) W->col += (size_t)k;
		}
		ins_at_eol = 0;
	} else arrow_used = 0;
	ins_need_undo = can_cindent = 1;
	if (!did_restart_edit) fold_open_cursor();   /* edit(): the cursor line is not in a closed fold */
	const int *k;
	new_insert_skip = redo_get(&k);
	inserted_space = 0;
	batch_len = 0;
	wait_for = 0;
	lastc = 0;
	insert_check(1);
}

/* insert_check(): before each key; more: keys follow at once (keys_feed()
   updates the window after the last) */
void insert_check(int more)
{
	if (arrow_used) count_s = 0;
	if (update_Insstart_orig) Insstart_orig = Insstart;
	if (!arrow_used) set_curswant = 1;
	if (count_s > 1) return;
	/* update_topline() and validate_cursor() after each key, one CTRL-R
	   stuffed too, so a long line scrolls the window sideways on the way */
	if (more) core_update(E);
	update_curswant();
}

extern void change_done(void);
extern void insert_block_done(Pos insstart), insert_block_drop(void);

/* ins_esc(): 1 when Insert mode ends */
static int ins_esc(int nomove)
{
	long temp = (long)W->col;
	if (!arrow_used) {
		if (cmdchar_s != 'r') redo_append(KEY_ESC);
		if (--count_s > 0) {   /* repeat what was typed */
			start_redo_ins();
			if (cmdchar_s == 'r') { int esc = KEY_ESC; stuff_redo(&esc, 1); }
			return 0;
		}
		stop_insert(cur(), 1, nomove);
	}
	/* when an autoindent was removed, curswant stays after the indent */
	if (!restart_edit && temp == (long)W->col) set_curswant = 1;
	B->mark[MARK_CARET] = (Mark){ W->line, W->col, 1 };   /* the '^ mark */
	if (!nomove && (W->col != 0 || cur().coladd > 0) && (!restart_edit || (gchar_cursor() == 0 && !VIsual_active))) {
		if (cur().coladd > 0) {
			oneleft();
			if (restart_edit) { Pos p = cur(); p.coladd++; setcur(p); }
		} else {
			W->col--;
			W->col = (size_t)head(ml_get((long)W->line), (long)W->col);
		}
	}
	E->mode = MODE_NORMAL;
	E->ks.replace = 0;
	if (restore_restart && !restart_edit) restart_edit = restart_save;
	restore_restart = 0;
	if (ins_at_eol) o_lnum = (long)W->line;   /* edit() at its end: any insert, not only CTRL-O's */
	insert_block_done(Insstart);
	change_done();
	virtual_op = -1;          /* op_change() and op_insert() return */
	return 1;
}

/* CTRL-G u: a new undoable change starts */
static void ctrl_g_u(void)
{
	undo_close(B->undo);
	ins_need_undo = 1;
	update_Insstart_orig = 0;
	Insstart = cur();
}


static struct { int on, cc, i, hex, octal, unicode; } lit;   /* literal_key()'s */
static int reg_literally;   /* CTRL-R CTRL-R, CTRL-O or CTRL-P */

/* insert_special(): a character after CTRL-V goes in as it is; a special
   key as its name */
static void insert_special(int c)
{
	static const struct { int key; const char *s; } name[] = { { KEY_UP, "<Up>" }, { KEY_DOWN, "<Down>" }, { KEY_LEFT, "<Left>" },
		{ KEY_RIGHT, "<Right>" }, { KEY_DEL, "<Del>" }, { KEY_HOME, "<Home>" }, { KEY_END, "<End>" }, { KEY_PGUP, "<PageUp>" }, { KEY_PGDN, "<PageDown>" },
		{ KEY_S_TAB, "<S-Tab>" }, { KEY_BS, "<BS>" } };
	if (c >= KEY_UP || (c == KEY_BS && !lit.i && !key_stuffed)) {   /* Backspace, not CTRL-V 127 or its repeat */
		size_t k = 0;
		while (k < sizeof name / sizeof *name && name[k].key != c) k++;
		if (k == sizeof name / sizeof *name) return;
		const char *p = name[k].s;
		long n = (long)strlen(p) - 1;
		if (stop_arrow()) return;
		ins_bytes(p, n);
		for (long i = 0; i < n; i++) redo_append(p[i]);
		insertchar('>', 0, 0);
		return;
	}
	if (!stop_arrow()) insertchar(c, 0, 1);
}

/* mc_ins_save_state(): a replay at another cursor runs an insert of its
   own inside the primary's: it starts clean, and the primary's comes back
   after it.  All of it, as Neovim saves its whole Ins and edit() keeps the
   rest in its locals, which are statics here: not each shown to matter */
#define INS_STATE X(restart_edit) X(arrow_used) X(did_ai_flag) X(ins_at_eol) X(cmdchar_s) \
	X(did_restart_edit) X(update_Insstart_orig) X(ins_need_undo) X(inserted_space) X(lastc) \
	X(wait_for) X(batch_len) X(check_owed) X(count_s) X(ai_col) X(new_insert_skip) X(o_lnum) \
	X(Insstart) X(Insstart_orig) X(old_indent) X(restart_save) X(restore_restart) X(reg_literally) X(lit)
void ins_state(int save)
{
#define X(v) __typeof__(v) v;
	static struct { INS_STATE } s;
#undef X
#define X(v) s.v = v;
	if (save) { INS_STATE return; }
#undef X
#define X(v) v = s.v;
	INS_STATE
#undef X
}

/* the CTRL-R, CTRL-G or CTRL-V that waits for the key after it, or 0 */
int ins_waiting(void) { return lit.on ? 22 : wait_for; }

/* get_literal(), one key at a time, the first one with first: CTRL-V then a
   character, or a decimal (3 digits), octal (o, 3), hex (x, 2) or Unicode
   (u 4, U 8) code.  0 while it wants another key, 2 for a key taken as it
   is, else 1; *c is the character and *k the key that ended a short code,
   to be handled after it (vungetc()), or 0 */
int literal(int *k, int *c, int first)
{
	if (first) memset(&lit, 0, sizeof lit);
	int brk = 0, nc = *k;
	if (nc == 'x' || nc == 'X') lit.hex = 1;
	else if (nc == 'o' || nc == 'O') lit.octal = 1;
	else if (nc == 'u' || nc == 'U') lit.unicode = nc;
	else {
		int d = nc >= '0' && nc <= '9' ? nc - '0' : nc >= 'a' && nc <= 'f' ? nc - 'a' + 10 : nc >= 'A' && nc <= 'F' ? nc - 'A' + 10 : -1;
		if (lit.hex || lit.unicode) { if (d < 0) brk = 1; else if (lit.cc <= 0x10FFFF) lit.cc = lit.cc * 16 + d; }
		else if (lit.octal) { if (d < 0 || d > 7) brk = 1; else lit.cc = lit.cc * 8 + d; }
		else { if (d < 0 || d > 9) brk = 1; else lit.cc = lit.cc * 10 + d; }
		if (!brk) lit.i++;
	}
	if (!brk) {
		if (lit.cc > 255 && !lit.unicode) lit.cc = 255;
		nc = 0;
		if (lit.hex ? lit.i < 2 : lit.unicode ? lit.i < (lit.unicode == 'u' ? 4 : 8) : lit.i < 3) return 0;
	}
	*c = lit.i ? lit.cc : nc;
	*k = lit.i ? nc : 0;
	return 1 + !lit.i;
}

static void literal_key(int nc, int pending)
{
	int cc;
	if (!literal(&nc, &cc, 0)) return;
	lit.on = 0;
	/* NUL is stored as NL, which this buffer cannot hold in a line */
	/* a code typed past U+10FFFF: Neovim writes bytes that are not UTF-8
	   (README); a special key (lit.i 0) inserts its name */
	if (cc != 0 && cc != '\n' && (lit.i == 0 || cc <= 0x10FFFF)) insert_special(cc);
	if (E->mode == MODE_INSERT) insert_check(pending);
	if (nc) insert_key(nc, pending);
}

/* in_cinkeys() with indent/go.vim's 'indentkeys': the key just typed indents
   its line anew: {, }, ), ] or # as the line's first (white), a : anywhere,
   the e of an else that starts the line */
static int go_key(int c, int white)
{
	const char *s = ml_get((long)W->line);
	return c == ':' || (white && has("{})]#", c)) || (c == 'e' && W->col >= 4 && s + strspn(s, " \t") == s + W->col - 4 && !strncmp(s + W->col - 4, "else", 4));
}

void insert_key(int k, int pending)
{
	int c = k;
	if (c >= KEY_PASTE) lit.on = wait_for = 0;   /* no key's argument */
	if (lit.on) { literal_key(c, pending); return; }
	if (wait_for) {
		int w = wait_for;
		wait_for = 0;
		if (w == 18 && !reg_literally && (c == 18 || c == 15 || c == 16)) {
			reg_literally = c;     /* a third key names the register */
			wait_for = 18;
			return;
		}
		if (w == 18) {        /* CTRL-R {register} */
			int lit = reg_literally;
			reg_literally = 0;
			if (!insert_reg(c, lit)) { /* vim_beep(): no flush */ }
			inserted_space = 0;
		} else if (w == 7) {  /* CTRL-G */
			if (c == 'u') ctrl_g_u();
		}
		c = w;   /* lastc is the command: ins_reg() reads its register itself */
		goto post;
	}
	/* inside insertchar()'s string: no key handling, and Neovim's edit()
	   runs insert_check() once for the string, not per character, which
	   keeps a long line from costing its length per key */
	if (batch_len && c >= ' ' && c < 0x7f && c != '0' && c != '^') {
		insertchar(c, pending, 0);
		check_owed = 1;
		return;
	}
	if (check_owed) { check_owed = 0; insert_check(1); }
	batch_len = 0;
	switch (c) {
	case KEY_ESC: case KEY_CTRL_C:
		if (c == KEY_CTRL_C && key_typed) count_s = 0, insert_block_drop();   /* got_int: neither is repeated */
		/* when the count repeats the insert, its CTRL-D sees the Esc
		   before it, not a typed 0 or ^ ("2a C-d ^ Esc" gives ^^) */
		lastc = c;
		/* edit() returns to normal_cmd(), which may start it again */
		if (ins_esc(0)) restart_insert();
		else insert_check(1);   /* edit()'s loop starts state_enter() again */
		return;
	case 15:                  /* CTRL-O: one Normal mode command */
		restart_edit = replacing() ? 'R' : 'I';
		ins_at_eol = !virtual_active() && gchar_cursor() == 0;   /* ins_ctrl_o(): with virtualedit the column stays */
		count_s = 0;
		ins_esc(0);
		return;
	case 0: case 1:           /* CTRL-@ and CTRL-A: the last insert again */
		if (!stuff_inserted(0, 1, c == 1) && c != 1) { ins_esc(0); return; }
		inserted_space = 0;
		break;
	case 18: case 7: wait_for = c; return;
	case 19: if (!key_stuffed) lsp_go("textDocument/signatureHelp", NULL); return;   /* 0.11's default i_CTRL-S */
	case 22: case 17:         /* CTRL-V and CTRL-Q: the next key literally */
		redo_append(22);
		memset(&lit, 0, sizeof lit);
		lit.on = 1;
		return;
	case 4: case 20: ins_shift(c); inserted_space = 0; break;
	case KEY_BS: case 8: ins_bs(c, BACKSPACE_CHAR); break;
	case KEY_DEL: ins_del(); break;
	/* 0.12's default mappings put CTRL-G u before CTRL-W and CTRL-U; keys
	   read from the stuff buffers (redo, a repeated insert) are not mapped
	   (vgetorpeek() returns read_readbuffers() before mapping) */
	case 23: if (!key_stuffed) ctrl_g_u(); ins_bs(c, BACKSPACE_WORD); break;
	case 21: if (!key_stuffed) ctrl_g_u(); ins_bs(c, BACKSPACE_LINE); inserted_space = 0; break;
	case KEY_LEFT: {
		Pos t = cur();
		if (oneleft()) start_arrow(t);
		break;
	}
	case KEY_RIGHT:
		if (gchar_cursor() != 0 || virtual_active()) {
			start_arrow(cur());
			set_curswant = 1;
			if (virtual_active()) oneright();
			else W->col += (size_t)clen(ml_get((long)W->line), ml_len((long)W->line), (long)W->col);
		}
		break;
	case KEY_UP: case KEY_DOWN: {
		Pos t = cur();
		if (c == KEY_UP ? cursor_up(1) : cursor_down(1)) start_arrow(t), can_cindent = 1;
		break;
	}
	case KEY_HOME: case KEY_END: {   /* ins_home(), ins_end() */
		Pos t = cur();
		coladvance(c == KEY_HOME ? 0 : MAXCOL);
		W->want = c == KEY_HOME ? 0 : WANT_EOL;
		start_arrow(t);
		break;
	}
	case KEY_PGUP: case KEY_PGDN: {
		Pos t = cur();
		if (!page_done(core_scroll_page(E, c == KEY_PGDN ? 1 : -1, 1))) start_arrow(t), can_cindent = 1;
		break;
	}
	case 10: case 13: ins_eol(); inserted_space = 0; break;
	case KEY_S_TAB:   /* an unmapped <S-Tab> is a Tab (insert_handle_key's K_S_TAB) */
	case KEY_TAB:
		inserted_space = 0;
		if (!go_buf()) { ins_tab(); break; }
		c = '\t';   /* without 'expandtab' a character like any other */
		/* fall through */
	default:
		/* insert_handle_key() goes to normalchar for CTRL-B, F, L, Z, backslash and _
		   outside CTRL-X mode; the other control keys are commands here or
		   not built (completion, digraphs) */
		if (c < ' ' && !has("\t\x02\x06\x0c\x1a\x1c\x1f", c)) break;
		if (c >= KEY_PASTE) { ins_paste(); break; }
		if (c >= KEY_MOUSE) { ins_mouse(c); break; }   /* ins_mouse(), ins_mousescroll() */
		if (c >= KEY_UP) break;
		if (c == ' ') inserted_space = 1;
		int white = inindent();
		if (stop_arrow()) break;
		insertchar(c, pending, 0);
		if (white && (c == ' ' || c == '\t')) can_cindent = 0;
		if (can_cindent && go_buf() && go_key(c, white)) fix_indent();
	}
post:
	if (arrow_used) inserted_space = 0;
	lastc = c;
	if (E->mode == MODE_INSERT) insert_check(pending);
}

/* ---- the last insert: CTRL-A, ". and "." with a register ---- */

/* stuff_inserted(): the last insert as typed keys, count times, after
   command character c (0: none), with an Esc unless no_esc */
int stuff_inserted(int c, long count, int no_esc)
{
	if (!last_ins) { core_msg(E, "E29: No inserted text yet"); return 0; }
	const int *k = last_ins + last_ins_skip;
	long n = last_ins_n - last_ins_skip;
	for (long i = n; i-- > 0;)
		if (k[i] == KEY_ESC) { n = i; break; }
	/* a trailing 0 or ^ would make a later CTRL-D special: Neovim quotes it,
	   as <C-V>048 and <C-V>^, when no Esc follows or CTRL-D starts it */
	int last = 0;
	if (n > 0 && (k[n - 1] == '0' || k[n - 1] == '^') && (no_esc || (k[0] == 4 && count > 1))) last = k[--n];
	int *b = malloc(sizeof(int) * (size_t)((n + 4) * (count > 0 ? count : 1) + 2));
	if (!b) return 0;
	long m = 0;
	if (c) b[m++] = c;
	do {
		memcpy(b + m, k, sizeof(int) * (size_t)n); m += n;
		if (last) b[m++] = 22;
		if (last == '0') { b[m++] = '0'; b[m++] = '4'; b[m++] = '8'; }
		else if (last) b[m++] = '^';
	} while (--count > 0);
	if (!no_esc) b[m++] = KEY_ESC;
	stuff(b, m);
	free(b);
	return 1;
}

/* the keys of "." (get_last_insert_save(): without the final Esc) */
long last_insert_keys(const int **k)
{
	if (!last_ins) return -1;
	*k = last_ins + last_ins_skip;
	long n = last_ins_n - last_ins_skip;
	if (n > 0 && (*k)[n - 1] == KEY_ESC) n--;
	return n;
}

/* set_last_insert(): after "r", ". holds the character */
void set_last_insert(int c)
{
	free(last_ins);
	last_ins = malloc(sizeof(int) * 3);
	last_ins_n = last_ins_skip = 0;
	if (!last_ins) return;
	if (c < ' ' || c == 0x7f) last_ins[last_ins_n++] = 22;
	last_ins[last_ins_n++] = c;
	last_ins[last_ins_n++] = KEY_ESC;
}
