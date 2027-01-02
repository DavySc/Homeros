/* Motions and text objects: Neovim 0.12's textobject.c and search.c
   (fwd_word() and friends, findsent(), findpar(), findmatchlimit(),
   searchc(), current_*()), on the positions of buf.c. */
#include <string.h>
#include "k.h"
#include "racket.h"
#include "uni.h"

/* utf_class() (mbyte.c) for characters above Latin-1: the intervals where
   it is not 2 (a word character), generated from nvim 0.12's charclass()
   over every code point by gen_class.lua (emoji are 3, CJK and other
   scripts their own class). */
static const struct { unsigned first, last, cls; } classes[] = {
#include "class.inc"
};

/* 'lisp': on in a Racket buffer, as Neovim's indent/racket.vim sets it */
int lisp(void) { return racket_buf(B); }
/* a Go buffer: ftplugin/go.vim's noexpandtab, shiftwidth and softtabstop 0
   ('tabstop', 8) and indent/go.vim's 'indentexpr' */
int go_buf(void) { return is_ft(".go"); }
/* FEATURES' 4; a Racket buffer 2, as ftplugin/racket.vim sets (Davy, 2026-12-02) */
long sw(void) { return lisp() ? 2 : go_buf() ? 8 : 4; }

long put_white(char *b, long v, long to)
{
	long n = 0;
	for (int tabs = go_buf(); tabs && v - v % 8 + 8 <= to; v += 8 - v % 8) b[n++] = '\t';
	for (; v < to; v++) b[n++] = ' ';
	return n;
}

/* get_leader_len() of s[0, n) with Racket's 'comments' :;;;;,:;;;,:;;,:;
   or Go's :// (no flags: one part, no nesting; Go's three-part one is not
   looked for): its indent, up to four ; or the //, and with space the white
   space after them; 0 without a leader */
long comment_leader(const char *s, long n, int space)
{
	long i = 0, k;
	while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
	if (go_buf()) k = n - i > 1 && s[i] == '/' && s[i + 1] == '/' ? i + 2 : i;
	else for (k = i; k < n && k - i < 4 && s[k] == ';'; k++) {}
	if (k == i) return 0;
	while (space && k < n && (s[k] == ' ' || s[k] == '\t')) k++;
	return k;
}

/* cls() with 'iskeyword' below 0x100: @,48-57,_,192-255 ('@' adds µ), or
   in a Racket buffer ftplugin/racket.vim's @,!,#-',*-:,<-Z,a-z,~,_,94,
   which leaves out × and ÷, plus the - 'lisp' adds */
int cls_of(int c)
{
	if (c == ' ' || c == '\t' || c == 0 || c == 0xa0) return 0;
	if (c < 0x100) {
		int w = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == 0xb5 || c >= 0xc0;
		/* Racket's 'iskeyword' differs only for these, so only they ask */
		if ((w ? c == 0xd7 || c == 0xf7 : c > ' ' && c < 0x7f && !strchr("\"();[\\]`{|}", c)) && lisp()) w = !w;
		return w ? 2 : 1;
	}
	int bot = 0, top = (int)(sizeof classes / sizeof *classes) - 1;
	while (top >= bot) {
		int mid = (bot + top) / 2;
		if (classes[mid].last < (unsigned)c) bot = mid + 1;
		else if (classes[mid].first > (unsigned)c) top = mid - 1;
		else return (int)classes[mid].cls;
	}
	return 2;
}

static int cls_bigword;

static int cls(void)
{
	int c = gchar_cursor();
	if (c == ' ' || c == '\t' || c == 0) return 0;
	c = cls_of(c);
	if (c != 0 && cls_bigword) return 1;
	return c;
}

static int cursor_lineempty(void) { return W->col == 0 && lineempty((long)W->line); }

/* the word motions start without coladd */
static void words(int bigword)
{
	cls_bigword = bigword;
	setcur((Pos){ (long)W->line, (long)W->col, 0 });
}

/* fwd_word() and end_word() in a closed fold: from its last line's last
   character */
static void fold_last(void)
{
	long l = (long)W->line;
	if (has_folding(l, NULL, &l)) W->line = (size_t)l, coladvance(MAXCOL);
}

int fwd_word(long count, int bigword, int eol)
{
	words(bigword);
	while (--count >= 0) {
		fold_last();
		int sclass = cls(), last_line = (long)W->line + 1 == nlines();
		int i = inc_cursor();
		if (i == -1 || (i >= 1 && last_line)) return 0;
		if (i >= 1 && eol && count == 0) return 1;
		if (sclass != 0)
			while (cls() == sclass) {
				i = inc_cursor();
				if (i == -1 || (i >= 1 && eol && count == 0)) return 1;
			}
		while (cls() == 0) {
			if (cursor_lineempty()) break;
			i = inc_cursor();
			if (i == -1 || (i >= 1 && eol && count == 0)) return 1;
		}
	}
	return 1;
}

static int skip_chars(int cclass, int dir)
{
	while (cls() == cclass)
		if ((dir == FORWARD ? inc_cursor() : dec_cursor()) == -1) return 1;
	return 0;
}

int bck_word(long count, int bigword, int stop)
{
	words(bigword);
	while (--count >= 0) {
		/* in closed folds: from their first line's start */
		long l = (long)W->line;
		if (has_folding(l, &l, NULL)) W->line = (size_t)l, W->col = 0;
		int sclass = cls();
		if (dec_cursor() == -1) return 0;
		if (!stop || sclass == cls() || sclass == 0) {
			while (cls() == 0) {
				if (cursor_lineempty()) goto finished;
				if (dec_cursor() == -1) return 1;
			}
			if (skip_chars(cls(), BACKWARD)) return 1;
		}
		inc_cursor();
finished:
		stop = 0;
	}
	return 1;
}

int end_word(long count, int bigword, int stop, int empty)
{
	words(bigword);
	while (--count >= 0) {
		fold_last();
		int sclass = cls();
		if (inc_cursor() == -1) return 0;
		if (cls() == sclass && sclass != 0) {
			if (skip_chars(sclass, FORWARD)) return 0;
		} else if (!stop || sclass == 0) {
			while (cls() == 0) {
				if (empty && cursor_lineempty()) goto finished;
				if (inc_cursor() == -1) return 0;
			}
			if (skip_chars(cls(), FORWARD)) return 0;
		}
		dec_cursor();
finished:
		stop = 0;
	}
	return 1;
}

