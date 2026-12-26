struct b { unsigned a : 3, c : 5; int arr[2][3]; union { int u; float f; }; };
enum e { A, B = -1 };
typedef const volatile struct b *bp;
static int __attribute__((noinline)) g(int n, bp p, enum e e) { int t = 0; for (int i = 0; i < n; i++) { int k = p->arr[i & 1][i % 3] + e; t += k * i; } return t + p->a; }
static int __attribute__((cold, noinline)) h(int x) { static int s; return s += x; }
void _start(void) { struct b b = {1, 2, {{1, 2, 3}, {4, 5, 6}}, {7}}; int r = g(5, &b, B); if (r > 100) r = h(r); __asm__("mov $60, %eax; syscall"); }
