#include "org.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>
extern long el_count;
int main(void)
{
	const char *t = "* h [/]\n- [ ] a [/]\n  - [ ] b\n  - [X] c\n";
	OrgEdit e;
	for (const char *c = "xMTt*"; *c; c++) { el_count = 0; org_struct(t, strlen(t), 12, *c, &e); printf("%c on the item: %ld parses\n", *c, el_count); }
	el_count = 0; org_struct(t, strlen(t), 0, 'x', &e); printf("x on the heading: %ld parses\n", el_count);
	size_t n = 0; char *b = malloc(1100000);
	for (int i = 0; n < 1000000; i++) n += (size_t)sprintf(b + n, "* TODO heading %d [/]\nsome body text for this heading\n- [ ] item %d\n  - [X] sub\n", i, i);
	for (int r = 0; r < 5; r++) { struct timespec a, z; clock_gettime(CLOCK_MONOTONIC, &a); el_count = 0; org_struct(b, n, n / 2 + 60, 'x', &e); clock_gettime(CLOCK_MONOTONIC, &z); printf("1 MB x: %.1f ms, %ld parses, err %s\n", (z.tv_sec - a.tv_sec) * 1e3 + (z.tv_nsec - a.tv_nsec) / 1e6, el_count, e.err ? e.err : "-"); }
	return 0;
}