int bckend_word(long count, int bigword, int eol)
{
	words(bigword);
	while (--count >= 0) {
		int i, sclass = cls();
		if ((i = dec_cursor()) == -1) return 0;
		if (eol && i == 1) return 1;
		if (sclass != 0)
			while (cls() == sclass)
				if ((i = dec_cursor()) == -1 || (eol && i == 1)) return 1;
		while (cls() == 0) {
			if (cursor_lineempty()) break;
			if ((i = dec_cursor()) == -1 || (eol && i == 1)) return 1;
		}
	}
	return 1;
}

static void back_in_line(void)
{
	int sclass = cls();
	for (;;) {
		if (W->col == 0) break;
		dec_cursor();
		if (cls() != sclass) { inc_cursor(); break; }
	}
}

static int is_white(int c) { return c == ' ' || c == '\t'; }

static void find_first_blank(Pos *posp)
{
	while (decl(posp) != -1) {
		int c = gchar(*posp);
		if (!is_white(c)) { incl(posp); break; }
	}
}

/* 'paragraphs' and 'sections' at their defaults: nroff macros */
static int inmacro(const char *opt, const char *s)
{
	const char *m;
	for (m = opt; m[0]; m++) {
		if ((m[0] == s[0] || (m[0] == ' ' && (s[0] == 0 || s[0] == ' ')))
		    && (m[1] == s[1] || ((m[1] == 0 || m[1] == ' ') && (s[0] == 0 || s[1] == 0 || s[1] == ' '))))
			break;
		m++;
		if (m[0] == 0) break;
	}
	return m[0] != 0;
}

int startPS(long l, int para, int both)
{
	const char *s = ml_get(l);
	if ((unsigned char)*s == para || *s == '\f' || (both && *s == '}')) return 1;
	if (*s == '.' && (inmacro("SHNHH HUnhsh", s + 1) || (!para && inmacro("IPLPPPQPP TPHPLIPpLpItpplpipbp", s + 1))))
		return 1;
	return 0;
}

int findsent(int dir, long count)
{
	int c, noskip = 0;
	int (*func)(Pos *) = dir == FORWARD ? incl : decl;
	Pos pos = cur();
	while (count--) {
		Pos prev_pos = pos;
		if (gchar(pos) == 0) {
			do if (func(&pos) == -1) break;
			while (gchar(pos) == 0);
			if (dir == FORWARD) goto found;
		} else if (dir == FORWARD && pos.col == 0 && startPS(pos.lnum, 0, 0)) {
			if (pos.lnum + 1 == nlines()) return 0;
			pos.lnum++;
			goto found;
		} else if (dir == BACKWARD) decl(&pos);
		int found_dot = 0;
		while (c = gchar(pos), is_white(c) || has(".!?)]\"'", c)) {
			Pos tpos = pos;
			if (decl(&tpos) == -1 || (lineempty(tpos.lnum) && dir == FORWARD)) break;
			if (found_dot) break;
			if (has(".!?", c)) found_dot = 1;
			if (has(")]\"'", c) && !has(".!?)]\"'", gchar(tpos))) break;
			decl(&pos);
		}
		long startlnum = pos.lnum;
		for (;;) {
			c = gchar(pos);
			if (c == 0 || (pos.col == 0 && startPS(pos.lnum, 0, 0))) {
				if (dir == BACKWARD && pos.lnum != startlnum) pos.lnum++;
				break;
			}
			if (c == '.' || c == '!' || c == '?') {
				Pos tpos = pos;
				do if ((c = inc(&tpos)) == -1) break;
				while (has(")]\"'", c = gchar(tpos)));
				if (c == -1 || c == ' ' || c == '\t' || c == 0) {
					pos = tpos;
					if (gchar(pos) == 0) inc(&pos);
					break;
				}
			}
			if (func(&pos) == -1) {
				if (count) return 0;
				noskip = 1;
				break;
			}
		}
found:
		while (!noskip && ((c = gchar(pos)) == ' ' || c == '\t'))
			if (incl(&pos) == -1) break;
		if (eq(prev_pos, pos)) {
			if (func(&pos) == -1) {
				if (count) return 0;
				break;
			}
			count++;
		}
	}
	setpcmark();
	setcur(pos);
	return 1;
}

int findpar(int *pincl, int dir, long count, int what, int both)
{
	long curr = (long)W->line;
	while (count--) {
		int did_skip = 0;
		for (int first = 1;; first = 0) {
			if (*ml_get(curr)) did_skip = 1;
			/* a closed fold is skipped whole, first */
			long a, b;
			int skipped = first && has_folding(curr, &a, &b);
			if (skipped) curr = (dir > 0 ? b : a) + dir;
			if (!first && did_skip && startPS(curr, what, both)) break;
			if (skipped) curr -= dir;
			if ((curr += dir) < 0 || curr >= nlines()) {
				if (count) return 0;
				curr -= dir;
				break;
			}
		}
	}
	setpcmark();
	if (both && *ml_get(curr) == '}') curr++;
	W->line = (size_t)curr;
	if (curr + 1 == nlines() && what != '}' && dir == FORWARD) {
		long n = ml_len(curr);
		W->col = (size_t)n;
		if (n != 0) {
			W->col = (size_t)head(ml_get(curr), n - 1);
			*pincl = 1;
		}
	} else W->col = 0;
	return 1;
}

/* ---- % ---- */

/* 'matchpairs', each pair followed by a comma for the loop below; the
   text objects add <:> (nv_object()) */
const char *p_mps = "(:),{:},[:],";

static void find_mps_values(int *initc, int *findc, int *backwards, int switchit)
{
	for (const char *p = p_mps; *p; p += 4) {
		if (p[0] == *initc) {
			if (switchit) { *findc = *initc; *initc = p[2]; *backwards = 1; }
			else { *findc = p[2]; *backwards = 0; }
			return;
		}
		if (p[2] == *initc) {
			if (switchit) { *findc = *initc; *initc = p[0]; *backwards = 0; }
			else { *findc = p[0]; *backwards = 1; }
			return;
		}
	}
}

static int check_prevcol(const char *linep, long col, int ch, long *prevcol)
{
	col--;
	if (col > 0) col = head(linep, col);
	if (prevcol) *prevcol = col;
	return col >= 0 && (unsigned char)linep[col] == ch;
}

/* skip_string() (indent_c.c): past C's character and string literals,
   concatenated ones too, and raw strings R"d(...)d" */
