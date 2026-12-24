/* prints the statements split() makes of a script: stdin, or each argv; pieces separated by a line "@@" */
#include "../Homeros/src/sql/db2.c"
#include <stdio.h>
int main(void)
{
	static char buf[1 << 20];
	size_t n = fread(buf, 1, sizeof buf - 1, stdin);
	Db2 d = {0};
	d.sql.s = buf, d.sql.n = n;
	size_t a, e;
	while (split(&d, &a, &e)) { fwrite(buf + a, 1, e - a, stdout); fputs("\n@@\n", stdout); }
	return 0;
}
