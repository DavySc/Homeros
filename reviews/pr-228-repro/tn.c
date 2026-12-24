/* times text_new on argv[1] bytes of 60-byte lines; prints ms */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "text.h"
int main(int c, char **v)
{
	size_t n = (size_t)atol(v[1]) << 20;
	char *s = malloc(n);
	for (size_t i = 0; i < n; i++) s[i] = i % 60 == 59 ? '\n' : 'a' + i % 23;
	struct timespec a, b;
	clock_gettime(CLOCK_MONOTONIC, &a);
	Text *t = text_new(s, n);
	clock_gettime(CLOCK_MONOTONIC, &b);
	if (!t || text_len(t) != n || text_lines(t) != n / 60) return 1;
	printf("%.1f\n", (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6);
	(void)c; return 0;
}
