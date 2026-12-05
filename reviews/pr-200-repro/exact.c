/* org_struct at every byte of each text, every command, the text in an
   exact malloc; then a second command on the result at the cursor */
#include "org.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char cmds[] = "<>KJPp}{][uhtTM*x";
static long calls;
static char *apply(const char *s, size_t n, const OrgEdit *e, size_t *m)
{
	*m = n - (e->b - e->a) + e->len;
	char *t = malloc(*m ? *m : 1);
	memcpy(t, s, e->a); memcpy(t + e->a, e->r, e->len); memcpy(t + e->a + e->len, s + e->b, n - e->b);
	return t;
}
static int one(const char *name, const char *s, size_t n, size_t pos, int c, int depth)
{
	OrgEdit e;
	int r = org_struct(s, n, pos, c, &e);
	calls++;
	if (r) return 0;
	if (e.a > e.b || e.b > n) { printf("BAD span %s pos %zu cmd %c\n", name, pos, c); return 1; }
	size_t m; char *t = apply(s, n, &e, &m);
	if (e.cur > m) printf("BAD cur %s pos %zu cmd %c cur %zu m %zu\n", name, pos, c, e.cur, m);
	else if (e.cur < m && ((unsigned char)t[e.cur] & 0xC0) == 0x80 && !(pos < n && ((unsigned char)s[pos] & 0xC0) == 0x80)) printf("MIDCHAR %s pos %zu cmd %c cur %zu\n", name, pos, c, e.cur);
	if (e.err && (m != n || memcmp(s, t, n) || e.cur != pos)) printf("BAD err %s pos %zu cmd %c\n", name, pos, c);
	if (depth) for (const char *d = cmds; *d; d++) one(name, t, m, e.cur <= m ? e.cur : m, *d, depth - 1);
	free(t);
	return 0;
}
int main(int argc, char **argv)
{
	int depth = atoi(argv[1]);
	for (int i = 2; i < argc; i++) {
		FILE *f = fopen(argv[i], "rb");
		if (!f) continue;
		static char buf[1 << 16];
		size_t n = fread(buf, 1, sizeof buf, f);
		fclose(f);
		char *s = malloc(n ? n : 1);
		memcpy(s, buf, n);
		for (size_t pos = 0; pos <= n; pos++) {
			if (pos < n && ((unsigned char)s[pos] & 0xC0) == 0x80) continue;
			for (const char *c = cmds; *c; c++) one(argv[i], s, n, pos, *c, depth);
		}
		free(s);
	}
	printf("%ld calls\n", calls);
	return 0;
}