static const char *skip_string(const char *p)
{
	for (;; p++) {
		if (p[0] == '\'') {
			if (p[1] == 0) break;
			int i = 2;
			if (p[1] == '\\' && p[2] != 0) {
				i++;
				while (p[i - 1] >= '0' && p[i - 1] <= '9') i++;
			}
			if (p[i - 1] != 0 && p[i] == '\'') { p += i; continue; }
		} else if (p[0] == '"') {
			for (++p; p[0]; p++) {
				if (p[0] == '\\' && p[1] != 0) p++;
				else if (p[0] == '"') break;
			}
			if (p[0] == '"') continue;
		} else if (p[0] == 'R' && p[1] == '"') {
			const char *delim = p + 2, *paren = strchr(delim, '(');
			if (paren) {
				size_t n = (size_t)(paren - delim);
				for (p += 3; *p; p++)
					if (p[0] == ')' && !strncmp(p + 1, delim, n) && p[n + 1] == '"') { p += n + 1; break; }
				if (p[0] == '"') continue;
			}
		}
		break;
	}
	if (!*p) --p;
	return p;
}

/* is_pos_in_string() (indent_c.c) */
static int in_string(const char *line, long col)
{
	const char *p;
	for (p = line; *p && p - line < col; p++) p = skip_string(p);
	return p - line > col;
}

/* check_linecomment(): where a "//" comment, or with 'lisp' a ";" one,
   starts outside a string */
static long check_linecomment(const char *line)
{
	const char *p = line;
	if (lisp()) {
		int in_str = 0;
		for (p = strchr(p, ';') ? strpbrk(p, "\";") : NULL; p; p = strpbrk(p + 1, "\";")) {
			if (*p == '"') {
				if (in_str) { if (p[-1] != '\\') in_str = 0; }
				else if (p == line || (p - line >= 2 && p[-1] != '\\' && p[-2] != '#')) in_str = 1;
			} else if (!in_str && (p - line < 2 || (p[-1] != '\\' && p[-2] != '#')) && !in_string(line, p - line)) break;
		}
		return p ? (long)(p - line) : MAXCOL;
	}
	while ((p = strchr(p, '/')) != NULL) {
		if (p[1] == '/' && (p == line || p[-1] != '*' || p[1] != '*')) {
			/* an odd number of double quotes before it: inside a string */
			int inq = 0;
			for (const char *q = line; q < p; q++) {
				if (*q == '\\' && q[1]) q++;
				else if (*q == '"') inq = !inq;
			}
			if (!inq) break;
		}
		p++;
	}
	return p ? (long)(p - line) : MAXCOL;
}

static const char *skipwhite(const char *s) { while (*s == ' ' || *s == '\t') s++; return s; }

int findmatch(Pos *out, int initc) { return findmatchlimit(out, initc, 0); }

static int cpo_match;   /* 'cpoptions' has "%": quotes are not special */

