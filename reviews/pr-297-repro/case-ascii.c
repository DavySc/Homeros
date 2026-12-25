#include <stdio.h>
int map_case(int c, int up);
int main(void) { for (int c = 0x80; c < 0x110000; c++) { int l = map_case(c, 0), u = map_case(c, 1); if (l < 0x80) printf("lower U+%04X -> %c\n", c, l); if (u < 0x80) printf("upper U+%04X -> %c\n", c, u); } return 0; }
