/* What an SQL text's names mean: the names that fit at a place of a
   statement, as SSMS's IntelliSense and by the servers' own rules
   (snip.c shows them). */
#ifndef SNIP_SCOPE_H
#define SNIP_SCOPE_H
#include <stddef.h>
struct Buf;
struct Editor;
struct Text;
/* A name as a query must write it, what it is ("Column", "Table"...), its
   type or NULL (kept until the next scope_names), and pri, lower first.
   body NULL, or a window function's: word is what it computes ("running
   total of amount"), menu says how, and body is its SQL as a snippet */
typedef void (*ScopeFn)(void *ctx, const char *word, const char *kind, const char *menu, int pri, const char *body);
enum { SCOPE_NAMES = 1, SCOPE_WORDS = 2, SCOPE_WAIT = 4 };
/* The names that fit where the word [a, z) of e's buffer is, each once, in
   their table's order: after Q. the columns of Q (a table, an alias, a
   common table expression, a subquery, inserted and deleted), the names in
   schema or database Q, a package's; after FROM, JOIN, INTO, UPDATE... the
   tables; after EXEC the procedures, after one its parameters; elsewhere
   the columns its statement sees there and what a query calls, and where an
   item of a select list starts the window functions over its columns.  0: none (a
   comment, a string); else SCOPE_NAMES, with SCOPE_WORDS where the
   dialect's words fit too (given like the names), and SCOPE_WAIT while the
   server's names are on their way. */
int  scope_names(struct Editor *e, size_t a, size_t z, ScopeFn fn, void *ctx);
/* The file's index (its statements and the names they give): 2 of
   b's text now, 1 of its text before some edits, 0 not b's; made by
   scope_index, moved by scope_edit (as snip_edit, before each change;
   whether it is b's) until it is made again */
int  scope_indexed(const struct Buf *b);
void scope_index(const struct Buf *b);
int  scope_edit(const struct Buf *b, size_t pos, size_t ndel, size_t nins);
/* a name's bytes and its end: SQL Server's and Oracle's 128 characters, of
   up to three bytes, in quotes */
enum { SCOPE_NAME = 400 };
/* sql_dialect, 0 for T-SQL with a connection too */
int scope_dialect(const struct Text *t);
/* w as a query of t's dialect must write it: in [] or "" when it needs them */
const char *scope_quote(char o[SCOPE_NAME], const char *w, int dialect);
#endif
