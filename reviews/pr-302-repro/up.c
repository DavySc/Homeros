#include <stdio.h>
struct pt { int x, y; };
static int leaf(int k) { int l = k * 2; return l + 1; }
static int mid(int a, struct pt p) { int m1 = a + 10; long m2 = p.y * 100; char name[4] = "mid"; int r = leaf(m1); return r + (int)m2 + name[0]; }
int main(void) { int top = 5; struct pt p = {3, 4}; double d = 1.5; int r = mid(top, p); printf("%d %f\n", r, d); return 0; }
