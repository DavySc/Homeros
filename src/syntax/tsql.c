/* T-SQL colours as SQL Server Management Studio's query editor gives them
   (Davy, 2026-11-18: SSMS, not Neovim, is the reference for T-SQL, whose
   tree-sitter grammar fails on DECLARE, [names], GO, BEGIN/END and
   procedures).  SSMS colours by word lists, not by a parse, so a statement
   it does not know never spoils the colours after it.  Its categories
   (learn.microsoft.com, "Color coding in query editors") map to Catppuccin's
   faces: keyword, string, comment, number, system function, system table,
   view or schema, stored procedure, operator (one colour for AND, EXISTS,
   ( and =, as SSMS's grey; Catppuccin's sky, since its grey is the
   comments', Davy 2026-11-18); names and variables stay plain, as there.  Faces are read from the nearest known
   token start before the bytes asked; syntax_update keeps one every CK
   bytes to the text's end, and an edit keeps those after it until a read
   confirms them (struct Tsql).  The brackets open there (index.h) are kept
   with each, and the state of a lexer by lines. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grid.h"
#include "tsql.h"
#include "tsql_words.h"
#include "index.h"

enum { CK = 4096, FAR = 4 * CK, NWORDS = sizeof words / sizeof *words };

int tsql_byte(TsqlRd *r, size_t i)
{
	if (i - r->a >= r->n) {
		r->a = i;
		r->n = text_read(r->t, i, r->b, sizeof r->b);
		if (!r->n) return -1;
	}
	return (unsigned char)r->b[i - r->a];
}

struct Tsql {
	TsqlRd r;
	/* Token starts, ascending, about CK apart, and the text's end once the
	   index reaches it.  ck[0..v) are known.  ck[v..n) were token starts
	   before the last edit, all after it, moved with the text: the lexer
	   keeps no state between tokens but the open brackets, so once a read
	   from a known start lands on one of them with the same ones open, the
	   text after lexes as before and all are known again (Emacs's
	   syntax-ppss cache keeps positions this way, but drops them; here
	   they come back).  st[]: the state at each, which a moved one must
	   match, with that of a lexer by lines. */
	uint32_t *ck, n, v, cap;
	TsqlSt *st;
	size_t at, end;            /* the token where the last faces ended; its
	                              end, 0 when not known */
	TsqlSt sat, send;          /* the states at both */
	TsqlLine *line;            /* the lexer by lines, or NULL */
	int kind;                  /* and its kind, so the frame's later reads
	                              inside a long comment do not lex it again */
	int skipped;               /* a window was left plain, far from the index */
	int lang;                  /* 0 T-SQL, 1 JSON, 2 Soufflé, 3 Lean */
};

