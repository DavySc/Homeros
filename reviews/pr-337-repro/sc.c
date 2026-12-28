/* reviewer's probe: what scope_names offers at | of each line of stdin (\n written as ¶), no server.
   usage: sc ms|pg|ora|db2 [kinds]   prints word:Kind ... (Keyword and Function left out unless "all") */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core.h"
#include "snip.h"
#include "sql.h"
#include "../src/snip/scope.h"
static int all;
static void names(void *ctx, const char *w, const char *kind, const char *menu, int pri)
{
	(void)ctx, (void)pri;
	if (!all && (*kind == 'K' || *kind == 'F')) return;
	printf(" %s:%c%s%s", w, *kind, menu ? "=" : "", menu ? menu : "");
}
int main(int argc, char **argv)
{
	char dir[] = "/tmp/rvscXXXXXX", *line = NULL, path[64];
	size_t cap = 0;
	FILE *c;
	static Editor e;
	all = argc > 2;
	if (!mkdtemp(dir) || chdir(dir) || mkdir("homeros", 0700) || mkdir("ms", 0700) || mkdir("pg", 0700) || mkdir("ora", 0700) || mkdir("db2", 0700)) return 2;
	setenv("XDG_CONFIG_HOME", dir, 1), setenv("XDG_STATE_HOME", dir, 1);
	c = fopen("homeros/sql", "w"), fchmod(fileno(c), 0600);
	fprintf(c, "p pg 127.0.0.1:1 me - pass=x\no oracle 127.0.0.1:1 me X pass=x\ni db2 127.0.0.1:1 me - pass=x\ndir %s/pg p\ndir %s/ora o\ndir %s/db2 i\n", dir, dir, dir);
	fclose(c);
	snprintf(path, sizeof path, "%s/q.sql", argv[1]);
	if (core_open(&e, path)) return 2;
	sql_status(&e, e.buf);
	while (getline(&line, &cap, stdin) > 0) {
		static char t[1 << 16];
		size_t n = 0, at = 0;
		for (char *p = line; *p && *p != '\n'; p++) {
			if (!strncmp(p, "¶", 2)) { t[n++] = '\n', p++; continue; }
			if (*p == '|' && !at) { at = n; continue; }
			t[n++] = *p;
		}
		core_edit(&e, 0, text_len(e.buf->text), t, n);
		scope_index(e.buf);
		printf("%s\n  =>", line[strlen(line) - 1] == '\n' ? (line[strlen(line) - 1] = 0, line) : line);
		int r = scope_names(&e, at, at, names, NULL);
		printf("  [r=%d]\n", r);
	}
	return 0;
}
