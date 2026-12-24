/* review of PR 252: Racket's and BQN's sessions at once */
#include <stdlib.h>
#include <unistd.h>
#include "grid.h"
#include "repl.h"
#include "session.h"

static const char *txt(Repl *s)
{
	static char t[2][2048];
	static int k;
	Buf *b = s->nr ? core_buf_find(&e, s->nr) : NULL;
	char *o = t[k ^= 1];
	o[b ? text_read(b->text, 0, o, text_len(b->text) < 2047 ? text_len(b->text) : 2047) : 0] = 0;
	return o;
}
static int wins(void) { int n = 0; for (Win *w = e.wins; w; w = w->next) n++; return n; }
static void spin(int n) { if (0) until(""); for (int i = 0; i < n; i++) loop_once(10); }


int main(void)
{
	char dir[] = "/tmp/zzbothXXXXXX";
	setvbuf(stdout, NULL, _IONBF, 0);
	CHECK(mkdtemp(dir) && !chdir(dir));
	FILE *f;
	CHECK((f = fopen("t.bqn", "w")) && fputs("a←1+2\n", f) >= 0 && !fclose(f));
	CHECK((f = fopen("r.rkt", "w")) && fputs("#lang racket/base\n(define x 5)\n(void (thread (lambda () (for ([i 10]) (sleep 0.1) (printf \"tick ~a\\n\" i)))))\n", f) >= 0 && !fclose(f));
	CHECK(!core_open(&e, "r.rkt"));
	Buf *rk = e.buf;
	keys_input(&e, KEY_F5, 0);
	spin(150);
	printf("racket after Run: [%s] windows %d\n", txt(&racket_repl), wins());
	CHECK(!core_edit_file(&e, "t.bqn", 0));
	Buf *bq = e.buf;
	keys_input(&e, KEY_F5, 0);
	spin(250);
	printf("racket: [%s]\nbqn: [%s]\nwindows %d, current is the BQN file %d\n", txt(&racket_repl), txt(&bqn_repl), wins(), e.buf == bq);
	/* SPC r in the BQN file hides BQN's only */
	int r1 = repl_interactions(&e);
	printf("SPC r: %d, bqn shown %d, racket shown %d, windows %d\n", r1, bqn_repl.nr && core_buf_find(&e, bqn_repl.nr) != NULL, racket_repl.nr != 0, wins());
	int rs = 0, bs = 0;
	for (Win *w = e.wins; w; w = w->next) rs += w->buf->nr == racket_repl.nr, bs += w->buf->nr == bqn_repl.nr;
	printf("windows on racket's %d, on bqn's %d\n", rs, bs);
	printf("SPC r again: %d\n", repl_interactions(&e));
	/* Enter in each goes to its own process */
	for (int i = 0; i < 4 && e.buf->nr != racket_repl.nr; i++) core_win_goto(&e, i < 2 ? 'j' : 'k', 1);
	printf("in racket's interactions %d\n", e.buf->nr == racket_repl.nr);
	type("GA(+ x 1)\n");
	spin(100);
	keys_input(&e, KEY_ESC, 0);
	for (int i = 0; i < 4 && e.buf->nr != bqn_repl.nr; i++) core_win_goto(&e, i < 2 ? 'j' : 'k', 1);
	printf("in bqn's interactions %d\n", e.buf->nr == bqn_repl.nr);
	type("GAa×2\n");
	spin(100);
	keys_input(&e, KEY_ESC, 0);
	printf("racket: [%s]\nbqn: [%s]\n", txt(&racket_repl), txt(&bqn_repl));
	/* F5 in BQN's interactions runs the BQN file again, not Racket's */
	keys_input(&e, KEY_F5, 0);
	spin(150);
	printf("after F5 in bqn's: racket [%s]\nbqn [%s] src racket %d bqn %d\n", txt(&racket_repl), txt(&bqn_repl), racket_repl.src == rk->nr, bqn_repl.src == bq->nr);
	return 0;
}