int findmatchlimit(Pos *out, int initc, int flags)
{
	Pos pos = cur(), match_pos = { 0, 0, 0 };
	pos.coladd = 0;
	int findc = 0, count = 0, backwards = 0, inquote = 0, hash_dir = 0, comment_dir = 0;
	int ignore_cend = 0, match_escaped = 0, dir;
	long comment_col = MAXCOL;
	const char *linep = ml_get(pos.lnum), *ptr;
	dir = flags & FM_BACKWARD ? BACKWARD : flags & FM_FORWARD ? FORWARD : 0;
	if (initc == '/' || initc == '*') {
		comment_dir = dir;
		if (initc == '/') ignore_cend = 1;
		backwards = dir != FORWARD;
		initc = 0;
	} else if (initc != '#' && initc != 0) {
		find_mps_values(&initc, &findc, &backwards, 1);
		if (dir) backwards = dir != FORWARD;
		if (findc == 0) return 0;
	} else {
		if (initc == '#') hash_dir = dir;
		else {
			ptr = skipwhite(linep);
			if (*ptr == '#' && pos.col <= (long)(ptr - linep)) {
				ptr = skipwhite(ptr + 1);
				if (!strncmp(ptr, "if", 2) || !strncmp(ptr, "endif", 5) || !strncmp(ptr, "el", 2)) hash_dir = 1;
			} else if (linep[pos.col] == '/') {
				if (linep[pos.col + 1] == '*') { comment_dir = FORWARD; backwards = 0; pos.col++; }
				else if (pos.col > 0 && linep[pos.col - 1] == '*') { comment_dir = BACKWARD; backwards = 1; pos.col--; }
			} else if (linep[pos.col] == '*') {
				if (linep[pos.col + 1] == '/') { comment_dir = BACKWARD; backwards = 1; }
				else if (pos.col > 0 && linep[pos.col - 1] == '/') { comment_dir = FORWARD; backwards = 0; }
			}
			if (!hash_dir && !comment_dir) {
				long len = ml_len(pos.lnum);
				if (linep[pos.col] == 0 && pos.col) pos.col--;
				for (;;) {
					initc = (unsigned char)linep[pos.col];
					if (initc == 0) break;
					find_mps_values(&initc, &findc, &backwards, 0);
					if (findc) break;
					pos.col += clen(linep, len, pos.col);
				}
				if (!findc) {
					if (*skipwhite(linep) == '#') hash_dir = 1;
					else return 0;
				} else {
					int bslcnt = 0;
					for (long col = pos.col; check_prevcol(linep, col, '\\', &col);) bslcnt++;
					match_escaped = bslcnt & 1;
				}
			}
		}
		if (hash_dir) {
			if (initc != '#') {
				ptr = skipwhite(skipwhite(linep) + 1);
				if (!strncmp(ptr, "if", 2) || !strncmp(ptr, "el", 2)) hash_dir = 1;
				else if (!strncmp(ptr, "endif", 5)) hash_dir = -1;
				else return 0;
			}
			pos.col = 0;
			for (;;) {
				if (hash_dir > 0) { if (pos.lnum + 1 == nlines()) break; }
				else if (pos.lnum == 0) break;
				pos.lnum += hash_dir;
				linep = ml_get(pos.lnum);
				ptr = skipwhite(linep);
				if (*ptr != '#') continue;
				pos.col = (long)(ptr - linep);
				ptr = skipwhite(ptr + 1);
				if (hash_dir > 0) {
					if (!strncmp(ptr, "if", 2)) count++;
					else if (!strncmp(ptr, "el", 2)) { if (count == 0) goto ok_line; }
					else if (!strncmp(ptr, "endif", 5)) { if (count == 0) goto ok_line; count--; }
				} else {
					if (!strncmp(ptr, "if", 2)) { if (count == 0) goto ok_line; count--; }
					else if (initc == '#' && !strncmp(ptr, "el", 2)) { if (count == 0) goto ok_line; }
					else if (!strncmp(ptr, "endif", 5)) count++;
				}
			}
			return 0;
ok_line:
			*out = pos;
			return 2;     /* linewise (oap->motion_type = kMTLineWise) */
		}
	}
	int do_quotes = -1, at_start = 0, start_in_quotes = -1;
	/* with 'lisp' a ";" comment is skipped, unless the search starts in
	   it, which it then does not leave */
	int lsp = lisp(), lispcomm = 0;
	if ((backwards && comment_dir) || lsp) comment_col = check_linecomment(linep);
	if (lsp && comment_col != MAXCOL && pos.col > comment_col) lispcomm = 1;
	for (;;) {
		if (backwards) {
			if (lispcomm && pos.col < comment_col) break;
			if (pos.col == 0) {
				if (pos.lnum == 0) break;
				pos.lnum--;
				linep = ml_get(pos.lnum);
				pos.col = ml_len(pos.lnum);
				do_quotes = -1;
				if (comment_dir || lsp) comment_col = check_linecomment(linep);
				if (lsp && comment_col != MAXCOL) pos.col = comment_col;
			} else {
				pos.col--;
				pos.col = head(linep, pos.col);
			}
		} else {
			if (linep[pos.col] == 0 || (lsp && comment_col != MAXCOL && pos.col == comment_col)) {
				if (pos.lnum + 1 == nlines() || lispcomm) break;
				pos.lnum++;
				linep = ml_get(pos.lnum);
				pos.col = 0;
				do_quotes = -1;
				if (lsp) comment_col = check_linecomment(linep);
			} else pos.col += clen(linep, ml_len(pos.lnum), pos.col);
		}
		if (pos.col == 0 && (flags & FM_BLOCKSTOP) && (linep[0] == '{' || linep[0] == '}')) {
			if (linep[0] == findc && count == 0) goto found;
			break;
		}
		if (comment_dir) {
			if (comment_dir == FORWARD) {
				if (linep[pos.col] == '*' && linep[pos.col + 1] == '/') { pos.col++; goto found; }
			} else {
				if (pos.col == 0) continue;
				else if (linep[pos.col - 1] == '/' && linep[pos.col] == '*'
				         && (pos.col == 1 || linep[pos.col - 2] != '*') && pos.col < comment_col) {
					count++;
					match_pos = pos;
					match_pos.col--;
				} else if (linep[pos.col - 1] == '*' && linep[pos.col] == '/') {
					if (count > 0) pos = match_pos;
					else if (pos.col > 1 && linep[pos.col - 2] == '/' && pos.col <= comment_col) pos.col -= 2;
					else if (ignore_cend) continue;
					else return 0;
					goto found;
				}
			}
			continue;
		}
		if (cpo_match) do_quotes = 0;
		else if (do_quotes == -1) {
			const char *p;
			at_start = do_quotes;
			for (p = linep; *p; p++) {
				if (p == linep + pos.col + backwards) at_start = do_quotes & 1;
				if (*p == '"' && (p == linep || p[-1] != '\'' || p[1] != '\'')) do_quotes++;
				if (*p == '\\' && p[1] != 0) p++;
			}
			do_quotes &= 1;
			if (!do_quotes) {
				inquote = 0;
				if (p > linep && p[-1] == '\\') {
					do_quotes = 1;
					if (start_in_quotes == -1) { inquote = 1; start_in_quotes = 1; }
					else if (backwards) inquote = 1;
				}
				if (pos.lnum > 0) {
					const char *pl = ml_get(pos.lnum - 1);
					long pn = ml_len(pos.lnum - 1);
					if (*pl && pl[pn - 1] == '\\') {
						do_quotes = 1;
						if (start_in_quotes == -1) {
							inquote = at_start;
							if (inquote) start_in_quotes = 1;
						} else if (!backwards) inquote = 1;
					}
					linep = ml_get(pos.lnum);
				}
			}
		}
		if (start_in_quotes == -1) start_in_quotes = 0;
		int c = (unsigned char)linep[pos.col];
		switch (c) {
		case 0:
			if (pos.col == 0 || linep[pos.col - 1] != '\\') { inquote = 0; start_in_quotes = 0; }
			break;
		case '"':
			if (do_quotes) {
				long col;
				for (col = pos.col - 1; col >= 0; col--) if (linep[col] != '\\') break;
				if (((pos.col - 1 - col) & 1) == 0) { inquote = !inquote; start_in_quotes = 0; }
			}
			break;
		case '\'':
			if (initc != '\'' && findc != '\'') {
				if (backwards) {
					if (pos.col > 1) {
						if (linep[pos.col - 2] == '\'') { pos.col -= 2; break; }
						else if (linep[pos.col - 2] == '\\' && pos.col > 2 && linep[pos.col - 3] == '\'') { pos.col -= 3; break; }
					}
				} else if (linep[pos.col + 1]) {
					if (linep[pos.col + 1] == '\\' && linep[pos.col + 2] && linep[pos.col + 3] == '\'') { pos.col += 3; break; }
					else if (linep[pos.col + 2] == '\'') { pos.col += 2; break; }
				}
			}
			/* fallthrough */
		default:
			/* with 'lisp', #\( and the like are characters */
			if (lsp && strchr("(){}[]", c) && pos.col > 1 && check_prevcol(linep, pos.col, '\\', NULL)
			    && check_prevcol(linep, pos.col - 1, '#', NULL)) break;
			if ((!inquote || start_in_quotes == 1) && (c == initc || c == findc)) {
				int bslcnt = 0;
				for (long col = pos.col; check_prevcol(linep, col, '\\', &col);) bslcnt++;
				if ((bslcnt & 1) == match_escaped) {
					if (c == initc) count++;
					else {
						if (count == 0) goto found;
						count--;
					}
				}
			}
		}
	}
	if (comment_dir == BACKWARD && count > 0) { pos = match_pos; goto found; }
	return 0;
found:
	*out = pos;
	return 1;
}

/* 'lispwords' in a Racket buffer: Neovim's default and indent/racket.vim's
   additions (if taken out), comma-terminated */
