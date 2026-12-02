/* Prints src/org's agenda for each directory as tools/org_agenda.el
   prints Org's (tools/org_agenda.py compares them): DIR/cmd is "NOW KEY
   REST", REST the day offset from today for a and d and the match (the
   rest of the line, blanks too) for m and M; the files DIR/NAME.org in
   name order. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "org.h"
#include "date.h"

static int by_name(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

static char *slurp(const char *path, size_t *n, size_t nul)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long k = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *s = malloc((size_t)k + nul);   /* exactly the text, so ASan sees a read past it */
	*n = fread(s, 1, (size_t)k, f);
	fclose(f);
	return s;
}

int main(int argc, char **argv)
{
	for (int a = 1; a < argc; a++) {
		char path[4096], *names[64];
		int nf = 0;
		DIR *d = opendir(argv[a]);
		struct dirent *de;
		while (d && (de = readdir(d)))
			if (nf < 64 && strlen(de->d_name) > 4 && !strcmp(de->d_name + strlen(de->d_name) - 4, ".org")) names[nf++] = strdup(de->d_name);
		if (d) closedir(d);
		qsort(names, (size_t)nf, sizeof *names, by_name);
		OrgFile f[64];
		for (int i = 0; i < nf; i++) {
			snprintf(path, sizeof path, "%s/%s", argv[a], names[i]);
			f[i].name = names[i];
			f[i].s = slurp(path, &f[i].n, 0);
		}
		snprintf(path, sizeof path, "%s/cmd", argv[a]);
		size_t cn;
		char *cmd = slurp(path, &cn, 1), key[2] = "", match[1024] = "";
		long now = 0;
		cmd[cn] = 0;
		int at0 = 0;
		sscanf(cmd, "%ld %1s%n", &now, key, &at0);
		at0 += cmd[at0] == ' ';   /* one blank: the match's own are kept */
		snprintf(match, sizeof match, "%.*s", (int)strcspn(cmd + at0, "\n"), cmd + at0);
		const char *base = strrchr(argv[a], '/');
		printf("== %s\n", base && base[1] ? base + 1 : argv[a]);
		size_t len, lines;
		const OrgAt *at;
		int day = key[0] == 'a' || key[0] == 'd';
		const char *t = org_agenda(f, nf, key[0], day ? "" : match, date_fdiv(now, 1440) + (day ? atol(match) : 0), now, &len, &at, &lines);
		if (!t) printf("!error\n--\n");
		else {
			fwrite(t, 1, len, stdout);
			printf("\n--\n");
			for (size_t i = 0; i < lines; i++)
				if (at[i].file < 0) printf("-\n"); else printf("%s %zu\n", names[at[i].file], at[i].pos);
			printf("--\n");
		}
		for (int i = 0; i < nf; i++) free((void *)f[i].s), free(names[i]);
		free(cmd);
	}
	return 0;
}
