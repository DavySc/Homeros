#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <setjmp.h>
static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
__attribute__((noinline)) static long fib(long n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
__attribute__((noinline)) static long vla(int n) { volatile char b[n]; for (int i = 0; i < n; i++) b[i] = (char)i; return b[n - 1]; }
static volatile long hits;
static void on(int s) { hits += fib(3) + s; }
static jmp_buf jb;
__attribute__((noinline)) static void jump(int n) { if (n) jump(n - 1); else longjmp(jb, 1); }
__attribute__((noinline, force_align_arg_pointer)) static long aligned(long n) { volatile char b[64] __attribute__((aligned(64))); b[0] = (char)n; return fib(n) + b[0]; }
int main(int argc, char **argv) {
  (void)argv;
  int v[8] = {5, 3, 7, 1, 9, 2, 8, 6};
  signal(SIGUSR1, on);
  qsort(v, 8, sizeof *v, cmp);
  raise(SIGUSR1);
  if (!setjmp(jb)) jump(3);
  char *p = malloc(100); memset(p, 1, 100); free(p);
  long r = fib(5) + vla(argc + 40) + v[0] + hits + aligned(4);
  printf("%ld\n", r);
  return 0;
}
