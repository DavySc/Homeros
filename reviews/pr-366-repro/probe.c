/* probe FILE: "dia<TAB>text|text": each window function offered */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "text.h"
#include "core.h"
#include "sql.h"
#include "/home/claude/pr2/src/snip/scope.h"
static const char *q0;
static void pr(void *c, const char *w, const char *k, const char *m, int p, const char *b)
{
	(void)c; if (!b) return;
	if (getenv("RAW")) { printf("\n%s\t%s\t%s\n", w, m, b); return; }
	char o[1 << 14]; size_t n = 0;
	for (; *b; b++) if (*b == '\\') o[n++] = *++b; else if (*b == '$') { while (*b != ':') b++; } else if (*b != '}') o[n++] = *b;
	o[n] = 0;
	const char *bar = strchr(q0, '|');
	if (getenv("SHOW")) printf("  %d %-36s %-44s %s\n", p, w, m, o);
	else printf("\3%s\t%.*s%s%s", w, (int)(bar - q0), q0, o, bar + 1);
}
int main(int c, char **v)
{
	(void)c;
	FILE *f = fopen(v[1], "r"); char d[] = "/tmp/wpXXXXXX", *l = NULL; size_t cap = 0; ssize_t n;
	if (!mkdtemp(d) || chdir(d)) return 1;
	setenv("XDG_CONFIG_HOME", d, 1), setenv("XDG_STATE_HOME", d, 1);
	mkdir("homeros", 0700), mkdir("ms", 0700), mkdir("pg", 0700), mkdir("ora", 0700), mkdir("db2", 0700);
	FILE *g = fopen("homeros/sql", "w"); fchmod(fileno(g), 0600);
	fprintf(g, "p pg 127.0.0.1:1 me - pass=x\no oracle 127.0.0.1:1 me X pass=x\ni db2 127.0.0.1:1 me - pass=x\ndir %s/pg p\ndir %s/ora o\ndir %s/db2 i\n", d, d, d); fclose(g);
	static Editor e; core_open(&e, "ms/q.sql");
	while ((n = getline(&l, &cap, f)) > 0) {
		if (n < 5) continue;
		l[n - 1] = 0; char *q = strchr(l, '\t'), p[32]; *q++ = 0;
		snprintf(p, sizeof p, "%s/q.sql", l); core_edit_file(&e, p, 1), sql_status(&e, e.buf);
		char *u = strdup(q), *w = u; for (char *r = q; *r; r++) *w++ = r[0] == '\\' && r[1] == 'n' ? r++, '\n' : *r; *w = 0;
		size_t at = (size_t)(strchr(u, '|') - u);
		core_edit(&e, 0, text_len(e.buf->text), u, strlen(u)); core_edit(&e, at, 1, "", 0);
		q0 = u; if (!getenv("SHOW")) printf("\2"); else printf("== %s: %s\n", l, u);
		scope_index(e.buf), scope_names(&e, at, at, pr, NULL);
		free(u);
	}
}