static const char lispwords[] =
	"defun,define,defmacro,set!,lambda,case,let,flet,let*,letrec,do,do*,define-syntax,let-syntax,"
	"letrec-syntax,destructuring-bind,defpackage,defparameter,defstruct,deftype,defvar,"
	"do-all-symbols,do-external-symbols,do-symbols,dolist,dotimes,ecase,etypecase,eval-when,labels,"
	"macrolet,multiple-value-bind,multiple-value-call,multiple-value-prog1,multiple-value-setq,"
	"prog1,progv,typecase,unless,unwind-protect,when,with-input-from-string,with-open-file,"
	"with-open-stream,with-output-to-string,with-package-iterator,define-condition,handler-bind,"
	"handler-case,restart-bind,restart-case,with-simple-restart,store-value,use-value,"
	"muffle-warning,abort,continue,with-slots,with-slots*,with-accessors,with-accessors*,defclass,"
	"defmethod,print-unreadable-object,module,module*,module+,parameterize,parameterize*,"
	"let-values,let*-values,letrec-values,local,splicing-let,splicing-letrec,splicing-let-values,"
	"splicing-letrec-values,splicing-local,splicing-parameterize,define/contract,λ,with-handlers,"
	"define-values,opt-lambda,case-lambda,syntax-rules,with-syntax,syntax-case,syntax-parse,"
	"define-for-syntax,define-syntax-parser,define-syntax-parse-rule,define-syntax-class,"
	"define-splicing-syntax-class,syntax/loc,quasisyntax/loc,define-syntax-parameter,"
	"syntax-parameterize,define-signature,unit,unit/sig,compund-unit/sig,"
	"define-values/invoke-unit/sig,define-opt/c,define-syntax-rule,define-test-suite,test-case,"
	"struct,with-input-from-file,with-output-to-file,begin,begin0,place,cond,class,class*,mixin,"
	"interface,class/derived,define/public,define/pubment,define/public-final,define/override,"
	"define/overment,define/override-final,define/augment,define/augride,define/augment-final,"
	"define/private,fresh,run,run*,project,conde,condu,for,for/list,for/fold,for*,for*/list,"
	"for*/fold,for/or,for/and,for*/or,for*/and,for/hash,for/hasheq,for/hasheqv,for/sum,"
	"for/flvector,for*/flvector,for/vector,for*/vector,for/fxvector,for*/fxvector,for*/sum,"
	"for*/hash,for*/hasheq,for*/hasheqv,for/async,for/set,for*/set,for/first,for*/first,for/last,"
	"for*/last,for/stream,for*/stream,for/lists,for*/lists,match,match*,match/values,define/match,"
	"match-lambda,match-lambda*,match-lambda**,match-let,match-let*,match-let-values,"
	"match-let*-values,match-letrec,match-define,match-define-values,let/cc,let/ec,define-flow,"
	"define-switch,flow-lambda,switch-lambda,on,switch,π,λ01,define-qi-syntax,"
	"define-qi-syntax-parser,define-qi-syntax-rule,if-view,case-view,cond-view,list-view,dyn-view,"
	"case/dep,define/obs,define-simple-check,define-binary-check,define-check,with-check-info,";

/* lisp_match(): p starts with one of 'lispwords', then white space or the
   end of the line */
static int lisp_match(const char *p)
{
	for (const char *w = lispwords, *e; *w; w = e + 1) {
		e = strchr(w, ',');
		size_t n = (size_t)(e - w);
		if (!strncmp(w, p, n) && (p[n] == ' ' || p[n] == '\t' || p[n] == 0)) return 1;
	}
	return 0;
}

/* the cells the character at s[i] takes at screen column v, as
   win_charsize() without 'wrap': a byte inside a character, where
   get_lisp_indent() can step, is an illegal one (4) */
static long charsize(const char *s, long n, long i, long v)
{
	unsigned char c = (unsigned char)s[i];
	return c == '\t' ? 8 - v % 8 : c < 0x20 || c == 0x7f ? 2 : uni_width((const unsigned char *)s, (size_t)n, (size_t)i);
}

/* indent/go.vim's GoIndent(): the indent of line l from the nearest line
   above that is not blank */
static int go_case(const char *s, long n)   /* ^\s*\(case .*\|default\):$ */
{
	while (n && (*s == ' ' || *s == '\t')) s++, n--;
	return n && s[n - 1] == ':' && ((n > 5 && !strncmp(s, "case ", 5)) || (n == 8 && !strncmp(s, "default", 7)));
}

long go_indent(long l)
{
	long p = l - 1, n;
	while (p >= 0 && linewhite(p)) p--;
	if (p < 0) return 0;
	long ind = get_indent(p);
	for (int i = 0; i < 2; i++) {   /* the line above, then l, without its comment */
		const char *s = ml_get(i ? l : p), *c = strstr(s, "//");
		n = c ? c - s : (long)strlen(s);
		if (go_case(s, n)) ind += i ? -sw() : sw();
		if (i) { s += strspn(s, " \t"); if (*s == ')' || *s == '}') ind -= sw(); }
		else {
			while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
			if (n && (s[n - 1] == '(' || s[n - 1] == '{')) ind += sw();
		}
	}
	return ind < 0 ? get_indent(l) : ind;   /* get_expr_indent(): the line's own */
}

/* get_lisp_indent() (indent.c): the indent 'lisp' gives line l, from the
   innermost ( or [ open before it.  Its quirks are kept: it walks as many
   characters as that bracket's byte column, so a multibyte character
   before it moves the result, and it ignores strings spanning lines. */
