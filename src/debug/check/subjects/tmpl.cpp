/* A line with code in two functions (check/editor.c, part 5; PR 234's review): twice<int> and twice<long long>. */
template <class T> __declspec(noinline) T twice(T n)
{
  T doubled = n * 2;
  doubled += 1;
  return doubled;
}
int main(void)
{
  int a = twice<int>(1);
  long long b = twice<long long>(2);
  return a + (int)b - 8;
}
