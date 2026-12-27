/* A call that takes seconds, stepped over (reviews/pr-310-repro/step.c) */
volatile unsigned spin = 4000000000u, sum, early;
static void never(void) { sum = 1; }
static void work(void)
{
  while (spin) {
    spin -= 1;
    sum += spin;
  }
}
int main(void)
{
  if (early) never();
  work();
  return 7;
}