long get_lisp_indent(long l)
{
	Pos real = cur(), paren, p;
	setcur((Pos){ l, 0, 0 });
	int a = findmatch(&paren, '('), b = findmatch(&p, '[');
	setcur(real);
	if (b && (!a || !lt(p, paren))) paren = p;
	if (!a && !b) return 0;
	/* the indent of the nearest line above at the same bracket depth */
	int parencount = 0;
	for (long k = l - 1; k >= paren.lnum; k--) {
		if (linewhite(k)) continue;
		for (const char *that = ml_get(k); *that; that++) {
			if (*that == ';') { while (that[1]) that++; continue; }
			if (*that == '\\') { if (that[1]) that++; continue; }
			if (*that == '"' && that[1]) {
				while (*++that && *that != '"')
					if (*that == '\\') {
						if (*++that == 0) break;
						if (that[1] == 0) { that++; break; }
					}
				if (*that == 0) break;
			}
			if (*that == '(' || *that == '[') parencount++;
			else if (*that == ')' || *that == ']') parencount--;
		}
		if (parencount == 0) return get_indent(k);
	}
	const char *s = ml_get(paren.lnum);
	long n = ml_len(paren.lnum), i = 0, amount = 0;
	for (long col = paren.col; i < n && col > 0; col--) { amount += charsize(s, n, i, amount); i += clen(s, n, i); }
	/* (let ((a 1))   a body under a word of 'lispwords'
	     (...))       */
	if ((s[i] == '(' || s[i] == '[') && lisp_match(s + i + 1)) return amount + 2;
	if (i < n) { i++; amount++; }
	long firsttry = amount;
	while (s[i] == ' ' || s[i] == '\t') amount += charsize(s, n, i++, amount);
	if (!s[i] || s[i] == ';') return amount;
	/* else under the second element, (f a
	                                       b) */
	if (s[i] != '(' && s[i] != '[') firsttry++;
	if (s[i] != '"' && s[i] != '\'' && s[i] != '#' && (s[i] < '0' || s[i] > '9')) {
		int quotecount = 0, parens = 0;
		while (s[i] && (!(s[i] == ' ' || s[i] == '\t') || quotecount || parens)) {
			if (s[i] == '"') quotecount = !quotecount;
			if ((s[i] == '(' || s[i] == '[') && !quotecount) parens++;
			if ((s[i] == ')' || s[i] == ']') && !quotecount) parens--;
			if (s[i] == '\\' && s[i + 1]) { amount += charsize(s, n, i, amount); i += clen(s, n, i); }
			amount += charsize(s, n, i, amount);
			i += clen(s, n, i);
		}
	}
	while (s[i] == ' ' || s[i] == '\t') amount += charsize(s, n, i++, amount);
	return !s[i] || s[i] == ';' ? firsttry : amount;
}

/* ---- f t F T ; , ---- */

static int lastc, lastcdir = FORWARD, last_t_cmd;
void motion_reset(void) { lastc = last_t_cmd = 0; lastcdir = FORWARD; }
extern int key_stuffed;
extern int searchc_inclusive;

/* repeat: 0 for f/t/F/T, 1 for ";", -1 for "," */
int searchc(int c, int dir, int t_cmd, long count, int repeat)
{
	int stop = 1;
	if (!repeat) {
		if (!key_stuffed) { lastc = c; lastcdir = dir; last_t_cmd = t_cmd; }
	} else {
		if (lastc == 0) return 0;
		dir = repeat < 0 ? -lastcdir : lastcdir;
		t_cmd = last_t_cmd;
		c = lastc;
		/* without cpo-; a ";" after "t" does not stay put */
		if (count == 1 && t_cmd) stop = 0;
	}
	searchc_inclusive = dir != BACKWARD;
	const char *p = ml_get((long)W->line);
	long col = (long)W->col, len = ml_len((long)W->line);
	while (count--) {
		for (;;) {
			if (dir > 0) {
				col += clen(p, len, col);
				if (col >= len) return 0;
			} else {
				if (col == 0) return 0;
				col = head(p, col - 1);
			}
			Pos q = { (long)W->line, col, 0 };
			if (gchar(q) == c && stop) break;
			stop = 1;
		}
	}
	if (t_cmd) {
		if (dir < 0) col += clen(p, len, col);
		else col = head(p, col - 1);
	}
	W->col = (size_t)col;
	return 1;
}

/* ---- text objects ---- */

int current_word(Oparg *oap, long count, int include, int bigword)
{
	Pos start_pos = { 0, 0, 0 };
	int inclusive = 1, include_white = 0;
	cls_bigword = bigword;
	if (!VIsual_active || eq(cur(), VIsual)) {
		back_in_line();
		start_pos = cur();
		if ((cls() == 0) == include) {
			if (!end_word(1, bigword, 1, 1)) return 0;
		} else {
			fwd_word(1, bigword, 1);
			if (W->col == 0) { Pos p = cur(); decl(&p); setcur(p); }
			else oneleft();
			if (include) include_white = 1;
		}
		if (VIsual_active) VIsual = start_pos;
		else { oap->start = start_pos; oap->motion_type = MCHAR; }
		count--;
	}
	while (count > 0) {
		inclusive = 1;
		if (VIsual_active && lt(cur(), VIsual)) {
			Pos p = cur();
			int r = decl(&p);
			setcur(p);   /* at the buffer's start too: dec() takes coladd away */
			if (r == -1) return 0;
			if (include != (cls() != 0)) {
				if (!bck_word(1, bigword, 1)) return 0;
			} else {
				if (!bckend_word(1, bigword, 1)) return 0;
				p = cur(); incl(&p); setcur(p);
			}
		} else {
			/* incl(&curwin->w_cursor): a failure at the end of the
			   buffer leaves the cursor on the NUL it reached */
			Pos p = cur();
			int r = incl(&p);
			setcur(p);
			if (r == -1) return 0;
			if (include != (cls() == 0)) {
				if (!fwd_word(1, bigword, 1) && count > 1) return 0;
				if (!oneleft()) inclusive = 0;
			} else {
				if (!end_word(1, bigword, 1, 1)) return 0;
			}
		}
		count--;
	}
	if (include_white && (cls() != 0 || (W->col == 0 && !inclusive))) {
		/* no trailing white space: include white space before the word */
		Pos pos = cur();
		setcur(start_pos);
		if (oneleft()) {
			back_in_line();
			if (cls() == 0 && W->col > 0) {
				if (VIsual_active) VIsual = cur();
				else oap->start = cur();
			}
		}
		setcur(pos);
	}
	if (VIsual_active) {
		if (VIsual_mode == 'V') VIsual_mode = 'v';
	} else oap->inclusive = inclusive;
	return 1;
}

static void findsent_forward(long count, int at_start_sent)
{
	while (count--) {
		findsent(FORWARD, 1);
		if (at_start_sent) { Pos p = cur(); find_first_blank(&p); setcur(p); }
		if (count == 0 || at_start_sent) { Pos p = cur(); decl(&p); setcur(p); }
		at_start_sent = !at_start_sent;
	}
}

