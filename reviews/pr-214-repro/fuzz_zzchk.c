/* reviewer's: sqlfmt_check and sqlfmt_units on raw bytes */
#include <stdint.h>
#include <stdlib.h>
#include "sqlfmt.h"
#include "text.h"
int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n)
{
	Text *t = text_new((const char *)d, n);
	if (!t) abort();
	LspDiag *v;
	int nv = sqlfmt_check(t, &v);
	if (nv < 0) abort();
	for (int i = 0; i < nv; i++) {
		if (v[i].a > v[i].z || v[i].z > n || v[i].fz != v[i].z || v[i].sev < 1 || v[i].sev > 3 || !v[i].msg) abort();
		if (i && v[i].a < v[i - 1].a) abort();
		if (v[i].a == v[i].z && v[i].a < n) abort();
		free(v[i].msg);
	}
	free(v);
	size_t (*u)[2], nu = sqlfmt_units(t, &u);
	for (size_t i = 0; i < nu; i++) if (u[i][0] >= u[i][1] || u[i][1] > n || (i && u[i][0] < u[i - 1][1])) abort();
	text_free(t);
	return 0;
}
