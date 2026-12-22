/* chk DIALECT FILE: bm_check's findings on FILE as Homeros asks for them, one a line, with 20 bytes of the text */
#include "bombus.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
	if (argc < 3) return 2;
	BmOptions o = BM_OPTIONS_INIT;
	o.dialect = argv[1][0] == 'p' ? BM_PG : argv[1][0] == 'd' ? BM_DB2 : BM_TSQL;
	o.today = 20261222;
	FILE *fp = fopen(argv[2], "rb");
	if (!fp) return 2;
	fseek(fp, 0, SEEK_END);
	size_t len = (size_t)ftell(fp), nf = 0;
	rewind(fp);
	char *s = malloc(len + 1);
	if (fread(s, 1, len, fp) != len) return 2;
	BmFinding *f = NULL;
	int rc = bm_check(s, len, &o, &f, &nf, NULL);
	for (size_t i = 0; i < nf; i++) {
		printf("%zu %s | %s | %s | %d %d | ", f[i].at, bm_rule_name(f[i].rule), f[i].msg, f[i].fix ? f[i].fix : "-", f[i].want, f[i].have);
		for (size_t k = f[i].at > 12 ? f[i].at - 12 : 0; k < f[i].at + 12 && k < len; k++) printf(s[k] == '\t' ? "\\t" : s[k] == '\n' ? "\\n" : s[k] == '\r' ? "\\r" : "%c", s[k]);
		printf("\n");
	}
	return rc;
}