int current_sent(Oparg *oap, long count, int include)
{
	int start_blank, c, at_start_sent;
	long ncount;
	Pos start_pos = cur(), pos = start_pos;
	findsent(FORWARD, 1);
	if (VIsual_active && !eq(start_pos, VIsual)) {
extend:
		if (lt(start_pos, VIsual)) {
			at_start_sent = 1;
			decl(&pos);
			while (lt(pos, cur())) {
				c = gchar(pos);
				if (!is_white(c)) { at_start_sent = 0; break; }
				incl(&pos);
			}
			if (!at_start_sent) {
				findsent(BACKWARD, 1);
				if (eq(cur(), start_pos)) at_start_sent = 1;
				else findsent(FORWARD, 1);
			}
			if (include) count *= 2;
			while (count--) {
				if (at_start_sent) { Pos p = cur(); find_first_blank(&p); setcur(p); }
				c = gchar_cursor();
				if (!at_start_sent || (!include && !is_white(c))) findsent(BACKWARD, 1);
				at_start_sent = !at_start_sent;
			}
		} else {
			incl(&pos);
			at_start_sent = 1;
			if (!eq(pos, cur())) {
				at_start_sent = 0;
				while (lt(pos, cur())) {
					c = gchar(pos);
					if (!is_white(c)) { at_start_sent = 1; break; }
					incl(&pos);
				}
				if (at_start_sent) findsent(BACKWARD, 1);
				else setcur(start_pos);
			}
			if (include) count *= 2;
			findsent_forward(count, at_start_sent);
		}
		return 1;
	}
	while (c = gchar(pos), is_white(c)) incl(&pos);
	if (eq(pos, cur())) {
		start_blank = 1;
		find_first_blank(&start_pos);
	} else {
		start_blank = 0;
		findsent(BACKWARD, 1);
		start_pos = cur();
	}
	if (include) ncount = count * 2;
	else {
		ncount = count;
		if (start_blank) ncount--;
	}
	if (ncount > 0) findsent_forward(ncount, 1);
	else { Pos p = cur(); decl(&p); setcur(p); }
	if (include) {
		if (start_blank) {
			Pos p = cur();
			find_first_blank(&p);
			setcur(p);
			c = gchar(p);
			if (is_white(c)) { decl(&p); setcur(p); }
		} else if (c = gchar_cursor(), !is_white(c)) find_first_blank(&start_pos);
	}
	if (VIsual_active) {
		if (eq(start_pos, cur())) goto extend;
		VIsual = start_pos;
		VIsual_mode = 'v';
	} else {
		Pos p = cur();
		oap->inclusive = incl(&p) == -1;
		setcur(p);
		oap->start = start_pos;
		oap->motion_type = MCHAR;
	}
	return 1;
}

static int inindent(int extra)
{
	const char *s = ml_get((long)W->line);
	long col = 0;
	while (is_white(s[col])) col++;
	return col >= (long)W->col + extra;
}

int current_block(Oparg *oap, long count, int include, int what, int other)
{
	Pos start_pos = { 0, 0, 0 }, end_pos, p, old_pos = cur(), old_end = cur(), old_start = old_end;
	int sol = 0, ok;
	if (!VIsual_active || eq(VIsual, cur())) {
		setpcmark();
		if (what == '{')
			while (inindent(1)) if (inc_cursor() != 0) break;
		if (gchar_cursor() == what) W->col++;
	} else if (lt(VIsual, cur())) {
		old_start = VIsual;
		setcur(VIsual);
	} else old_end = VIsual;
	/* the unclosed bracket is found with 'cpoptions' "%": quotes are not
	   special; the matching one without it */
	cpo_match = 1;
	if ((ok = findmatch(&p, what))) {
		while (count-- > 0) {
			if (!(ok = findmatch(&p, what))) break;
			setcur(p);
			start_pos = p;
		}
	} else {
		while (count-- > 0) {
			if (!(ok = findmatchlimit(&p, what, FM_FORWARD))) break;
			setcur(p);
			start_pos = p;
		}
	}
	cpo_match = 0;
	if (!ok || !findmatch(&end_pos, other)) { setcur(old_pos); return 0; }
	setcur(end_pos);
	while (!include) {
		incl(&start_pos);
		sol = W->col == 0;
		p = cur(); decl(&p); setcur(p);
		while (inindent(1)) {
			sol = 1;
			p = cur();
			if (decl(&p) != 0) { setcur(p); break; }
			setcur(p);
		}
		if (eq(start_pos, end_pos) && VIsual_active) { setcur(old_pos); return 0; }
		if (!lt(start_pos, old_start) && !lt(old_end, cur()) && !eq(start_pos, cur()) && VIsual_active) {
			setcur(old_start);
			p = cur(); decl(&p); setcur(p);
			if (!findmatch(&p, what)) { setcur(old_pos); return 0; }
			start_pos = p;
			setcur(p);
			if (!findmatch(&end_pos, other)) { setcur(old_pos); return 0; }
			setcur(end_pos);
		} else break;
	}
	if (VIsual_active) {
		if (sol && gchar_cursor() != 0) inc_cursor();
		VIsual = start_pos;
		VIsual_mode = 'v';
	} else {
		oap->start = start_pos;
		oap->motion_type = MCHAR;
		oap->inclusive = 0;
		if (sol) { p = cur(); incl(&p); setcur(p); }
		else if (!lt(cur(), start_pos)) oap->inclusive = 1;
		else setcur(start_pos);
	}
	return 1;
}

int current_par(Oparg *oap, long count, int include)
{
	long start_lnum = (long)W->line, end_lnum, last = nlines() - 1;
	int retval = 1, do_white = 0, dir;
	if (VIsual_active && start_lnum != VIsual.lnum) {
extend:
		dir = start_lnum < VIsual.lnum ? BACKWARD : FORWARD;
		for (long i = count; --i >= 0;) {
			if (start_lnum == (dir == BACKWARD ? 0 : last)) { retval = 0; break; }
			int prev_start_is_white = -1;
			for (int t = 0; t < 2; t++) {
				start_lnum += dir;
				int start_is_white = linewhite(start_lnum);
				if (prev_start_is_white == start_is_white) { start_lnum -= dir; break; }
				for (;;) {
					if (start_lnum == (dir == BACKWARD ? 0 : last)) break;
					if (start_is_white != linewhite(start_lnum + dir)
					    || (!start_is_white && startPS(start_lnum + (dir > 0 ? 1 : 0), 0, 0)))
						break;
					start_lnum += dir;
				}
				if (!include) break;
				if (start_lnum == (dir == BACKWARD ? 0 : last)) break;
				prev_start_is_white = start_is_white;
			}
		}
		W->line = (size_t)start_lnum;
		W->col = 0;
		return retval;
	}
	int white_in_front = linewhite(start_lnum);
	while (start_lnum > 0) {
		if (white_in_front) { if (!linewhite(start_lnum - 1)) break; }
		else if (linewhite(start_lnum - 1) || startPS(start_lnum, 0, 0)) break;
		start_lnum--;
	}
	end_lnum = start_lnum;
	while (end_lnum <= last && linewhite(end_lnum)) end_lnum++;
	end_lnum--;
	long i = count;
	if (!include && white_in_front) i--;
	while (i--) {
		if (end_lnum == last) return 0;
		if (!include) do_white = linewhite(end_lnum + 1);
		if (include || !do_white) {
			end_lnum++;
			while (end_lnum < last && !linewhite(end_lnum + 1) && !startPS(end_lnum + 1, 0, 0)) end_lnum++;
		}
		if (i == 0 && white_in_front && include) break;
		if (include || do_white)
			while (end_lnum < last && linewhite(end_lnum + 1)) end_lnum++;
	}
	if (!white_in_front && !linewhite(end_lnum) && include)
		while (start_lnum > 0 && linewhite(start_lnum - 1)) start_lnum--;
	if (VIsual_active) {
		if (VIsual_mode == 'V' && start_lnum == (long)W->line) goto extend;
		if (VIsual.lnum != start_lnum) { VIsual.lnum = start_lnum; VIsual.col = 0; }
		VIsual_mode = 'V';
	} else {
		oap->start.lnum = start_lnum;
		oap->start.col = 0;
		oap->motion_type = MLINE;
	}
	W->line = (size_t)end_lnum;
	W->col = 0;
	return 1;
}

