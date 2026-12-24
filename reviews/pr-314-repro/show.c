/* Review of PR 314: the story screen on a seed file (the format of
   tests/fuzz_forge/: two bytes, then each answer, "\x1e", its status and a
   line end), as tests/fuzz_forge.c feeds it.  Prints the questions asked,
   the page at the width given, and for each item what the browser would
   get and the hint.  Built with the test's own link line (run.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "../src/git/forge.h"

static const char *in; static size_t left;
static void feed(Ask *a)
{
	a->out.n = 0;
	for (int i = 0; i < a->n; i++) {
		const char *e = left ? memchr(in, 0x1e, left) : NULL, *z = e ? memchr(e, '\n', left - (size_t)(e - in)) : NULL;
		size_t n = z ? (size_t)(z + 1 - in) : left;
		if (!left) break;
		CHECK(!str_add(&a->out, in, n));
		in += n; left -= n;
	}
}

int main(int argc, char **argv)
{
	if (argc < 4) return 2;
	int az = atoi(argv[2]), w = argc > 4 ? atoi(argv[4]) : 80, quiet = argc > 5;
	FILE *f = fopen(argv[1], "rb");
	CHECK(f);
	static char buf[64 << 20];
	size_t size = fread(buf, 1, sizeof buf, f);
	fclose(f);
	Page *p = calloc(1, sizeof *p);
	*p = (Page){ .s = &story_screen, .id = atoll(argv[3]), .now = 1800000000, .branch = "main" };
	CHECK(!forge_site(az ? "https://dev.azure.com/acme/web/_git/ledger" : "git@github.com:acme/ledger.git", &p->site));
	in = buf + 2; left = size - 2;
	for (int round = 0, asked = 1; asked; round++) {
		for (int i = 0; i < NRUN; i++) p->run[i].n = p->run[i].git = 0, p->run[i].cfg.n = 0;
		p->s->ask(p, round);
		asked = 0;
		for (int i = 0; i < NRUN; i++) {
			Ask *a = &p->run[i];
			asked += a->n;
			if (!a->n) continue;
			if (!quiet) printf("--- round %d run %d: %d questions\n%.*s", round, i, a->n, (int)(a->cfg.n > 3000 ? 3000 : a->cfg.n), a->cfg.s);
			else printf("--- round %d run %d: %d questions, %zu bytes of config\n", round, i, a->n, a->cfg.n);
			feed(a);
			CHECK(!page_answers(p, a));
		}
	}
	View v = { 0 };
	view_clear(&v);
	CHECK(sec_open(&v, T_STATUS, NULL, 0, 0) == 0);
	p->s->view(p, &v, w);
	while (v.nopen) sec_close(&v);
	CHECK(!sec_render(&v));
	printf("--- page (bad %d)\n", p->r.bad);
	fwrite(v.text.s, 1, v.text.n, stdout);
	printf("--- items\n");
	for (int i = 0; i < v.nsec; i++) {
		if (v.sec[i].type != T_ITEM) continue;
		Str u = { 0 };
		p->s->url(p, &v, i, &u);
		printf("[%s] browser: %.*s | %s\n", sec_value(&v, i), (int)u.n, u.s ? u.s : "", p->s->hint(p, &v, i));
		str_free(&u);
	}
	view_free(&v);
	page_free(p);
	return 0;
}
