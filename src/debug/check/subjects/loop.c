/* A loop that comes to line 7 a thousand million times (check/editor.c part 6; the reviews of PR 243 and 244) */
volatile unsigned spin = 1000000000, sum;
int main(void)
{
  while (spin) {
    spin -= 1;
    sum += spin;
  }
  return 7;
}
