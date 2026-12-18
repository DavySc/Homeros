/* BQN's colours as Vim gives them with BQN's own syntax file
   (mlochbaum/BQN editors/vim/syntax/bqn.vim; Neovim has none of its own)
   under Catppuccin Mocha's links, a line at a time on tsql.c's index
   (index.h).  Vim tries every item at a column and takes the one defined
   last (:help syn-priority), so each branch below is the latest item that
   can start with that character; a string may go on over lines, the
   state passed on. */
#include <string.h>
#include "bqn.h"
#include "grid.h"
#include "uni.h"

/* Catppuccin's colour for each of bqn.vim's links: Error red, Special and
   PreProc pink, Delimiter overlay2, Type yellow, Macro mauve, Operator
   sky, Constant and Number peach, String green; Normal plain */
enum {
	ERR = FACE_VARIABLE_BUILTIN, COM = FACE_COMMENT, PINK = FACE_PUNCTUATION_SPECIAL,
	DELIM = FACE_PUNCTUATION_DELIMITER, FUN = FACE_TYPE, MOD1 = FACE_CONSTANT_MACRO,
	MOD2 = FACE_OPERATOR, NUM = FACE_NUMBER, CONST = FACE_CONSTANT, STR = FACE_STRING,
	QUO = FACE_STRING_ESCAPE, PLAIN = FACE_NONE,
};

typedef struct { TsqlRd *r; size_t a, z, eol; unsigned char *f; } Lx;

static int in(unsigned c, const char *set)
{
	for (const unsigned char *s = (const unsigned char *)set; *s; ) {
		size_t n = uni_len(s, strlen((const char *)s), 0);
		if (uni_cp(s, n, 0) == c) return 1;
		s += n;
	}
	return 0;
}

static int lower(unsigned c) { return c >= 'a' && c <= 'z'; }
static int upper(unsigned c) { return c >= 'A' && c <= 'Z'; }
static int digit(unsigned c) { return c >= '0' && c <= '9'; }
/* [A-Z_a-z0-9π∞¯], a name's tail */
static int tail(unsigned c) { return lower(c) || upper(c) || digit(c) || c == '_' || c == 0x3c0 || c == 0x221e || c == 0xaf; }

static size_t run(Lx *x, size_t p, int (*ok)(unsigned))
{
	while (p < x->eol && ok(tsql_cp(x->r, p))) p = tsql_adv(x->r, p);
	return p;
}

static size_t under(Lx *x, size_t p) { while (tsql_cp(x->r, p) == '_') p = tsql_adv(x->r, p); return p; }
/* bqnnum's [\d_]*: in a Vim collection \d is no digit class, so this is
   d, \ and _ (D too, ignoring case), not digits */
static int dtail(unsigned c) { return c == 'd' || c == 'D' || c == '\\' || c == '_'; }
static size_t digits(Lx *x, size_t p) { return run(x, p, dtail); }

/* bqnnum's %(\d[\d_]*(\.\d[\d_]*)?|π_*)%(e_*(¯_*)?\d[\d_]*)?|∞_*, ignoring
   case, with the ¯_* before it; 0 when none matches at p */
static size_t real(Lx *x, size_t p)
{
	if (tsql_cp(x->r, p) == 0xaf) p = under(x, tsql_adv(x->r, p));
	unsigned c = tsql_cp(x->r, p);
	if (c == 0x221e) return under(x, tsql_adv(x->r, p));
	if (c == 0x3c0) p = under(x, tsql_adv(x->r, p));
	else if (!digit(c)) return 0;
	else {
		p = digits(x, tsql_adv(x->r, p));
		if (tsql_cp(x->r, p) == '.' && digit(tsql_cp(x->r, p + 1))) p = digits(x, p + 2);
	}
	if (tsql_cp(x->r, p) == 'e' || tsql_cp(x->r, p) == 'E') {
		size_t q = under(x, p + 1);
		if (tsql_cp(x->r, q) == 0xaf) q = under(x, tsql_adv(x->r, q));
		if (digit(tsql_cp(x->r, q))) p = digits(x, q + 1);
	}
	return p;
}

/* bqnnum: a real, then i_* and another, if one follows */
static size_t number(Lx *x, size_t p)
{
	size_t e = real(x, p), q;
	if (e && (tsql_cp(x->r, e) == 'i' || tsql_cp(x->r, e) == 'I') && (q = real(x, under(x, e + 1)))) e = q;
	return e;
}