static int is_space(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
static int is_digit(int c) { return c >= '0' && c <= '9'; }
/* SQL Server's identifier characters (and UTF-8's bytes) */
static int is_id(int c)
{
	return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '@' || c == '#' || c == '$' || c >= 0x80;
}

/* a number from its digits: digits, a dot (not ..) and digits, an exponent
   only when a digit follows its e and sign; SQL Server's and JSON's (RFC
   8259, which tree-sitter-json takes without the exponent's plus) */
static size_t number(TsqlRd *r, size_t p)
{
	int c;
	while (is_digit(tsql_byte(r, p))) p++;
	if (tsql_byte(r, p) == '.' && tsql_byte(r, p + 1) != '.')
		while (is_digit(tsql_byte(r, ++p))) ;
	if ((c = tsql_byte(r, p)) == 'e' || c == 'E') {
		size_t e = p + 1;
		if ((c = tsql_byte(r, e)) == '+' || c == '-') e++;
		if (is_digit(tsql_byte(r, e)))
			for (p = e; is_digit(tsql_byte(r, p)); p++) ;
	}
	return p;
}

size_t tsql_token(TsqlRd *r, size_t p, int *k)
{
	int c = tsql_byte(r, p), d = tsql_byte(r, p + 1);
	r->open = 0;
	if (c < 0) return *k = TQ_SPACE, p;
	if (is_space(c)) {
		while (is_space(tsql_byte(r, ++p))) ;
		return *k = TQ_SPACE, p;
	}
	if (c == '-' && d == '-') {
		while ((c = tsql_byte(r, ++p)) >= 0 && c != '\n' && c != '\r') ;
		return *k = TQ_COMMENT, p;
	}
	if (c == '/' && d == '*') {
		/* SQL Server nests them */
		int depth = 1;
		for (p += 2; depth && (c = tsql_byte(r, p)) >= 0; ) {
			d = tsql_byte(r, p + 1);
			if (c == '/' && d == '*') depth++, p += 2;
			else if (c == '*' && d == '/') depth--, p += 2;
			else p++;
		}
		r->open = depth;
		return *k = TQ_COMMENT, p;
	}
	if ((c == 'N' || c == 'n') && d == '\'') c = '\'', p++;
	if (c == '\'' || c == '"' || c == '[') {
		/* the closer doubled stands for itself; unclosed runs to the end */
		int e = c == '[' ? ']' : c;
		*k = c == '\'' ? TQ_STRING : TQ_IDENT;
		while ((c = tsql_byte(r, ++p)) >= 0)
			if (c == e && tsql_byte(r, ++p) != e) break;
		r->open = c < 0;
		return p;
	}
	if (is_digit(c) || (c == '.' && is_digit(d))) {
		/* as SQL Server: letters after a number start a word (1as x is 1 as
		   x); 0x then hex digits */
		*k = TQ_NUMBER;
		if (c == '0' && (d == 'x' || d == 'X')) {
			for (p += 2; is_digit(c = tsql_byte(r, p)) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); p++) ;
			return p;
		}
		return number(r, p);
	}
	if (c == '@' || c == '#') {
		while (is_id(tsql_byte(r, ++p))) ;
		return *k = TQ_VAR, p;
	}
	if (is_id(c)) {
		while (is_id(tsql_byte(r, ++p))) ;
		return *k = TQ_WORD, p;
	}
	if (c == ',' || c == '(' || c == ')' || c == ';' || c == '.') return *k = TQ_PUNCT, p + 1;
	*k = TQ_OP;
	/* <> != >= <= !< !> and the compound assignments, << >> :: || */
	if ((d == '=' && c && strchr("<>!+-*/%&|^", c)) || ((c == '<' || c == '>') && d == c) || (c == '<' && d == '>') || (c == '!' && (d == '<' || d == '>')) || (c == ':' && d == ':') || (c == '|' && d == '|'))
		return p + 2;
	return p + 1;
}

static int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

const size_t tsql_nwords = NWORDS;

const char *tsql_name(size_t id) { return id && id <= NWORDS ? words[id - 1] : NULL; }

/* bsearch's order for a table whose entries start with their word */
static int by_word(const void *k, const void *e) { return strcmp(k, *(const char *const *)e); }

/* a lower-case word's index in words[] plus 1, 0 when it is not there */
static size_t lookup(const char *l)
{
	const char *const *w = bsearch(l, words, NWORDS, sizeof *words, by_word);
	return w ? (size_t)(w - words) + 1 : 0;
}

int tsql_word(const char *w, size_t n, size_t *id)
{
	char l[40];
	size_t k = 0;
	if (n < sizeof l) {
		for (size_t i = 0; i < n; i++) l[i] = (char)low((unsigned char)w[i]);
		l[n] = 0;
		k = lookup(l);
	}
	if (id) *id = k;
	return k ? classes[k - 1] : 0;
}

/* the n bytes at p into l, lower case with fold; 0 when they do not fit
   (no word in the lists is that long) */
static int copy(TsqlRd *r, size_t p, size_t n, char l[40], int fold)
{
	if (n >= 40) return 0;
	for (size_t i = 0; i < n; i++) l[i] = (char)(fold ? low(tsql_byte(r, p + i)) : tsql_byte(r, p + i));
	l[n] = 0;
	return 1;
}

/* ---- bracket pairs by level (index.h) ---- */

static unsigned kind_of(const Pairs *s, uint32_t l) { return s->kind[l / 16] >> l % 16 * 2 & 3; }

static void push(Pairs *s, unsigned kind)
{
	if (s->n < PAIRS) s->kind[s->n / 16] |= kind << s->n % 16 * 2;
	s->n++;
}

/* the level a closer of the kinds in the set closes, or s->n */
static uint32_t match(const Pairs *s, unsigned set)
{
	for (uint32_t l = s->n; l--; )
		if (l >= PAIRS || set >> kind_of(s, l) & 1) return l;
	return s->n;
}

static void pop(Pairs *s, uint32_t l)
{
	for (; s->n > l; s->n--)
		if (s->n <= PAIRS) s->kind[(s->n - 1) / 16] &= ~(3u << (s->n - 1) % 16 * 2);
}

static unsigned char level(uint32_t l) { return (unsigned char)(FACE_BRACKET_1 + l % 8); }

