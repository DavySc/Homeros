/* plan_pg on a file (PostgreSQL's EXPLAIN JSON): the tree it draws */
#include <stdio.h>
#include "../src/sql/plan.h"
int main(int c, char **v) { static char x[1 << 22]; FILE *f = fopen(v[c - 1], "rb"); size_t n = fread(x, 1, sizeof x, f); Str o = { 0 }; int r = plan_pg(x, n, 1, "select", 6, &o); fwrite(o.s, 1, o.n, stdout); str_free(&o); return r; }
