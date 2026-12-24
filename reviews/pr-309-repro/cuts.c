/* scripts on stdin, each ended by a 0 byte; a line for each: the offsets split() cuts at, or "R" first when db2_query's net would run nothing */
#include "../Homeros/src/sql/db2.c"
#include <stdio.h>
int main(void)
{
	static char buf[1u << 30];
	size_t n = fread(buf, 1, sizeof buf, stdin), p = 0;
	while (p < n) {
		size_t l = strlen(buf + p);
		Db2 d = {0};
		d.sql.s = buf + p, d.sql.n = l;
		size_t a, e;
		const char *s = d.sql.s;
		size_t n = l;
		int r = 0;
		while (split(&d, &a, &e)) r |= ANY(a, "END", "ELSE", "ELSEIF", "UNTIL", "WHEN");
		if (r) printf("R ");
		d.next = 0;
		while (split(&d, &a, &e)) printf("%zu ", e);
		putchar('\n');
		p += l + 1;
	}
	return 0;
}