unsigned char pairs_face(Pairs *s, unsigned c)
{
	static const unsigned of[] = { '(', ')', '[', ']', '{', '}', 0x27e8, 0x27e9 };
	unsigned i = 0;
	while (i < 8 && of[i] != c) i++;
	if (i == 8) return 0;
	uint32_t l = i % 2 ? match(s, 1u << i / 2) : s->n;
	if (i % 2 && l == s->n) return 0;
	if (i % 2) pop(s, l);
	else push(s, i / 2);
	return level(l);
}

/* SQL's BEGIN and END as a pair (Davy, 2026-12-26: "a similar thing on
   begin/end blocks in SQL"; no reference editor has it).  Whether the word
   is a block's is known only at the next token (BEGIN TRAN; PL/SQL's END IF;)
   or the one after (T-SQL's END IF @x = 1 closes a block), so the state
   holds it until then: a state must not depend on the text after it
   (tsql_edit).  A CASE takes a level of its own, uncoloured, as its END is
   not the block's. */
enum { CASES = 1, BLOCK = 2 };                    /* kinds; ( is 0 */
enum { W_NONE, W_BEGIN, W_END, W_END_IF, W_FIRST };   /* Pairs.word; W_FIRST: a
	BEGIN that starts a statement outside every pair.  With a ; after it that is
	PostgreSQL's transaction; T-SQL takes it as a block, but nobody writes it so
	(hypothesis) */

/* the level of the BEGIN or END in s->word, or -1 for a CASE's END and one
   that ends nothing */
static int64_t block(const Pairs *s)
{
	if (s->word == W_BEGIN || s->word == W_FIRST) return s->n;
	uint32_t l = match(s, 1 << CASES | 1 << BLOCK);
	return l < s->n && (l >= PAIRS || kind_of(s, l) == BLOCK) ? (int64_t)l : -1;
}

/* the token after s->word, w its lower-case word or "": decides s->word,
   unless it takes one more; 1 when the token goes with it (END CASE) */
static int settle(Pairs *s, const char *w, int semi)
{
	static const char *const not[] = { "", " tran transaction distributed dialog conversation work isolation ", " loop conversation " };
	char k[44];
	uint32_t was = s->word;
	snprintf(k, sizeof k, " %s ", w);
	if (was == W_END && *w && strstr(" if while for repeat ", k)) return s->word = W_END_IF, 1;
	s->word = W_NONE;
	if (was == W_FIRST && semi) return 1;
	if (was == W_FIRST) was = W_BEGIN;
	if (was == W_END_IF ? semi : *w && strstr(not[was], k) != NULL) return 1;
	if (was == W_BEGIN) push(s, BLOCK);
	else pop(s, match(s, 1 << CASES | 1 << BLOCK));
	return was == W_END && !strcmp(w, "case");
}

/* the token [p, e) of kind k against s, and the state after it into s: the
   face of a bracket or a block's word by its level, or 0; the text after a
   word is read only with look */
static unsigned char pair(TsqlRd *r, int lang, size_t p, size_t e, int k, Pairs *s, int look)
{
	char w[40];
	*w = 0;
	if (k == TQ_SPACE || k == TQ_COMMENT) return 0;
	int c = k == TQ_PUNCT ? tsql_byte(r, p) : 0;
	if (lang) return c ? pairs_face(s, (unsigned)c) : 0;
	int first = !s->mid && !s->n;
	s->mid = c != ';';
	/* begin, end, case and go, or what follows one */
	if (k == TQ_WORD && (s->word || (e - p <= 5 && strchr("bBeEcCgG", tsql_byte(r, p)))) && !copy(r, p, e - p, w, 1)) *w = 0;
	/* BEGIN TRY and END TRY are one word */
	int64_t l = s->word && (!strcmp(w, "try") || !strcmp(w, "catch")) ? block(s) : -1;
	if (s->word && settle(s, w, c == ';')) return 0;
	if (c || !*w) return c ? pairs_face(s, (unsigned)c) : 0;
	if (!strcmp(w, "go")) *s = (Pairs){ 0 };          /* a batch ends every block */
	else if (!strcmp(w, "case")) push(s, CASES);
	else if (!strcmp(w, "begin") || !strcmp(w, "end")) {
		s->word = *w == 'e' ? W_END : first ? W_FIRST : W_BEGIN;
		Pairs a = *s;
		l = block(s);
		/* is it a block's?  Nothing after it leaves it so */
		for (size_t n; look && a.word && (n = tsql_token(r, e, &k)) > e; e = n)
			if (k != TQ_SPACE && k != TQ_COMMENT) {
				if (k != TQ_WORD || !copy(r, e, n - e, w, 1)) *w = 0;
				if (settle(&a, w, tsql_byte(r, e) == ';') && !a.word && strcmp(w, "case")) l = -1;
			}
	}
	return l < 0 ? 0 : level((uint32_t)l);
}

