/* PR 296 review: Bombus's reader as sqlfmt.c calls it, for Windows (run under Wine): wcfg PATH */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "bombus.h"
#include "../tools/config.h"
int main(int argc, char **argv)
{
	static const BmOptions base = BM_OPTIONS_INIT;
	static CfgOptions co;
	char said[512] = "";
	int r = 0;
	clock_t s = clock();
	int N = argc > 2 ? 2000 : 1;
	for (int i = 0; i < N; i++) {
		Cfg *c = cfg_new();
		cfg_errors(c, said, sizeof said);
		r = cfg_resolve(c, argc > 1 && !strcmp(argv[1], "U") ? "w\\\xc3\x9c" "n\xc3\xaf c\xc3\xb8" "d\xc3\xa9" "\\sub\\q.sql" : argc > 1 && strcmp(argv[1], "-") ? argv[1] : NULL, &base, &co);
		cfg_free(c);
	}
	BmOptions o = cfg_options(&co);
	int v = co.style.keyword_case;
	(void)o;
	printf("r %d keyword_case %d said %s", r, v, *said ? said : "\n");
	if (N > 1) printf("%.1f us a call\n", (double)(clock() - s) / CLOCKS_PER_SEC * 1e6 / N);
	return 0;
}
