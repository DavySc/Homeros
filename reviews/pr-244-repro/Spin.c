/* PR 244 review: a loop that comes to line 7 a thousand million times */
volatile unsigned spin = 1000000000, sum;
int main(void)
{
  while (spin) {
    spin -= 1;
    sum += spin;
  }
  return 7;
}