static int is_schema(const char *l) { return !strcmp(l, "sys") || !strcmp(l, "information_schema"); }

/* the name before the dot at p is a system schema */
static int after_schema(TsqlRd *r, size_t p)
{
	char l[40];
	size_t b = p;
	while (b && p - b < 40 && is_id(tsql_byte(r, b - 1))) b--;
	return copy(r, b, p - b, l, 1) && is_schema(l);
}

/* SSMS colours by word lists alone, so a word in two lists takes one
   colour wherever it is: LEFT JOIN and LEFT( are operators, and the day of
   DATEADD(day, ..) is a function, as DAY( is (Davy's screenshots) */
static unsigned char word_face(TsqlRd *r, size_t p, size_t e)
{
	char l[40];
	if (!copy(r, p, e - p, l, 1)) return FACE_NONE;
	/* the system schemas and what is in them (SSMS's system table colour) */
	if (is_schema(l) || (p && tsql_byte(r, p - 1) == '.' && after_schema(r, p - 1))) return FACE_MODULE_BUILTIN;
	/* SQL Server's own stored procedures (hypothesis: by their sp_ and xp_) */
	if ((l[0] == 's' || l[0] == 'x') && l[1] == 'p' && l[2] == '_' && l[3]) return FACE_FUNCTION;
	size_t id = lookup(l);
	int c = id ? classes[id - 1] : 0;
	return c & TQ_OPERATOR ? FACE_OPERATOR : c & TQ_FUNCTION ? FACE_FUNCTION_BUILTIN : c & TQ_KEYWORD ? FACE_KEYWORD : FACE_NONE;
}

static unsigned char face(TsqlRd *r, size_t p, size_t e, int k)
{
	switch (k) {
	case TQ_COMMENT: return FACE_COMMENT;
	case TQ_STRING: return FACE_STRING;
	/* a dot is plain, but in sys.objects it is the system table's (SSMS,
	   Davy's screenshot of 2026-11-18) */
	case TQ_PUNCT: return tsql_byte(r, p) != '.' ? FACE_OPERATOR : after_schema(r, p) ? FACE_MODULE_BUILTIN : FACE_NONE;
	/* numbers are SSMS's light green (Davy's screenshot) */
	case TQ_NUMBER: return FACE_NUMBER;
	case TQ_OP: return FACE_OPERATOR;
	case TQ_WORD: return word_face(r, p, e);
	/* @@ROWCOUNT and the other globals are system functions; @x is plain */
	case TQ_VAR: return tsql_byte(r, p + 1) == '@' ? word_face(r, p, e) : FACE_NONE;
	}
	return FACE_NONE;
}

/* JSON as nvim-treesitter's highlights colour tree-sitter-json (Neovim 0.12
   bundles no JSON grammar), on the same index of token starts as T-SQL, so
   a large file opens and edits as fast: this lexer keeps no state between
   tokens either.  Its tokens in tsql_token's kinds; a string not closed on
   its line ends there, so a quote being typed colours one line (tree-sitter
   recovers further on). */
/* the string from the quote at p to its end: a backslash escapes the byte
   after it; with nl, a line's end ends it and is not escaped */
static size_t string(TsqlRd *r, size_t p, int nl)
{
	int c, d;
	while ((c = tsql_byte(r, ++p)) >= 0 && c != '"' && !(nl && c == '\n'))
		if (c == '\\' && (d = tsql_byte(r, p + 1)) >= 0 && !(nl && d == '\n')) p++;
	r->open = c < 0;
	return c == '"' ? p + 1 : p;
}

size_t tsql_line_end(TsqlRd *r, size_t p)
{
	int c;
	while ((c = tsql_byte(r, p)) >= 0 && c != '\n') p++;
	return p;
}

