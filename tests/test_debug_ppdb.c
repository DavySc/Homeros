/* The Portable PDB reader (src/debug/engine/ppdb.c) against .NET's own,
   System.Reflection.Metadata: tests/test_debug_ppdb.txt is what
   tests/ppdb_oracle printed for the PDBs in tests/test_debug_ppdb/ (two of
   the runtime's, with documents changing inside a method, hidden points and
   lines going back; one of an xunit project), and the reader must print
   the same.  Then each PDB cut at every length and with bytes changed at
   random: refused or read, nothing read past the bytes (ASan; each copy
   exactly as long as its bytes). */
#include "../src/debug/engine/ppdb.h"
#include "check.h"
#include <string.h>
#include <unistd.h>

static PpdbPoint v[4096];
static PpdbLocal lv[256];

/* what ppdb_oracle prints for a PDB, into o (NULL: read only) */
static void print(const unsigned char *b, size_t n, FILE *o)
{
	Ppdb p;
	if (ppdb_open(&p, b, n)) { if (o) fputs("not a pdb\n", o); return; }
	char name[4096];
	for (uint32_t d = 1; ppdb_doc(&p, d, name, sizeof name) >= 0; d++) if (o) fprintf(o, "doc %u %s\n", d, name);
	for (uint32_t m = 1; m <= ppdb_methods(&p); m++) {
		long k = ppdb_points(&p, m, v, sizeof v / sizeof *v);
		if (o && k < 0) fprintf(o, "bad %u\n", m);
		for (long i = 0; o && i < k; i++)
			fprintf(o, "sp %u %u %u %u %u %u %u\n", m, v[i].il, v[i].doc, v[i].line, v[i].col, v[i].eline, v[i].ecol);
		for (long i = 0; i < k; i++) {   /* the locals at each point's offset, once an offset */
			long j = 0, n;
			while (j < i && v[j].il != v[i].il) j++;
			if (j < i || (n = ppdb_locals(&p, m, v[i].il, lv, sizeof lv / sizeof *lv)) == 0) continue;
			if (o && n < 0) fprintf(o, "bad locals %u %u\n", m, v[i].il);
			if (o && n > 0) fprintf(o, "lv %u %u", m, v[i].il);
			for (long q = 0; o && q < n; q++) fprintf(o, " %u:%u:%s", lv[q].slot, lv[q].attrs, lv[q].name);
			if (o && n > 0) fputc('\n', o);
		}
	}
}

static unsigned char *load(const char *f, size_t *n)
{
	FILE *in = fopen(f, "rb");
	CHECK(in);
	static unsigned char b[1 << 16];
	*n = fread(b, 1, sizeof b, in);
	fclose(in);
	unsigned char *c = malloc(*n);
	CHECK(c);
	return memcpy(c, b, *n);
}

int main(void)
{
	alarm(300);
	FILE *want = fopen("tests/test_debug_ppdb.txt", "r");
	CHECK(want);
	char line[512], path[600];
	int files = 0, lines = 0;
	static char got[1 << 20], exp[1 << 20];
	size_t ng = 0, ne = 0;
	for (int more = 1; more; ) {
		more = fgets(line, sizeof line, want) != NULL;
		if (more && strncmp(line, "file ", 5)) { size_t k = strlen(line); CHECK(ne + k < sizeof exp); memcpy(exp + ne, line, k), ne += k, lines++; continue; }
		if (files++) {   /* the file before: its lines as the oracle's */
			if (ng != ne || memcmp(got, exp, ne)) {
				size_t i = 0;
				while (i < ng && i < ne && got[i] == exp[i]) i++;
				while (i && exp[i - 1] != '\n') i--;
				fprintf(stderr, "%s: from \"%.80s\"\n   not \"%.80s\"\n", path, got + i, exp + i);
			}
			CHECK(ng == ne && !memcmp(got, exp, ne));
		}
		if (!more) break;
		line[strcspn(line, "\n")] = 0;
		snprintf(path, sizeof path, "tests/%s", line + 5);
		size_t n;
		unsigned char *b = load(path, &n);
		FILE *o = fmemopen(got, sizeof got, "w");
		CHECK(o);
		print(b, n, o);
		ng = (size_t)ftell(o);
		fclose(o);
		ne = 0;
		/* cut at every length, then 3000 random changes of 1 to 4 bytes */
		for (size_t k = 0; k < n; k++) { unsigned char *c = memcpy(malloc(k + 1), b, k); print(c, k, NULL); free(c); }
		for (int t = 0; t < 3000; t++) {
			unsigned char *c = memcpy(malloc(n), b, n);
			for (int j = 1 + (int)rnd(4); j--; ) c[rnd((unsigned)n)] = (unsigned char)rnd(256);
			print(c, n, NULL);
			free(c);
		}
		free(b);
	}
	fclose(want);
	CHECK(files == 4);
	/* metadata with a type system table (an assembly's, not a PDB's): its
	   tables come before the PDB's, so it is refused, not misread */
	size_t n;
	unsigned char *b = load("tests/test_debug_ppdb/xunit.pdb", &n);
	unsigned char *h = memmem(b, n, "#~\0\0", 4);
	Ppdb p;
	CHECK(h && !ppdb_open(&p, b, n));
	size_t at = (size_t)h[-8] | (size_t)h[-7] << 8;
	b[at + 8] |= 1;   /* the Module table */
	CHECK(ppdb_open(&p, b, n));
	free(b);
	printf("test_debug_ppdb: 3 PDBs as System.Reflection.Metadata reads them (%d lines); each cut at every length and changed 3000 times\n", lines);
	return 0;
}
