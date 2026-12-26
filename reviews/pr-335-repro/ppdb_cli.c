#include "ppdb.h"
#include <stdio.h>
#include <stdlib.h>
static PpdbPoint v[1 << 20];
int main(int c, char **a)
{
	for (int i = 1; i < c; i++) {
		printf("file %s\n", a[i]);
		FILE *in = fopen(a[i], "rb"); if (!in) { puts("not a pdb"); continue; }
		fseek(in, 0, SEEK_END); long n = ftell(in); rewind(in);
		unsigned char *b = malloc(n ? n : 1); if (fread(b, 1, n, in) != (size_t)n) return 2; fclose(in);
		Ppdb p;
		if (ppdb_open(&p, b, n)) { puts("not a pdb"); free(b); continue; }
		static char name[1 << 16];
		for (uint32_t d = 1; ppdb_doc(&p, d, name, sizeof name) >= 0; d++) printf("doc %u %s\n", d, name);
		for (uint32_t m = 1; m <= ppdb_methods(&p); m++) {
			long k = ppdb_points(&p, m, v, sizeof v / sizeof *v);
			if (k < 0) printf("bad %u\n", m);
			for (long j = 0; j < k; j++) printf("sp %u %u %u %u %u %u %u\n", m, v[j].il, v[j].doc, v[j].line, v[j].col, v[j].eline, v[j].ecol);
		}
		free(b);
	}
}