static size_t json_token(TsqlRd *r, size_t p, int *k)
{
	int c = tsql_byte(r, p), d = tsql_byte(r, p + 1);
	if (c < 0 || is_space(c)) return tsql_token(r, p, k);
	r->open = 0;
	if (c == '"') return *k = TQ_STRING, string(r, p, 1);
	if (c == '/' && d == '/') return *k = TQ_COMMENT, tsql_line_end(r, p);
	if (c == '/' && d == '*') {
		/* not nested; unclosed, to the end, as T-SQL's (tree-sitter-json
		   finds no comment there, but then one being typed would cost a
		   read to the end on every frame) */
		for (p += 2; (c = tsql_byte(r, p)) >= 0 && !(c == '*' && tsql_byte(r, p + 1) == '/'); p++) ;
		r->open = c < 0;
		return *k = TQ_COMMENT, c < 0 ? p : p + 2;
	}
	if (is_digit(c) || (c == '-' && is_digit(d))) return *k = TQ_NUMBER, number(r, p + (c == '-'));
	if (c >= 'a' && c <= 'z') {
		while ((c = tsql_byte(r, ++p)) >= 'a' && c <= 'z') ;
		return *k = TQ_WORD, p;
	}
	*k = c == '{' || c == '}' || c == '[' || c == ']' || c == ',' || c == ':' ? TQ_PUNCT : TQ_OP;
	return p + 1;
}

static unsigned char punct(int c)
{
	return c == ',' || c == ':' || c == ';' || c == '.' ? FACE_PUNCTUATION_DELIMITER : FACE_PUNCTUATION_BRACKET;
}

static unsigned char json_face(TsqlRd *r, size_t p, size_t e, int k)
{
	char l[40];
	int c = tsql_byte(r, p);
	switch (k) {
	case TQ_STRING:
		/* a key is a string before a colon, past spaces and comments */
		for (size_t n; (n = json_token(r, e, &k)) > e && (k == TQ_SPACE || k == TQ_COMMENT); ) e = n;
		return tsql_byte(r, e) == ':' ? FACE_PROPERTY : FACE_STRING;
	case TQ_NUMBER: return FACE_NUMBER;
	case TQ_COMMENT: return FACE_COMMENT;
	case TQ_PUNCT: return punct(c);
	case TQ_WORD:
		if (!copy(r, p, e - p, l, 0)) break;
		return !strcmp(l, "true") || !strcmp(l, "false") ? FACE_BOOLEAN : !strcmp(l, "null") ? FACE_CONSTANT_BUILTIN : FACE_NONE;
	}
	return FACE_NONE;
}

/* Soufflé's Datalog by its own scanner's words (src/parser/scanner.ll,
   2.5); no reference editor colours it (Neovim 0.12 knows no .dl, and
   nvim-treesitter has no grammar for it).  Faces as Neovim gives C's:
   .decl and the other directives keyword, qualifiers modifier, functors
   and aggregates builtin, types type, a relation (a name before a paren)
   function, a # line directive. */
