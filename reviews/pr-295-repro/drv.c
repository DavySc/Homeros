/* drv DIALECT LIST: calls the Bombus library on each file of LIST as Homeros's src/sqlfmt/sqlfmt.c does
   (BM_OPTIONS_INIT, only the dialect set) and prints, per file, a hash of every result: bm_format's text and
   findings, bm_check's findings, bm_statements's spans, bm_edit for the whole text and for each statement.
   Built against two pins, the two outputs are compared with diff.  -v prints the results themselves. */
#include "bombus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned long long h;
static int verbose;
static void mix(const void *p, size_t n) { const unsigned char *s = p; while (n--) h = (h ^ *s++) * 1099511628211ull; }
static void mixs(const char *s) { if (s) mix(s, strlen(s) + 1); else mix("\1", 1); }
static void finds(const char *what, int rc, BmFinding *f, size_t n)
{
	h = 14695981039346656037ull;
	mix(&rc, sizeof rc);
	for (size_t i = 0; i < n; i++) {
		mix(&f[i].at, sizeof f[i].at), mix(&f[i].rule, sizeof(int)), mixs(f[i].msg), mixs(f[i].fix), mix(&f[i].want, sizeof(int)), mix(&f[i].have, sizeof(int));
		mixs(bm_rule_name(f[i].rule));
		int l = bm_rule_is_lint(f[i].rule);
		mix(&l, sizeof l);
		if (verbose) printf("  %s %zu %s(%d,lint %d) %s | %s | %d %d\n", what, f[i].at, bm_rule_name(f[i].rule), f[i].rule, l, f[i].msg, f[i].fix ? f[i].fix : "-", f[i].want, f[i].have);
	}
	printf(" %s %d %zu %016llx\n", what, rc, n, h);
}
int main(int argc, char **argv)
{
	if (argc > 3) verbose = 1;
	BmOptions o = BM_OPTIONS_INIT;
	o.dialect = argv[1][0] == 'p' ? BM_PG : argv[1][0] == 'd' ? BM_DB2 : BM_TSQL;
	o.today = 20261222;   /* Homeros leaves the clock; pinned here so two runs on two days compare */
	FILE *l = fopen(argv[2], "r");
	char path[4096];
	while (fgets(path, sizeof path, l)) {
		path[strcspn(path, "\n")] = 0;
		FILE *fp = fopen(path, "rb");
		if (!fp) { printf("%s: cannot open\n", path); continue; }
		fseek(fp, 0, SEEK_END);
		size_t len = (size_t)ftell(fp), on = 0, nf = 0, ns = 0;
		rewind(fp);
		char *s = malloc(len + 1), *out = NULL;
		if (fread(s, 1, len, fp) != len) return 2;
		fclose(fp);
		printf("%s %zu\n", path, len);
		BmFinding *f = NULL;
		int rc = bm_format(s, len, &o, &out, &on, &f, &nf);
		h = 14695981039346656037ull;
		if (!rc) mix(out, on);
		printf(" format %d %zu %016llx\n", rc, on, h);
		if (verbose && !rc) fwrite(out, 1, on, stdout);
		finds("format-findings", rc, f, rc ? 0 : nf);
		bm_free_findings(NULL, f);
		size_t (*sp)[2] = NULL;
		int rs = bm_statements(s, len, &o, &sp, &ns);
		h = 14695981039346656037ull;
		if (!rs) mix(sp, ns * sizeof *sp);
		printf(" statements %d %zu %016llx\n", rs, ns, h);
		if (!rc) {
			h = 14695981039346656037ull;
			for (size_t i = 0; i <= (rs ? 0 : ns); i++) {
				size_t a = i ? sp[i - 1][0] : 0, z = i ? sp[i - 1][1] : len, oa = 0, oz = 0;
				int re = bm_edit(s, len, out, on, &o, &a, &z, &oa, &oz);
				mix(&re, sizeof re);
				if (!re) mix(&a, sizeof a), mix(&z, sizeof z), mix(&oa, sizeof oa), mix(&oz, sizeof oz);
			}
			printf(" edits %016llx\n", h);
			/* the result checked again, and formatted again: nothing left, nothing changes */
			char *o2 = NULL; size_t n2 = 0;
			int r2 = bm_format(out, on, &o, &o2, &n2, NULL, NULL);
			printf(" again %d %d\n", r2, !r2 && n2 == on && !memcmp(out, o2, on));
			bm_free_text(NULL, o2);
		}
		bm_free_spans(NULL, sp);
		bm_free_text(NULL, out);
		f = NULL, nf = 0;
		rc = bm_check(s, len, &o, &f, &nf, NULL);
		finds("check", rc, f, rc ? 0 : nf);
		bm_free_findings(NULL, f);
		free(s);
	}
	return 0;
}
