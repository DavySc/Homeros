#include "h.h"
int helper(int v) { return add(v, 1); }
int other(void) { int q; return helper(2) + undefined_fn(3); }