static long find_next_quote(const char *line, long col, int quotechar, const char *escape)
{
	long n = (long)strlen(line);
	for (;;) {
		int c = (unsigned char)line[col];
		if (c == 0) return -1;
		else if (escape && has(escape, c)) {
			col++;
			if (line[col] == 0) return -1;
		} else if (c == quotechar) break;
		col += clen(line, n, col);
	}
	return col;
}

static long find_prev_quote(const char *line, long col_start, int quotechar, const char *escape)
{
	while (col_start > 0) {
		col_start--;
		col_start = head(line, col_start);
		long n = 0;
		if (escape)
			while (col_start - n > 0 && strchr(escape, (unsigned char)line[col_start - n - 1])) n++;
		if (n & 1) col_start -= n;
		else if ((unsigned char)line[col_start] == quotechar) break;
	}
	return col_start;
}

int current_quote(Oparg *oap, long count, int include, int quotechar)
{
	const char *qe = "\\";     /* 'quoteescape' */
	long l = (long)W->line;
	const char *line = ml_get(l);
	long col_end = 0, col_start = (long)W->col, i;
	int inclusive = 0, vis_empty = 1, vis_bef_curs = 0, inside_quotes = 0, selected_quote = 0;
	if (VIsual_active) {
		if (VIsual.lnum != l) return 0;
		vis_bef_curs = lt(VIsual, cur());
		vis_empty = eq(VIsual, cur());
	}
	if (!vis_empty) {
		if (vis_bef_curs) {
			inside_quotes = VIsual.col > 0 && (unsigned char)line[VIsual.col - 1] == quotechar
			                && line[W->col] != 0 && (unsigned char)line[W->col + 1] == quotechar;
			i = VIsual.col;
			col_end = (long)W->col;
		} else {
			inside_quotes = W->col > 0 && (unsigned char)line[W->col - 1] == quotechar
			                && line[VIsual.col] != 0 && (unsigned char)line[VIsual.col + 1] == quotechar;
			i = (long)W->col;
			col_end = VIsual.col;
		}
		while (i <= col_end) {
			if (line[i] == 0) break;
			if ((unsigned char)line[i++] == quotechar) { selected_quote = 1; break; }
		}
	}
	if (!vis_empty && (unsigned char)line[col_start] == quotechar) {
		if (vis_bef_curs) {
			col_start = find_next_quote(line, col_start + 1, quotechar, NULL);
			if (col_start < 0) return 0;
			col_end = find_next_quote(line, col_start + 1, quotechar, qe);
			if (col_end < 0) { col_end = col_start; col_start = (long)W->col; }
		} else {
			col_end = find_prev_quote(line, col_start, quotechar, NULL);
			if ((unsigned char)line[col_end] != quotechar) return 0;
			col_start = find_prev_quote(line, col_end, quotechar, qe);
			if ((unsigned char)line[col_start] != quotechar) { col_start = col_end; col_end = (long)W->col; }
		}
	} else if ((unsigned char)line[col_start] == quotechar || !vis_empty) {
		long first_col = col_start;
		if (!vis_empty) {
			if (vis_bef_curs) first_col = find_next_quote(line, col_start, quotechar, NULL);
			else first_col = find_prev_quote(line, col_start, quotechar, NULL);
		}
		col_start = 0;
		for (;;) {
			col_start = find_next_quote(line, col_start, quotechar, NULL);
			if (col_start < 0 || col_start > first_col) return 0;
			col_end = find_next_quote(line, col_start + 1, quotechar, qe);
			if (col_end < 0) return 0;
			if (col_start <= first_col && first_col <= col_end) break;
			col_start = col_end + 1;
		}
	} else {
		col_start = find_prev_quote(line, col_start, quotechar, qe);
		if ((unsigned char)line[col_start] != quotechar) {
			col_start = find_next_quote(line, col_start, quotechar, NULL);
			if (col_start < 0) return 0;
		}
		col_end = find_next_quote(line, col_start + 1, quotechar, qe);
		if (col_end < 0) return 0;
	}
	if (include) {
		if (is_white((unsigned char)line[col_end + 1]))
			while (is_white((unsigned char)line[col_end + 1])) col_end++;
		else
			while (col_start > 0 && is_white((unsigned char)line[col_start - 1])) col_start--;
	}
	if (!include && count < 2 && (vis_empty || !inside_quotes)) col_start++;
	W->col = (size_t)col_start;
	if (VIsual_active) {
		if (vis_empty || (vis_bef_curs && !selected_quote
		                  && (inside_quotes || ((unsigned char)line[VIsual.col] != quotechar
		                                        && (VIsual.col == 0 || (unsigned char)line[VIsual.col - 1] != quotechar)))))
			VIsual = cur();
	} else {
		oap->start = cur();
		oap->motion_type = MCHAR;
	}
	W->col = (size_t)col_end;
	if ((include || count > 1 || (!vis_empty && inside_quotes)) && inc_cursor() == 2) inclusive = 1;
	if (VIsual_active) {
		if (vis_empty || vis_bef_curs) dec_cursor();
		else {
			if (inside_quotes || (!selected_quote && (unsigned char)line[VIsual.col] != quotechar
			                      && (line[VIsual.col] == 0 || (unsigned char)line[VIsual.col + 1] != quotechar))) {
				dec_cursor();
				VIsual = cur();
			}
			W->col = (size_t)col_start;
		}
		if (VIsual_mode == 'V') VIsual_mode = 'v';
	} else oap->inclusive = inclusive;
	return 1;
}
