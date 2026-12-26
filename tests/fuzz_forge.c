/* The readers of GitHub's and Azure DevOps' answers on any bytes
   (src/git/forge.h): every screen asks its questions, gets the input as
   curl's output and shows itself and its preview.  The model: whatever the
   answers, every section lies inside its parent, each shown byte has a
   face, and no question holds a quote or a line end the site could have put there.
   tests/fuzz_forge/ holds answers in the two sites' formats (made up). */
#include <stdint.h>
#include <string.h>
#include "check.h"
#include "../src/git/forge.h"

static const uint8_t *in; static size_t left;

/* the next answer of the input into a's output */
static void feed(Ask *a)
{
	a->out.n = 0;
	for (int i = 0; i < a->n; i++) {
		const uint8_t *e = left ? memchr(in, 0x1e, left) : NULL, *z = e ? memchr(e, '\n', left - (size_t)(e - in)) : NULL;
		size_t n = z ? (size_t)(z + 1 - in) : left;
		if (!left) break;
		CHECK(!str_add(&a->out, (const char *)in, n));
		in += n; left -= n;
	}
}

static void shape(View *v)
{
	while (v->nopen) sec_close(v);
	for (int i = 1; i < v->nsec; i++) {
		const Sec *s = &v->sec[i], *p = &v->sec[s->parent];
		CHECK(s->start <= s->end && p->start <= s->start && s->end <= p->end);
	}
	CHECK(!sec_render(v));
	CHECK(v->text.n == v->face.n);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 2) return 0;
	const Screen *s = forge_screens[data[0] % 128 % NSCREEN];
	if (!s) return 0;
	int w = 10 + data[1] % 120;
	Page *p = calloc(1, sizeof *p);
	CHECK(p);
	*p = (Page){ .s = s, .id = 405, .sub = 7, .now = 1800000000, .branch = "main" };
	CHECK(!forge_site(data[0] & 128 ? "https://dev.azure.com/acme/web/_git/ledger" : "git@github.com:acme/ledger.git", &p->site));
	in = data + 2; left = size - 2;
	for (int round = 0, asked = 1; asked; round++) {
		CHECK(round < 8);
		for (int i = 0; i < NRUN; i++) p->run[i].n = p->run[i].git = 0, p->run[i].cfg.n = 0;
		s->ask(p, round);
		asked = 0;
		for (int i = 0; i < NRUN; i++) {
			Ask *a = &p->run[i];
			asked += a->n;
			if (!a->n) continue;
			/* each line of the config is one this side writes, whole */
			for (char *l = a->cfg.s, *e; *l && !a->git; l = e + 1) {
				CHECK((e = strchr(l, '\n')) && e[-1] == '"');
				CHECK(!strncmp(l, "url = \"https://", 15) || !strncmp(l, "header = \"", 10) || !strncmp(l, "data-raw = \"", 12));
			}
			feed(a);
			CHECK(!page_answers(p, a));
		}
	}
	View v = { 0 }, pv = { 0 };
	view_clear(&v);
	CHECK(sec_open(&v, T_STATUS, NULL, 0, 0) == 0);
	s->view(p, &v, w);
	CHECK(!p->r.bad);
	shape(&v);
	for (int i = 0; i < v.nsec; i++) {
		Str u = { 0 };
		CHECK(s->hint(p, &v, i));
		s->url(p, &v, i, &u);
		CHECK(!u.n || !strncmp(u.s, p->site.az ? "https://dev.azure.com/acme/web/" : "https://github.com/acme/ledger", 30));
		str_free(&u);
		if (!s->preview) continue;
		view_clear(&pv);
		CHECK(sec_open(&pv, T_STATUS, NULL, 0, 0) == 0);
		s->preview(p, &v, i, &pv, w);
		CHECK(!p->r.bad);
		shape(&pv);
	}
	view_free(&v); view_free(&pv);
	page_free(p);
	return 0;
}
