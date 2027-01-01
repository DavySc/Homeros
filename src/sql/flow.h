/* Row counts inside a query (src/sql/README.md, "Row counts") */
#ifndef FLOW_H
#define FLOW_H
#include <stddef.h>
#include "text.h"
#include "str.h"

/* A place in a query whose rows are counted: at, one past its last byte
   in the text; first: the first of its SELECT (nothing before it to compare
   with); group: it counts groups. */
typedef struct { size_t at; int first, group; } FlowStep;
/* The query whose rows are the numbers and counts of the steps of the
   statement in t's [a, z), appended to q: in each SELECT of it (each side of
   a UNION, each WITH's) the tables joined so far after each JOIN, then what
   each condition of the WHERE leaves, the groups of GROUP BY and what HAVING
   leaves.  Only the parts of the text itself go in, so each count is what
   the server makes of them.  kind: 0 SQL Server, else 'p', 'd' or 'o'
   (sql.c).  why, not "": a condition on the row to follow, its tables named
   (o.id = 3); the steps before those tables are joined are left out.  The
   steps go to v as FlowSteps, by number.  Returns how many (0: no SELECT
   from a table in it, or why's tables in none), -1 out of memory, or -2: it
   reads a table variable, which is empty outside its own batch. */
long flow(const Text *t, size_t a, size_t z, int kind, const char *why, Str *q, Str *v);
/* The query that shows what the UPDATE or DELETE in t's [a, z) would do,
   into q: its rows, found by its own FROM and WHERE; first, with a join, how
   often each row is matched (matches), then each column SET changes, now and
   new ("new x"), then the whole row.  0 ok, -1 out of memory, -2 a table
   variable, -3 no UPDATE or DELETE, -4 a form it does not know: a cursor's
   row, (a, b) = .., @v = .., a part of a column, a sequence's next number,
   OPENQUERY, a FROM with two tables it may mean, another statement behind it.
   SQL Server runs a statement with no ; before it: there q is one query in
   brackets (flow's each count too), so one the text brings along is a syntax
   error. */
int preview(const Text *t, size_t a, size_t z, int kind, Str *q);
/* A table a query may read; used: flow_over found it (its name alone is
   this one only when bare) */
typedef struct { const char *schema, *name; int bare, used; } FlowTable;
/* The query in t's [a, z) with made (WITH's queries, "" for none) before its
   own, so that they take the place of the n tables h they are named after:
   each written dbo.t becomes t.  Alone in brackets, as preview's; its ORDER
   BY left out where it decides no rows; cols: when it goes in a FROM, its
   columns are named c1 to c<cols> (0: their own names).  0 ok, -1 out of memory, -2 a table
   variable, -3 not one SELECT (INTO, FOR, a sequence's next number and
   OPENQUERY too), -4 one of its own WITH's queries has a table's name. */
int flow_over(const Text *t, size_t a, size_t z, int kind, const char *made, FlowTable *h, size_t n, int cols, Str *q);
/* What to show after a line: its pieces in order (core.h's Buf.eol) */
typedef struct { size_t line; int face; char s[128]; } FlowNote;
/* The answer o[0, n) (the clients' text, net.h) to the query flow made of
   t, as notes, added to v as FlowNotes in the order of their lines: each
   step's rows, the numbers one below the other, and how many the step drops
   or makes of each row before it; for one row (why) where it is lost.  0 ok,
   -1 out of memory. */
int flow_notes(const Text *t, const Str *steps, int why, const char *o, size_t n, Str *v);
#endif
