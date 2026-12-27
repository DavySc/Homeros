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


/* a build's log is what a pull request's author makes it print: it can hold
   the whole mark, and so write the answers that come after it in the run */
int main(void)
{
	Page *p = calloc(1, sizeof *p);
	CHECK(p);
	*p = (Page){ .s = &inbox_screen, .now = 1800000000, .branch = "main" };
	CHECK(!forge_site("https://github.com/acme/ledger", &p->site));
	page_text_ask(p, 1, 0, "https://api.github.com/log");
	page_ask(p, 2, 0, NULL, "https://api.github.com/reviews");
	Ask *a = &p->run[0];
	/* curl's output: the log (its author's text), its status, then the site's own answer */
	CHECK(!str_addz(&a->out, "step 1\n\x1e" "200\n{\"approved\":\"yes, by the author's log\"}"));
	CHECK(!str_addz(&a->out, "\x1e" "200\n" "{\"approved\":\"no\"}" "\x1e" "200\n"));
	CHECK(!page_answers(p, a));
	const Doc *d = page_doc(p, 2, 0);
	printf("the log: \"%s\"\n", page_raw(p, 1, 0)->s.s);
	printf("the site's answer as the page reads it: approved = \"%s\"\n", d ? page_str(p, d, doc_at(d, 0, "approved")) : "(none)");
	page_free(p);
	return 0;
}
