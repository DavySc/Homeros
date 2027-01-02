/* Two queries on made-up databases (src/sql/README.md, "Is it still the
   same query?") */
#ifndef SAME_H
#define SAME_H
#include "str.h"
#include "text.h"

enum { SAME_DBS = 300 };
/* Queries whose rows are compared; it takes both texts (freed here too when
   NULL, out of memory).  kind: 0 SQL Server, 'p' PostgreSQL.  decl: the
   DECLAREs sent before them, whose values count as constants. */
typedef struct Same Same;
Same *same_new(int kind, Text *old, Text *now, const char *decl);
void same_free(Same *m);
/* The query for the tables both may read (names_keys), into q; its answer
   (a client's text, net.h).  Both 0 ok, else flow_over's; -5 two tables of
   one name.  same_tables: how many tables they read, when not negative. */
int same_ask(Same *m, Str *q);
int same_tables(Same *m, const Str *o);
/* Both queries as one batch, on made-up database d, or -1 the one that is
   there, onto q.  The tables' keys and NOT NULLs hold in every d; the same d
   is the same database.  0, or -1 out of memory. */
int same_db(Same *m, int d, Str *q);
/* The answer to one or more of those batches.  1: some differ; show gets, as
   a client's text, the smallest such database and the rows only one of the
   queries gives there, an error as a row (once each has run somewhere).
   0 none, -1 out of memory.  ran: the databases both gave their rows on,
   some: those where one gave any. */
int same_judge(Same *m, const Str *o, Str *show, int *ran, int *some);
#endif
