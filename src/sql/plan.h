/* Query plans as text (src/sql/README.md, "Query plans") */
#ifndef PLAN_H
#define PLAN_H
#include <stddef.h>
#include "str.h"

/* SQL Server's showplan XML x[0, n) (SET SHOWPLAN_XML's or SET STATISTICS
   XML's one row) appended to o as Plan Explorer's tree grid: for each
   statement SSMS's "Query n: Query cost (relative to the batch)" line and
   the statement's first line, then one line an operator, indented by its
   depth, with its share of the statement's cost, its estimated rows (and
   actual rows when the server ran it), a ! and the reason where SSMS shows
   a warning or the estimate is off by 10 times or more; then each missing
   index SQL Server suggests as a CREATE INDEX line.  0 ok, -1 out of
   memory. */
int plan_ms(const char *x, size_t n, Str *o);
/* PostgreSQL's EXPLAIN (FORMAT JSON) j[0, n) (its one row; ANALYZE's too),
   the plan of statement q, sql[0, sn), in the same tree grid, its first
   line "Query q: Total cost" (pgAdmin's); rows and estimates of every
   loop.  j's strings are decoded in place.  0 ok, -1 out of memory. */
int plan_pg(char *j, size_t n, int q, const char *sql, size_t sn, Str *o);
#endif
