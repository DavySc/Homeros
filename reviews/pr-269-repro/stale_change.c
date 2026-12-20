/* reviewer, PR 269 finding 1: the server ends with "yyx0" for a buffer that holds "yx0".
   Lean's workers for the files shown last (lsp.c park(), Davy's card of
   2026-12-19): with five Lean files shown one after another, a fake Lean
   server must have at most three of them open at once, the shown one
   always; a file shown again is opened again, with what was typed into it
   while it was closed, and closing a closed one tells the server nothing. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "lsp.h"

static Editor e;
static char logf[96];

/* the server: each didOpen, didClose and didChange a line of the log
   ("o uri" with the text's first line, "l uri", "h uri"), every request
   answered with null */
static const char fake[] =
	"import sys, json\n"
	"r, w = sys.stdin.buffer, sys.stdout.buffer\n"
	"log = open(sys.argv[1], 'a')\n"
	"while True:\n"
	"    n = 0\n"
	"    while True:\n"
	"        l = r.readline()\n"
	"        if not l: sys.exit()\n"
	"        if l.strip() == b'': break\n"
	"        if l.lower().startswith(b'content-length:'): n = int(l.split(b':')[1])\n"
	"    m = json.loads(r.read(n))\n"
	"    k = m.get('method', '')\n"
	"    if k == 'textDocument/didOpen':\n"
	"        d = m['params']['textDocument']; log.write('o %s %s\\n' % (d['uri'].rsplit('/', 1)[1], d['text'].split('\\n')[0])); log.flush()\n"
	"    if k in ('textDocument/didClose', 'textDocument/didChange'):\n"
	"        log.write('%s %s %s\\n' % (k[17], m['params']['textDocument']['uri'].rsplit('/', 1)[1], json.dumps(m['params'].get('contentChanges','')))); log.flush()\n"
	"    if 'id' in m and k:\n"
	"        x = {'capabilities': {}} if k == 'initialize' else None\n"
	"        b = json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': x}).encode()\n"
	"        w.write(b'Content-Length: %d\\r\\n\\r\\n' % len(b) + b); w.flush()\n";

/* the files the server has open now, from the log ("f0.lean f3.lean ..."),
   after waiting for the log to stop growing; a second open of one open,
   or a close or change of one closed, is a failure */
static void open_now(char *out, size_t n)
{
	long was = -1, len = 0;
	for (int quiet = 0; quiet < 30; loop_once(10)) {
		FILE *f = fopen(logf, "r");
		len = 0;
		if (f) fseek(f, 0, SEEK_END), len = ftell(f), fclose(f);
		quiet = len == was ? quiet + 1 : 0;
		was = len;
	}
	int on[5] = { 0 };
	char l[256];
	FILE *f = fopen(logf, "r");
	CHECK(f);
	while (fgets(l, sizeof l, f)) {
		int i = l[3] - '0';
		CHECK(i >= 0 && i < 5);
		CHECK(on[i] == (l[0] != 'o'));
		on[i] = l[0] != 'l';
	}
	fclose(f);
	*out = 0;
	for (int i = 0; i < 5; i++)
		if (on[i]) snprintf(out + strlen(out), n - strlen(out), "%sf%d", *out ? " " : "", i);
}

static void show(const char *dir, int i)
{
	char p[96];
	snprintf(p, sizeof p, "%s/f%d.lean", dir, i);
	CHECK(!core_edit_file(&e, p, 1));
	lsp_goals(&e);
}

int main(void)
{
	char dir[] = "/tmp/homeros-parkXXXXXX", p[96], on[64];
	CHECK(mkdtemp(dir));
	snprintf(logf, sizeof logf, "%s/log", dir);
	snprintf(p, sizeof p, "%s/lakefile.lean", dir);
	FILE *f = fopen(p, "w");
	CHECK(f && !fclose(f));
	static const char *sargv[] = { "python3", "-c", fake, NULL, NULL }, *const roots[] = { "lakefile.lean", NULL };
	sargv[3] = logf;
	static const LspServer table[] = { { "lean", "lean4", sargv, roots, 1 }, { 0 } };
	lsp_servers = table;
	for (int i = 0; i < 5; i++) {
		snprintf(p, sizeof p, "%s/f%d.lean", dir, i);
		CHECK((f = fopen(p, "w")) && fprintf(f, "x%d\n", i) > 0 && !fclose(f));
	}
	snprintf(p, sizeof p, "%s/f0.lean", dir);
	CHECK(!core_open(&e, p));
	lsp_goals(&e);
	for (int i = 1; i < 5; i++) show(dir, i);
	open_now(on, sizeof on);
	CHECK(!strcmp(on, "f2 f3 f4"));
	/* one command: `:b f0 | s/^/y/ | b f4` (or a rename that reaches f0) */
	CHECK(!core_edit_file(&e, p, 1));
	CHECK(!core_edit(&e, 0, 0, "y", 1));
	show(dir, 4);            /* back in f4; then main.c's lsp_flush(e.buf) */
	lsp_flush(e.buf->lsp);
	/* one command: `:sp f0 | wincmd p` */
	CHECK(!core_split(&e, 0, 0));
	CHECK(!core_edit_file(&e, p, 1));
	CHECK(!core_win_goto(&e, 'p', 0));
	lsp_flush(e.buf->lsp);
	lsp_goals(&e);
	/* CTRL-W p: into f0's window */
	CHECK(!core_win_goto(&e, 'p', 0));
	lsp_flush(e.buf->lsp);
	lsp_goals(&e);
	open_now(on, sizeof on);
	f = fopen(logf, "r");
	char l[256];
	while (f && fgets(l, sizeof l, f)) fputs(l, stdout);   /* the last line: a didChange after f0's didOpen */
	printf("test_lsp_park: 5 Lean files, at most 3 open on the server, the shown one again with its text\n");
	core_free(&e);
	return 0;
}
