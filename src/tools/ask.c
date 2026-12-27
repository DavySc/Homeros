/* :Ask (tools.h): a question about some lines, to the Claude Code in Rex's
   agent pane.  One at a time: `rex do` ends once Rex has put it in. */
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "tools.h"
#include "core.h"
#include "json.h"
#include "loop.h"
#include "str.h"
#include "syntax.h"
#include "text.h"

enum { MOST = 100000, WAIT_MS = 5000 };   /* the most text sent, in bytes (Davy's yes to the design) */

/* rex's process (-1 none), what is asked about, rex's stderr */
static struct { Editor *e; int proc; Str what, err; } A = { .proc = -1 };

static void late(void *ctx)
{
	(void)ctx;
	A.err.n = 0;
	str_addz(&A.err, "Ask: no answer from Rex in 5 s. Look in Claude's pane before you ask again\n");
	proc_kill(A.proc);
}

static void on_rex(void *ctx, int stream, const char *b, size_t n)
{
	(void)ctx;
	if (stream == 2 && n) str_add(&A.err, b, n);
	if (stream) return;
	loop_timer(late, NULL, -1);
	A.proc = -1;
	if (!n) core_msg(A.e, "Asked Claude about %s", A.what.s);
	else if (A.err.n) core_msg(A.e, "%.*s", (int)strcspn(A.err.s, "\r\n"), A.err.s);
	else core_msg(A.e, "Ask: rex ended with exit code %zu", n);
	core_changed = 1;
}

/* s without the characters that would be keys in Claude's pane: the
   control ones (0x80 to 0x9F too, C2 and the byte in UTF-8), in one line
   each a blank, else but newline and tab */
static void clean(Str *s, int line)
{
	size_t k = 0;
	for (size_t i = 0; i < s->n; i++) {
		unsigned char c = (unsigned char)s->s[i];
		if (c == 0xC2 && (unsigned char)s->s[i + 1] < 0xA0) i++;
		else if (line && c < ' ') s->s[k++] = ' ';
		else if ((c >= ' ' && c != 127) || c == '\n' || c == '\t') s->s[k++] = (char)c;
	}
	s->n = k;
}

void tools_ask(Editor *e, size_t l1, size_t l2, const char *q)
{
	const Buf *b = e->buf;
	size_t a = text_line_start(b->text, l1), z = text_line_start(b->text, l2 + 1), n;
	if (!getenv("REX_BLOCK")) { core_msg(e, "Ask: Homeros is not running in Rex"); return; }
	if (A.proc >= 0) { core_msg(e, "Ask: still asking about %s", A.what.s); return; }
	if (syntax_conns(b->full)) { core_msg(e, "Ask: not sent, this file holds passwords"); return; }
	if (z - a > MOST) { core_msg(e, "Ask: more than 100 KB, ask about fewer lines and name the file"); return; }
	char cwd[PATH_MAX];
	const char *name = b->full ? b->full : b->status ? b->status : "[No Name]";
	n = strlen(name);
	if (b->full && getcwd(cwd, sizeof cwd)) name = path_rel(cwd, strlen(cwd), name, &n);
	A.what.n = A.err.n = 0;
	str_addf(&A.what, "%.*s:%zu", (int)n, name, l1 + 1);
	if (l2 > l1) str_addf(&A.what, "-%zu", l2 + 1);
	Str c = { 0 }, o = { 0 }, u = { 0 };
	str_addf(&c, "%s%s\n", A.what.s, core_modified(b) ? " (unsaved changes)" : "");
	int nd;
	const LspDiag *d = lsp_diags(b->lsp, &nd);
	for (int i = 0; i < nd; i++) {
		size_t l = text_line_of(b->text, d[i].a);
		if (l < l1 || l > l2) continue;
		str_addf(&c, "line %zu: ", l + 1);
		lsp_diag_line(&c, d + i);
		str_lit(&c, "\n");
	}
	for (const char *s; a < z; a += n) {
		s = text_chunk(b->text, a, &n);
		if (n > z - a) n = z - a;
		str_add(&c, s, n);
	}
	str_addz(&u, q);
	clean(&u, 1), clean(&c, 0);
	str_lit(&o, "{\"question\":\"");
	str_addq(&o, u.s, u.n);
	str_lit(&o, "\",\"context\":\"");
	str_addq(&o, c.s, c.n);
	if (str_lit(&o, "\"}")) core_msg(e, "Ask: out of memory");
	else if ((A.proc = proc_spawn((char *[]){ "rex", "do", "ask_agent", "--args", "-", NULL }, NULL, on_rex, NULL)) < 0) core_msg(e, "Ask: rex did not start");
	else {
		A.e = e;
		proc_write(A.proc, o.s, o.n);
		proc_close(A.proc);
		loop_timer(late, NULL, WAIT_MS);
	}
	str_free(&c), str_free(&o), str_free(&u);
}