static const struct DlWord { const char *w; unsigned char f, dir; } dl_words[] = {
	{ "__FILE__", FACE_CONSTANT_BUILTIN, 0 }, { "__INCL__", FACE_CONSTANT_BUILTIN, 0 },
	{ "__LINE__", FACE_CONSTANT_BUILTIN, 0 }, { "as", FACE_KEYWORD_OPERATOR, 0 },
	{ "autoinc", FACE_FUNCTION_BUILTIN, 0 }, { "band", FACE_KEYWORD_OPERATOR, 0 },
	{ "bnot", FACE_KEYWORD_OPERATOR, 0 }, { "bor", FACE_KEYWORD_OPERATOR, 0 },
	{ "brie", FACE_KEYWORD_MODIFIER, 0 }, { "bshl", FACE_KEYWORD_OPERATOR, 0 },
	{ "bshr", FACE_KEYWORD_OPERATOR, 0 }, { "bshru", FACE_KEYWORD_OPERATOR, 0 },
	{ "btree", FACE_KEYWORD_MODIFIER, 0 }, { "btree_delete", FACE_KEYWORD_MODIFIER, 0 },
	{ "bxor", FACE_KEYWORD_OPERATOR, 0 }, { "cat", FACE_FUNCTION_BUILTIN, 0 }, { "comp", FACE_NONE, 1 },
	{ "contains", FACE_FUNCTION_BUILTIN, 0 }, { "count", FACE_FUNCTION_BUILTIN, 0 },
	{ "debug_delta", FACE_KEYWORD_MODIFIER, 0 }, { "decl", FACE_NONE, 1 },
	{ "eqrel", FACE_KEYWORD_MODIFIER, 0 }, { "false", FACE_BOOLEAN, 0 }, { "float", FACE_TYPE, 0 },
	{ "functor", FACE_NONE, 1 }, { "include", FACE_NONE, 1 }, { "init", FACE_NONE, 1 },
	{ "inline", FACE_KEYWORD_MODIFIER, 0 }, { "input", FACE_KEYWORD_MODIFIER, 1 },
	{ "land", FACE_KEYWORD_OPERATOR, 0 }, { "lattice", FACE_NONE, 1 }, { "limitsize", FACE_NONE, 1 },
	{ "lnot", FACE_KEYWORD_OPERATOR, 0 }, { "lor", FACE_KEYWORD_OPERATOR, 0 },
	{ "lxor", FACE_KEYWORD_OPERATOR, 0 }, { "magic", FACE_KEYWORD_MODIFIER, 0 },
	{ "match", FACE_FUNCTION_BUILTIN, 0 }, { "max", FACE_FUNCTION_BUILTIN, 0 },
	{ "mean", FACE_FUNCTION_BUILTIN, 0 }, { "min", FACE_FUNCTION_BUILTIN, 0 },
	{ "nil", FACE_CONSTANT_BUILTIN, 0 }, { "no_inline", FACE_KEYWORD_MODIFIER, 0 },
	{ "no_magic", FACE_KEYWORD_MODIFIER, 0 }, { "number", FACE_TYPE, 0 }, { "number_type", FACE_NONE, 1 },
	{ "once", FACE_NONE, 1 }, { "ord", FACE_FUNCTION_BUILTIN, 0 }, { "output", FACE_KEYWORD_MODIFIER, 1 },
	{ "overridable", FACE_KEYWORD_MODIFIER, 0 }, { "override", FACE_NONE, 1 }, { "plan", FACE_NONE, 1 },
	{ "pragma", FACE_NONE, 1 }, { "printsize", FACE_KEYWORD_MODIFIER, 1 },
	{ "range", FACE_FUNCTION_BUILTIN, 0 }, { "recursive_iteration_cnt", FACE_FUNCTION_BUILTIN, 0 },
	{ "stateful", FACE_KEYWORD_MODIFIER, 0 }, { "strlen", FACE_FUNCTION_BUILTIN, 0 },
	{ "substr", FACE_FUNCTION_BUILTIN, 0 }, { "sum", FACE_FUNCTION_BUILTIN, 0 }, { "symbol", FACE_TYPE, 0 },
	{ "symbol_type", FACE_NONE, 1 }, { "to_float", FACE_FUNCTION_BUILTIN, 0 },
	{ "to_number", FACE_FUNCTION_BUILTIN, 0 }, { "to_string", FACE_FUNCTION_BUILTIN, 0 },
	{ "to_unsigned", FACE_FUNCTION_BUILTIN, 0 }, { "true", FACE_BOOLEAN, 0 }, { "type", FACE_NONE, 1 },
	{ "unsigned", FACE_TYPE, 0 },
};

static int is_dl(int c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '?'; }

/* scanner.ll's tokens; a dot is one of its own, so .decl is two and a token
   start never depends on more than the two bytes from it */
static size_t dl_token(TsqlRd *r, size_t p, int *k)
{
	int c = tsql_byte(r, p), d = tsql_byte(r, p + 1);
	if (c < 0 || is_space(c) || (c == '/' && (d == '/' || d == '*'))) return json_token(r, p, k);
	r->open = 0;
	if (c == '"') return *k = TQ_STRING, string(r, p, 0);
	if (c == '#') return *k = TQ_VAR, tsql_line_end(r, p);
	if (is_dl(c)) {
		/* 12, 0x1F, 0b1, 7u, 1.5 and 10.0.0.1 are one number */
		*k = is_digit(c) ? TQ_NUMBER : TQ_WORD;
		while (is_dl(c = tsql_byte(r, ++p)) || (*k == TQ_NUMBER && c == '.' && is_digit(tsql_byte(r, p + 1)))) ;
		return p;
	}
	*k = TQ_OP;
	if ((c == ':' && (d == '-' || d == ':')) || (c == '<' && (d == ':' || d == '=')) || (c == '-' && d == '>') || ((c == '!' || c == '>') && d == '=') || (c == '@' && d == '!'))
		return p + 2;
	if (c && strchr("()[]{},;:.", c)) *k = TQ_PUNCT;
	return p + 1;
}

static const struct DlWord *dl_word(TsqlRd *r, size_t p, size_t e)
{
	char l[40];
	return copy(r, p, e - p, l, 0) ? bsearch(l, dl_words, sizeof dl_words / sizeof *dl_words, sizeof *dl_words, by_word) : NULL;
}

/* the token at p, after a dot, is a directive's word (.decl) */
static int directive(TsqlRd *r, size_t p)
{
	int k;
	size_t e = dl_token(r, p, &k);
	const struct DlWord *w = k == TQ_WORD ? dl_word(r, p, e) : NULL;
	return w && w->dir;
}

