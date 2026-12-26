#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <complex.h>
struct pt { int x, y; };
enum col { RED, GREEN, BLUE };
enum neg { MINUS = -1, ZERO, BIG = 0x7fffffff };
enum big { HUGE_E = 0xffffffffffull };
typedef struct { unsigned a : 3, b : 5; int c; unsigned long long w : 40; signed s : 7; bool f : 1; } bits_t;
struct __attribute__((packed)) pk { char c; int i : 20; unsigned j : 12; char t; };
union un { int i; float f; unsigned char b[4]; };
struct node { struct node *next; int v; char name[8]; };
struct anon { int k; union { int u1; float u2; }; struct { short s1, s2; }; };
struct flex { int n; int data[]; };
typedef int (*fn_t)(int);
static int twice(int x) { return 2 * x; }
static int g_static = 77;
int g_global = 88;
static int f(int n, struct pt p, const char *s, enum col c, double d, float fl, long double ld) {
  static int counter = 5;
  int arr[2][3] = {{1, 2, 3}, {4, 5, 6}};
  bits_t b = {5, 17, -2, 0xabcdef0123ull, -3, true};
  struct pk pk = {'x', -70000, 3000, 'y'};
  union un un = {.f = 1.5f};
  struct node n2 = {0, 2, "two"}, n1 = {&n2, 1, "one"};
  struct anon an = {1, {2}, {3, 4}};
  fn_t fp = twice;
  enum neg ng = MINUS;
  enum big bg = HUGE_E;
  enum col bad = (enum col)7;
  signed char sc = -5; unsigned char uc = 200; char ch = 'A';
  int8_t i8 = -8; uint8_t u8 = 250; int16_t i16 = -300; uint16_t u16 = 65000;
  int64_t i64 = -5000000000ll; uint64_t u64 = 18446744073709551615ull;
  bool yes = true; _Bool no = false;
  __int128 wide = ((__int128)1 << 100) + 7;
  float _Complex cx = 1.0f + 2.0f * I;
  const volatile int cv = 9;
  void *vp = &n1; int *ip = &arr[0][1]; int **ipp = &ip; const char *null_s = 0;
  char buf[6] = "hello"; wchar_t_dummy: ;
  unsigned short u16s[3] = {1, 2, 3};
  double dd[2] = {0.1, -1e300};
  char empty[1] = "";
  {
    int inner = 123; int n = 999;
    counter += inner + n;
  }
  int vla_n = n; int vla[vla_n]; vla[0] = 11; vla[6] = 17;
  return n + p.x + s[0] + c + (int)d + arr[1][1] + b.a + pk.i + un.i + n1.v + an.k + fp(1) + ng + (int)bg + bad + sc + uc + ch + i8 + u8 + i16 + u16 + (int)i64 + (int)u64 + yes + no + (int)wide + (int)crealf(cx) + cv + (vp != 0) + *ip + **ipp + (null_s == 0) + buf[0] + u16s[0] + (int)dd[0] + empty[0] + counter + (int)fl + (int)ld + vla[0] + g_static + g_global;
}
int main(void) { printf("%d\n", f(7, (struct pt){3, 4}, "hi", BLUE, 2.5, 1.25f, 3.75L)); return 0; }
