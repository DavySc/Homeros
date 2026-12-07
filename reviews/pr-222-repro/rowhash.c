/* row_hash before (main bf7b5bed) and after (PR 222 cf1d39cf), 60x240 grid, as shift() calls it: two grids a frame */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "grid.h"
#include "str.h"
static unsigned long old_hash(const Grid *g, int r)
{
	unsigned long h = 2166136261u;
	for (const Cell *x = &g->c[r * g->cols], *e = x + g->cols; x < e; x++) {
		if (x->attr == ATTR_DIM) continue;
		h = (h ^ x->len) * 16777619u;
		h = (h ^ x->attr) * 16777619u;
		h = (h ^ x->face) * 16777619u;
		for (int i = 0; i < x->len && i < 4; i++) h = (h ^ x->ch[i]) * 16777619u;
	}
	return h;
}
static unsigned long new_hash(const Grid *g, int r)
{
	uint32_t h = STR_HASH0;
	for (const Cell *x = &g->c[r * g->cols], *e = x + g->cols; x < e; x++) {
		if (x->attr == ATTR_DIM) continue;
		h = str_hash(h, &x->len, sizeof x->len);
		h = str_hash(h, &x->attr, sizeof x->attr);
		h = str_hash(h, &x->face, sizeof x->face);
		h = str_hash(h, x->ch, (size_t)(x->len < 4 ? x->len : 4) * sizeof *x->ch);
	}
	return h;
}
static inline uint32_t ih(uint32_t h, const void *p, size_t n) { for (size_t i = 0; i < n; i++) h = (h ^ ((const unsigned char *)p)[i]) * 16777619u; return h; }
static unsigned long inl_hash(const Grid *g, int r)
{
	uint32_t h = STR_HASH0;
	for (const Cell *x = &g->c[r * g->cols], *e = x + g->cols; x < e; x++) {
		if (x->attr == ATTR_DIM) continue;
		h = ih(h, &x->len, sizeof x->len);
		h = ih(h, &x->attr, sizeof x->attr);
		h = ih(h, &x->face, sizeof x->face);
		h = ih(h, x->ch, (size_t)(x->len < 4 ? x->len : 4) * sizeof *x->ch);
	}
	return h;
}
static unsigned long one_hash(const Grid *g, int r)
{
	uint32_t h = STR_HASH0;
	for (const Cell *x = &g->c[r * g->cols], *e = x + g->cols; x < e; x++)
		if (x->attr != ATTR_DIM) h = str_hash(h, x, 8);
	return h;
}
static unsigned long step_hash(const Grid *g, int r)
{
	uint32_t h = STR_HASH0;
	for (const Cell *x = &g->c[r * g->cols], *e = x + g->cols; x < e; x++) {
		if (x->attr == ATTR_DIM) continue;
		h = STR_HASH_STEP(STR_HASH_STEP(STR_HASH_STEP(h, x->len), x->attr), x->face);
		for (int i = 0; i < x->len && i < 4; i++) h = STR_HASH_STEP(h, x->ch[i]);
	}
	return h;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int main(int argc, char **argv)
{
	Grid g = { 0 }; g.rows = 60; g.cols = 240; g.c = calloc(60 * 240, sizeof(Cell));
	srand(1);
	for (int i = 0; i < 60 * 240; i++) { Cell *x = &g.c[i]; x->len = 1 + (rand() % 20 == 0) * 2; x->ch[0] = 'a' + rand() % 26; x->ch[1] = 0x80; x->ch[2] = 0x81; x->face = rand() % 300; }
	int frames = 2000, which = argv[1][0] == 's' ? 4 : argv[1][0] == 'n' ? 1 : argv[1][0] == 'i' ? 2 : argv[1][0] == '1' ? 3 : 0; (void)argc;
	unsigned long s = 0;
	double t = now();
	for (int f = 0; f < frames; f++) for (int k = 0; k < 2; k++) for (int r = 0; r < 60; r++) s += which == 4 ? step_hash(&g, r) : which == 1 ? new_hash(&g, r) : which == 2 ? inl_hash(&g, r) : which == 3 ? one_hash(&g, r) : old_hash(&g, r);
	printf("%s %.1f us/frame (%lx)\n", argv[1], (now() - t) * 1e3 / frames, s);
}