static unsigned char dl_face(TsqlRd *r, size_t p, size_t e, int k)
{
	int c = tsql_byte(r, p);
	switch (k) {
	case TQ_STRING: return FACE_STRING;
	case TQ_NUMBER: return FACE_NUMBER;
	case TQ_COMMENT: return FACE_COMMENT;
	case TQ_VAR: return FACE_KEYWORD_DIRECTIVE;
	case TQ_OP: return FACE_OPERATOR;
	case TQ_PUNCT: return c == '.' && directive(r, p + 1) ? FACE_KEYWORD : punct(c);
	case TQ_WORD: {
		if (p && tsql_byte(r, p - 1) == '.' && directive(r, p)) return FACE_KEYWORD;
		const struct DlWord *w = dl_word(r, p, e);
		if (w && w->f != FACE_NONE) return w->f;
		/* only to the line's end: a word before a megabyte of blank lines
		   would otherwise walk it every frame (PR 87's review) */
		while ((c = tsql_byte(r, e)) == ' ' || c == '\t') e++;
		return c == '(' ? FACE_FUNCTION : FACE_NONE;
	}
	}
	return FACE_NONE;
}

static size_t (*const lang_token[])(TsqlRd *, size_t, int *) = { tsql_token, json_token, dl_token };
static unsigned char (*const lang_face[])(TsqlRd *, size_t, size_t, int) = { face, json_face, dl_face };

static void paint(Tsql *q, size_t p, size_t e, int k, Pairs *s, size_t a, size_t z, unsigned char *f)
{
	TsqlRd *r = &q->r;
	unsigned char c = pair(r, q->lang, p, e, k, s, 1);
	if (!c) c = lang_face[q->lang](r, p, e, k);
	for (size_t i = p < a ? a : p; i < e && i < z; i++) f[i - a] = c;
	if (!q->lang || k != TQ_STRING) return;
	/* a backslash and the byte after it (tree-sitter-json's escape_sequence,
	   also the u of \u0041; scanner.ll's \\.), found from the window's start, or from the run
	   of backslashes it is in, which decides the pairs: a long string is
	   not read from its start for each 256 bytes drawn */
	size_t i = p + 1 < a ? a : p + 1;
	while (i > p + 1 && tsql_byte(r, i - 1) == '\\') i--;
	for (; i + 1 < e && i < z; i++)
		if (tsql_byte(r, i) == '\\') {
			for (size_t j = i; j < i + 2; j++)
				if (j >= a && j < z) f[j - a] = FACE_STRING_ESCAPE;
			i++;
		}
}

Tsql *tsql_new(const Text *t, int lang)
{
	Tsql *q = calloc(1, sizeof *q);
	if (q) q->r.t = t, q->lang = lang;
	return q;
}

void tsql_lines(Tsql *q, TsqlLine *line) { q->line = line; }

void tsql_free(Tsql *q)
{
	if (q) free(q->ck), free(q->st);
	free(q);
}

/* p is a token start in state s, reached by a read from one */
static void step(Tsql *q, size_t p, const TsqlSt *s)
{
	/* a moved start p passed, or reached in another state, is no token
	   start now */
	while (q->v < q->n && (q->ck[q->v] < p || (q->ck[q->v] == p && memcmp(&q->st[q->v], s, sizeof *s)))) {
		q->n--;
		memmove(q->ck + q->v, q->ck + q->v + 1, (q->n - q->v) * sizeof *q->ck);
		memmove(q->st + q->v, q->st + q->v + 1, (q->n - q->v) * sizeof *q->st);
	}
	if (q->v < q->n && q->ck[q->v] == p) q->v = q->n;
	else if (p >= (q->v ? q->ck[q->v - 1] + (size_t)CK : CK) && q->n < q->cap) {
		memmove(q->ck + q->v + 1, q->ck + q->v, (q->n - q->v) * sizeof *q->ck);
		memmove(q->st + q->v + 1, q->st + q->v, (q->n - q->v) * sizeof *q->st);
		q->st[q->v] = *s, q->ck[q->v++] = (uint32_t)p, q->n++;
	}
}

/* the token or line at p in state *s: its end, the state after it into
   *s, with f its faces in [a, z) */
static size_t next(Tsql *q, size_t p, TsqlSt *s, int *k, size_t a, size_t z, unsigned char *f)
{
	if (q->line) return q->line(&q->r, p, s, a, z, f);
	size_t e = lang_token[q->lang](&q->r, p, k);
	if (f && e > a) paint(q, p, e, *k, &s->p, a, z, f);
	else pair(&q->r, q->lang, p, e, *k, &s->p, 0);
	return e;
}

