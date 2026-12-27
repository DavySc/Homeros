/* PR 319 review: one screen on a file in tests/fuzz_forge/'s format (byte 0
   the screen, + 128 Azure DevOps; byte 1 the width - 10; then the answers,
   each ended by "\x1e" and its status).  Prints the page and how long the
   rounds and the view took.  usage: probe FILE [views] */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>
#include "../src/git/forge.h"

static const uint8_t *in; static size_t left;
static void feed(Ask *a)
{
	a->out.n = 0;
	for (int i = 0; i < a->n; i++) {
		const char *m = getenv("PROBE_MARK") ? getenv("PROBE_MARK") : "";
		const uint8_t *e = left ? memchr(in, 0x1e, left) : NULL, *z;
		while (e && *m && ((size_t)(in + left - e) <= strlen(m) || memcmp(e + 1, m, strlen(m)))) e = memchr(e + 1, 0x1e, left - (size_t)(e + 1 - in));
		z = e ? memchr(e, '\n', left - (size_t)(e - in)) : NULL;
		size_t n = z ? (size_t)(z + 1 - in) : left;
		if (!left) break;
		str_add(&a->out, (const char *)in, n);
		in += n; left -= n;
	}
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1], "rb");
	if (!f) return 2;
	fseek(f, 0, SEEK_END); long size = ftell(f); rewind(f);
	uint8_t *data = malloc((size_t)size + 1);
	if (fread(data, 1, (size_t)size, f) != (size_t)size) return 2;
	int views = argc > 2 ? atoi(argv[2]) : 1;
	const Screen *s = forge_screens[data[0] % 128 % NSCREEN];
	int w = 10 + data[1] % 120;
	Page *p = calloc(1, sizeof *p);
	*p = (Page){ .s = s, .id = 405, .sub = 7, .now = 1800000000, .branch = "main" };
	/* 81d02c45 on: the page's own mark stands after each answer's 0x1e; gen.py writes $PROBE_MARK there too */
#ifdef PROBE_HAS_MARK
	snprintf(p->mark, sizeof p->mark, "%s", getenv("PROBE_MARK") ? getenv("PROBE_MARK") : "");
#endif
	forge_site(data[0] & 128 ? "https://dev.azure.com/acme/web/_git/ledger" : "git@github.com:acme/ledger.git", &p->site);
	in = data + 2; left = (size_t)size - 2;
	double t0 = now();
	for (int round = 0, asked = 1; asked && round < 8; round++) {
		for (int i = 0; i < NRUN; i++) p->run[i].n = p->run[i].git = 0, p->run[i].cfg.n = 0;
		s->ask(p, round);
		asked = 0;
		for (int i = 0; i < NRUN; i++) {
			Ask *a = &p->run[i];
			asked += a->n;
			if (!a->n) continue;
			if (getenv("PROBE_CFG")) { fwrite(a->cfg.s, 1, a->cfg.n, stderr); fputc('\n', stderr); }
			feed(a);
			page_answers(p, a);
		}
	}
	double t1 = now();
	View v = { 0 };
	for (int i = 0; i < views; i++) {
		view_clear(&v);
		sec_open(&v, T_STATUS, NULL, 0, 0);
		s->view(p, &v, w);
		while (v.nopen) sec_close(&v);
		sec_render(&v);
	}
	double t2 = now();
	if (!getenv("PROBE_QUIET")) fwrite(v.text.s, 1, v.text.n, stdout);
	struct rusage ru;
	getrusage(RUSAGE_SELF, &ru);
	fprintf(stderr, "rounds %.3f s, %d view(s) %.3f s, %zu bytes shown, bad %d, peak %ld MB (input %ld MB)\n", t1 - t0, views, t2 - t1, v.text.n, p->r.bad, ru.ru_maxrss / 1024, size >> 20);
	view_free(&v);
	page_free(p);
	free(data);
	return 0;
}
