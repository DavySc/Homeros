/* requirements (design/FEATURES.md): F4.19 */
/* Package 17's GitHub and Azure DevOps part (src/git/forge.h) without the
   two sites: what a remote names, answers as curl gives them, the inbox
   from tests/fuzz_forge's answers, and page.c on the loop with a curl of
   our own first in PATH, which keeps each config it is given and answers
   from a file.  Every name and number is made up. */
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "check.h"
#include "core.h"
#include "git.h"
#include "loop.h"
#include "../src/git/gitint.h"
#include "../src/git/forge.h"


static Str slurp(const char *path)
{
	Str s = { 0 };
	char b[4096];
	FILE *f = fopen(path, "r");
	for (size_t n; f && (n = fread(b, 1, sizeof b, f)); ) CHECK(!str_add(&s, b, n));
	if (f) fclose(f);
	CHECK(!str_add(&s, "", 0));
	return s;
}



/* --- the site --- */

/* --- answers --- */

static Page *page(int az)
{
	Page *p = calloc(1, sizeof *p);
	CHECK(p);
	*p = (Page){ .s = &inbox_screen, .now = 1800000000, .branch = "main" };
	CHECK(!forge_site(az ? "https://dev.azure.com/acme/web/_git/ledger" : "https://github.com/acme/ledger", &p->site));
	return p;
}

/* --- the inbox from the two sites' answers --- */

/* the lines of answers of file seed at now, their trailing ages out */
static void inbox(const char *seed, int az)
{
	Page *p = page(az);
	Str s = slurp(seed);
	CHECK(s.n > 2);
	const char *at = s.s + 2;
	for (int round = 0, asked = 1; asked; round++) {
		for (int i = 0; i < NRUN; i++) p->run[i].n = 0, p->run[i].cfg.n = 0, p->run[i].out.n = 0;
		p->s->ask(p, round);
		asked = 0;
		for (int i = 0; i < NRUN; i++) {
			for (int k = 0; k < p->run[i].n; k++) {
				const char *z = strchr(at, 0x1e);
				CHECK(z && (z = strchr(z, '\n')));
				CHECK(!str_add(&p->run[i].out, at, (size_t)(z + 1 - at)));
				at = z + 1;
			}
			asked += p->run[i].n;
			CHECK(!page_answers(p, &p->run[i]));
		}
	}
	CHECK(!*at);                       /* as many questions as the seed has answers */
	View v = { 0 };
	view_clear(&v);
	CHECK(sec_open(&v, T_STATUS, NULL, 0, 0) == 0);
	p->s->view(p, &v, 80);
	sec_close(&v);
	int bad = p->r.bad;
	CHECK(!sec_render(&v));
	printf("--- %s: bad (shown as \"git: out of memory\") = %d\n%s", seed, bad, v.text.s);
	view_free(&v);
	str_free(&s);
	page_free(p);
}


int main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) inbox(argv[i], 1);
	return 0;
}
