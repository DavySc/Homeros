/* bykey() and its helpers copied from src/sql/sql.c at 6531d1e3: is it an order? */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { const char *p; size_t n, kn, at; int i, k, occ; } Row;
static int integer(const char *p, size_t n) { size_t i = 0; while (i < n && p[i] >= '0' && p[i] <= '9') i++; return n && i == n; }
static int same(const Row *a, const Row *b) { return a->k == b->k && a->kn == b->kn && !memcmp(a->p, b->p, a->kn); }
static int bykey(const void *x, const void *y)
{
	const Row *a = x, *b = y;
	int c = memcmp(a->p, b->p, a->kn < b->kn ? a->kn : b->kn);
	if (a->k != b->k) return a->k < b->k ? -1 : 1;
	int ia = integer(a->p, a->kn), ib = integer(b->p, b->kn);
	if (ia != ib) return ia ? -1 : 1;   /* numbers first */
	if (a->kn != b->kn && (!c || ia)) return a->kn < b->kn ? -1 : 1;
	if (c) return c;
	return a->occ != b->occ ? (a->occ < b->occ ? -1 : 1) : a->i != b->i ? (a->i < b->i ? -1 : 1) : (a->at > b->at) - (a->at < b->at);
}
int main(int argc, char **argv)
{
	/* the three keys of the cycle */
	Row a = { "9", 1, 1, 0, 0, 0, 0 }, b = { "10", 2, 2, 0, 0, 0, 0 }, c = { "1a", 2, 2, 0, 0, 0, 0 };
	printf("9<10: %d  10<1a: %d  1a<9: %d\n", bykey(&a, &b) < 0, bykey(&b, &c) < 0, bykey(&c, &a) < 0);
	/* random key sets in two runs: after the two sorts align() does, is every key's pair adjacent? */
	const char *al = argc > 2 ? argv[2] : "0123456789ab";
	long bad = 0, N = argc > 1 ? atol(argv[1]) : 100000;
	srand(1);
	for (long t = 0; t < N; t++) {
		char key[64][8];
		Row r[128];
		int nk = 3 + rand() % 40, nr = 0;
		for (int j = 0; j < nk; j++) {
			int len = 1 + rand() % 3;
			for (int x = 0; x < len; x++) key[j][x] = al[rand() % strlen(al)];
			key[j][len] = 0;
			int dup = 0;
			for (int x = 0; x < j; x++) dup |= !strcmp(key[x], key[j]);
			if (dup) { j--; continue; }
		}
		for (int i = 0; i < 2; i++) for (int j = 0; j < nk; j++) {   /* both runs hold every key, in another order */
			int q = i ? (j * 7 + 3) % nk : j;
			if (i && nk % 7 == 0) q = nk - 1 - j;
			r[nr] = (Row){ key[q], strlen(key[q]), strlen(key[q]), (size_t)nr, i, 0, 0 }, nr++;
		}
		qsort(r, nr, sizeof *r, bykey);
		for (int j = 1; j < nr; j++) if (r[j].i == r[j - 1].i && same(&r[j], &r[j - 1])) r[j].occ = r[j - 1].occ + 1;
		qsort(r, nr, sizeof *r, bykey);
		int split = 0;
		for (int j = 0; j < nr; j++) {   /* each key must sit beside its other run's */
			int pair = (j > 0 && same(&r[j], &r[j - 1])) || (j + 1 < nr && same(&r[j], &r[j + 1]));
			split += !pair;
		}
		if (split) {
			if (!bad) { printf("first split (%d rows unpaired):", split); for (int j = 0; j < nr; j++) printf(" %s/%d", r[j].p, r[j].i); printf("\n"); }
			bad++;
		}
	}
	printf("%ld of %ld random key sets end with a key not beside its pair\n", bad, N);
	return 0;
}
