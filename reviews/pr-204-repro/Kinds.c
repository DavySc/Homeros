/* A program whose locals are the kinds Locals must mark right: which rows open (review of PR 204). */
typedef struct { int a; char b; double c; } Pair;
typedef struct { } None;
__declspec(noinline) static int deep(int n) { return n ? deep(n - 1) + 1 : 0; }
static int add(int a) { return a + 1; }
int main(void)
{
  char word[8] = "abc";
  char *text = word;
  void *any = word;
  int (*fn)(int) = add;
  int *null = 0;
  int nums[100];
  Pair pair = {1, 'b', 3.0};
  int last = 7;
  for (int i = 0; i < 100; i += 1) nums[i] = i;
  last += fn(nums[3]) + (any != 0) + (null != 0) + pair.a + text[0];
  return deep(70) + last;
}
