/* T-SQL's tokens (tsql.h), in a file of their own: tsql.c includes it, so
   gcc inlines them into the colouring, and so does the proof of where a
   script is cut at GO (design/proofs/c/c/sp.c). */
#include <string.h>
#include "tsql.h"

int tsql_byte(TsqlRd *r, size_t i)
{
	if (i - r->a >= r->n) {
		r->a = i;
		r->n = text_read(r->t, i, r->b, sizeof r->b);
		if (!r->n) return -1;
	}
	return (unsigned char)r->b[i - r->a];
}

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
