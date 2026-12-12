/* plan_ms on a file: the tree it draws */
#include <stdio.h>
#include "../../src/sql/plan.h"
int main(int c, char **v) { static char x[1 << 22]; FILE *f = fopen(v[c - 1], "rb"); size_t n = fread(x, 1, sizeof x, f); Str o = { 0 }; int r = plan_ms(x, n, &o); fwrite(o.s, 1, o.n, stdout); return r; }
