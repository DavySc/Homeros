#include "h.h"
int add(int a, int b) { return a + b; }
int twice(int x) { return add(x, x) + add(1, 2); }
int main(void) { int unused; return twice(3) + helper(1); }