/* bqn1id and bqn2id at the _ at p: a 2-modifier name ends at the last _
   of the name's tail, as \(•\?_[A-Za-z][A-Z_a-z0-9π∞¯]*_\|_𝕣_\) backtracks
   to it; 0 when neither matches.  dot: a • before it, which _𝕣 takes
   none of */
static size_t modname(Lx *x, size_t p, int dot, int *face)
{
	unsigned c = tsql_cp(x->r, p + 1);
	if (c == 0x1d563 && !dot) {   /* 𝕣 */
		size_t e = tsql_adv(x->r, p + 1);
		*face = tsql_cp(x->r, e) == '_' ? MOD2 : MOD1;
		return e + (*face == MOD2);
	}
	if (!lower(c) && !upper(c)) return 0;
	size_t e = run(x, p + 2, tail), last = 0;
	for (size_t i = p + 2; i < e; i++)
		if (tsql_byte(x->r, i) == '_') last = i + 1;
	*face = last ? MOD2 : MOD1;
	return last ? last : e;
}

/* the string's rest from p: "" is bqnquo; its end, or the line's with
   the string still open */
static size_t string(Lx *x, size_t p, int *open)
{
	for (; p < x->eol; p++) {
		if (tsql_byte(x->r, p) != '"') tsql_paint(x->f, x->a, x->z, p, p + 1, STR);
		else if (p + 1 < x->eol && tsql_byte(x->r, p + 1) == '"') tsql_paint(x->f, x->a, x->z, p, p + 2, QUO), p++;
		else return tsql_paint(x->f, x->a, x->z, p, p + 1, STR), *open = 0, p + 1;
	}
	return p;
}

/* the item at p and its face; its end */
static size_t item(Lx *x, size_t p, int *open)
{
	size_t e = tsql_adv(x->r, p), q;
	int face;
	unsigned c = tsql_cp(x->r, p);
	if (c == ' ' || c == '\t' || c == '\r') return e;
	if (c == '#') return tsql_paint(x->f, x->a, x->z, p, x->eol, COM), x->eol;
	if (c == '"') return tsql_paint(x->f, x->a, x->z, p, e, STR), *open = 1, string(x, e, open);
	if (c == '\'' && tsql_cp(x->r, tsql_adv(x->r, e)) == '\'') face = STR, e = tsql_adv(x->r, tsql_adv(x->r, e));
	else if (c == '_' && (q = modname(x, p, 0, &face))) e = q;
	else if (c == 0x2022) {   /* • */
		if (tsql_cp(x->r, e) == '_' && (q = modname(x, e, 1, &face))) e = q;
		else if (upper(tsql_cp(x->r, e))) face = FUN, e = run(x, e, tail);
		else face = PLAIN;
	} else if (lower(c)) face = PLAIN, e = run(x, e, tail);
	else if (upper(c)) face = FUN, e = run(x, e, tail);
	else if ((q = number(x, p))) face = NUM, e = q;
	else face = c == 0x1d563 || c == '.' || in(c, "←⇐↩→𝕗𝕘𝕨𝕩𝕤") ? PLAIN
		: in(c, "{}⟨⟩[]\\‿⋄,") ? PINK : in(c, "()") || in(c, ":;?") ? DELIM
		: c == '@' ? STR : c == 0xb7 ? CONST
		: in(c, "˙˜˘¨⌜⁼´˝`") ? MOD1 : in(c, "∘○⊸⟜⌾⊘◶⎉⚇⍟⎊") ? MOD2
		: in(c, "𝔽𝔾𝕎𝕏𝕊+-×÷⋆√⌊⌈|¬∧∨<>≠=≤≥≡≢⊣⊢⥊∾≍⋈↑↓↕«»⌽⍉/⍋⍒⊏⊑⊐⊒∊⍷⊔!⍕⍎") ? FUN : ERR;
	tsql_paint(x->f, x->a, x->z, p, e, face);
	return e;
}

size_t bqn_line(TsqlRd *r, size_t p, TsqlSt *s, size_t a, size_t z, unsigned char *f)
{
	Lx x = { r, a, z, tsql_line_end(r, p), f };
	int open = (int)s->w[0];
	size_t q = open ? string(&x, p, &open) : p;
	while (q < x.eol) q = item(&x, q, &open);
	s->w[0] = (uint32_t)open;
	return x.eol + (tsql_byte(r, x.eol) >= 0);
}
