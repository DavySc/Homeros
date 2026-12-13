/* Lean and T-SQL colouring time: the texts of a colour recording (T lines, hex) joined, lexed REP times afresh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "text.h"
#include "tsql.h"
#include "index.h"
#include "lean.h"
static char line[1 << 24], *text;
static unsigned char *got;
int main(int argc, char **argv)
{
	FILE *in = fopen(argv[1], "r");
	int lean = atoi(argv[2]), rep = argc > 3 ? atoi(argv[3]) : 5;
	size_t n = 0, cap = 64u << 20;
	text = malloc(cap), got = malloc(cap);
	while (fgets(line, sizeof line, in))
		if (line[0] == 'T') {
			for (const char *h = line + 2; h[0] && h[1] && h[0] != '\n' && n < cap - 2; h += 2) { unsigned b; sscanf(h, "%2x", &b); text[n++] = (char)b; }
			text[n++] = '\n';
		}
	Text *t = text_new(text, n);
	unsigned long sum = 0;
	struct timespec a, b;
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &a);
	for (int k = 0; k < rep; k++) {
		Tsql *q = tsql_new(t, lean ? 3 : 0);
		if (lean) tsql_lines(q, lean_line);
		while (tsql_update(q, NULL) == 2) ;
		for (size_t p = 0; p < n; p += 4000) tsql_faces(q, p, p + 4000 < n ? p + 4000 : n, got + p);
		for (size_t i = 0; i < n; i += 97) sum += got[i];
		tsql_free(q);
	}
	clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &b);
	printf("%zu bytes x %d: %.1f ms (sum %lu)\n", n, rep, ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e6, sum);
	return 0;
}
