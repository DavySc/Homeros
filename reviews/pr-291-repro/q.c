#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
int main(int argc, char **argv) {
  int v[8] = {5, 3, 7, 1, 9, 2, 8, 6};
  if (argc > 1) return (int)strlen((char *)8);
  qsort(v, 8, sizeof *v, cmp);
  printf("%d\n", v[0]);
  return 0;
}