static uint32_t first_at(const Tsql *q, uint32_t hi, size_t p)
{
	uint32_t lo = 0;
	while (lo < hi) {
		uint32_t m = lo + (hi - lo) / 2;
		if (q->ck[m] < p) lo = m + 1;
		else hi = m;
	}
	return lo;
}

void tsql_edit(Tsql *q, const Text *t, size_t pos, size_t ndel, size_t nins)
{
	/* a token start depends on the bytes before it and on the two from it,
	   which can end the token before (a word, a doubled quote, "<>", the
	   e and sign of 1e+3); a line start on the bytes after it, its
	   line's */
	size_t lo = pos > 2 ? pos - 2 : 0, hi = pos + ndel;
	uint32_t i = first_at(q, q->n, lo);
	if (i > q->v) q->n = i;    /* among moved starts: those after it go */
	else {
		/* moved starts of an older edit would pass this one unchecked */
		uint32_t j = first_at(q, q->n = q->v, hi);
		for (uint32_t k = j; k < q->n; k++) q->ck[i + k - j] = (uint32_t)(q->ck[k] + nins - ndel), q->st[i + k - j] = q->st[k];
		q->n -= j - i;
		q->v = i;
	}
	if (q->at >= lo) q->at = q->v ? q->ck[q->v - 1] : 0, q->sat = q->v ? q->st[q->v - 1] : (TsqlSt){ 0 };
	/* the token's end, as any start, depends on the bytes after it */
	if (q->end >= lo) q->end = 0;
	q->r.t = t;
	q->r.n = 0;
}

int tsql_update(Tsql *q, int (*stop)(void))
{
	size_t len = text_len(q->r.t), want = len / CK + 3;  /* and an edit's join, and the end */
	if (want > q->cap) {
		uint32_t *ck = realloc(q->ck, want * sizeof *ck);
		if (ck) q->ck = ck;
		TsqlSt *st = ck ? realloc(q->st, want * sizeof *st) : NULL;
		if (!st) return 0;
		q->st = st;
		q->cap = (uint32_t)want;
	}
	/* the index, filled to the text's end here and not in the redraw */
	size_t p = q->v ? q->ck[q->v - 1] : 0;
	TsqlSt s = q->v ? q->st[q->v - 1] : (TsqlSt){ 0 };
	for (unsigned k = 1; p < len; k++) {
		if (stop && !(k % 1024) && stop()) return 2;
		int kind;
		TsqlSt s1 = s;
		/* the long comment the frame just read is not read again */
		size_t e = p == q->at && q->end > p ? (s1 = q->send, q->end) : next(q, p, &s1, &kind, 0, 0, NULL);
		step(q, p, &s);
		/* landed on a moved start: the rest is known */
		if (q->n && q->v == q->n && q->ck[q->n - 1] > e) p = q->ck[q->n - 1], s = q->st[q->n - 1];
		else p = e, s = s1;
	}
	step(q, len, &s);
	if (q->v == q->n && (!q->n || q->ck[q->n - 1] < len) && q->n < q->cap) q->st[q->n] = s, q->ck[q->n++] = (uint32_t)len, q->v = q->n;
	int r = q->skipped;
	q->skipped = 0;
	return r;
}

void tsql_faces(Tsql *q, size_t a, size_t z, unsigned char *f)
{
	size_t p = q->at <= a ? q->at : 0;
	TsqlSt s = q->at <= a ? q->sat : (TsqlSt){ 0 };
	uint32_t i = first_at(q, q->v, a + 1);
	if (i && q->ck[i - 1] > p) p = q->ck[i - 1], s = q->st[i - 1];
	/* far from the index while syntax_update has not filled it: plain
	   now, coloured after it (as Neovim draws before a parse ends) */
	if (a - p > FAR && !(q->v == q->n && q->n && q->ck[q->n - 1] == text_len(q->r.t))) {
		q->skipped = 1;
		return;
	}
	while (p < z) {
		int k = q->kind;
		size_t e = q->end;
		TsqlSt s1 = s;
		/* a face is worked out on each read, as a JSON key's depends on
		   the text after it */
		if (p != q->at || e <= p) {
			e = next(q, p, &s1, &k, a, z, f);
			if (e == p) break;
		} else {
			TsqlSt s0 = s;
			if (e > a && q->line) q->line(&q->r, p, &s0, a, z, f);
			else if (e > a) paint(q, p, e, k, &s0.p, a, z, f);
			s1 = q->send;
		}
		step(q, p, &s);
		q->at = p, q->end = e, q->kind = k, q->sat = s, q->send = s1;
		p = e, s = s1;
	}
}
