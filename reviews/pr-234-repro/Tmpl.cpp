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
