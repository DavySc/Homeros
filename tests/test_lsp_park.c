/* Lean's workers for the files shown last (lsp.c park(), Davy's card of
   2026-12-19): a fake Lean server must have at most five of its files
   open at once, and every file a window shows, in any tab page, however
   many; a file shown again is opened again with the buffer's text, sent
   once; a closed file hears nothing (a change, a save, a restart, its
   buffer closed); another server's files are not capped. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "core.h"
#include "loop.h"
#include "lsp.h"

static Editor e;
static char dir[] = "/tmp/homeros-parkXXXXXX", logs[2][96];

/* the server: keeps each file's text and logs a line for each initialize
   ("i"), didOpen ("p name"), didChange ("h name"), didClose ("l name"),
   didSave ("a name"), semantic tokens request ("n name") and Lean's RPC
   ("r name"), with the text's first line as the server holds it; a rename
   to NAME edits the file NAME, every other request is answered with null,
   and each version said elaborated (Lean's $/lean/fileProgress), so the
   goals window asks */
static const char fake[] =
	"import sys, json\n"
	"r, w = sys.stdin.buffer, sys.stdout.buffer\n"
	"log, texts = open(sys.argv[1], 'a'), {}\n"
	"def at(s, p):\n"
	"    return sum(len(l) + 1 for l in s.split('\\n')[:p['line']]) + p['character']\n"
	"while True:\n"
	"    n = 0\n"
	"    while True:\n"
	"        l = r.readline()\n"
	"        if not l: sys.exit()\n"
	"        if l.strip() == b'': break\n"
	"        if l.lower().startswith(b'content-length:'): n = int(l.split(b':')[1])\n"
	"    m = json.loads(r.read(n))\n"
	"    k, p = m.get('method', ''), m.get('params') or {}\n"
	"    if k == 'initialize': log.write('i - -\\n')\n"
	"    if k.startswith('textDocument/did') or k.endswith('/full'):\n"
	"        d = p['textDocument']; u = d['uri'].rsplit('/', 1)[1]\n"
	"        if 'text' in d: texts[u] = d['text']\n"
	"        for c in p.get('contentChanges', []):\n"
	"            s = texts[u]\n"
	"            texts[u] = s[:at(s, c['range']['start'])] + c['text'] + s[at(s, c['range']['end']):] if 'range' in c else c['text']\n"
	"        log.write('%s %s %s\\n' % (k[17], u, texts.get(u, '').split('\\n')[0]))\n"
	"        if 'version' in d:\n"
	"            b = json.dumps({'jsonrpc': '2.0', 'method': '$/lean/fileProgress', 'params': {'textDocument': {'uri': d['uri'], 'version': d['version']}, 'processing': []}}).encode()\n"
	"            w.write(b'Content-Length: %d\\r\\n\\r\\n' % len(b) + b); w.flush()\n"
	"    if k.startswith('$/lean/rpc/'):\n"
	"        u = (p.get('uri') or p['textDocument']['uri']).rsplit('/', 1)[1]\n"
	"        log.write('r %s %s\\n' % (u, texts.get(u, '').split('\\n')[0]))\n"
	"    log.flush()\n"
	"    if 'id' in m and k:\n"
	"        x = {'capabilities': {'semanticTokensProvider': {'legend': {'tokenTypes': ['keyword'], 'tokenModifiers': []}, 'full': True}}} if k == 'initialize' else {'data': []} if k.endswith('/full') else None\n"
	"        if k == 'textDocument/rename':\n"
	"            x = {'changes': {p['textDocument']['uri'].rsplit('/', 1)[0] + '/' + p['newName']: [{'range': {'start': {'line': 0, 'character': 0}, 'end': {'line': 0, 'character': 1}}, 'newText': 'z'}]}}\n"
	"        b = json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'result': x}).encode()\n"
	"        w.write(b'Content-Length: %d\\r\\n\\r\\n' % len(b) + b); w.flush()\n";

/* once the logs stop growing: the files the servers have open now
   ("f0 f3 f4"), and in last[i] the first line of file i as its server
   holds it; a second open of one open, or a message to one closed, is a
   failure */
enum { NL = 7, N = 13 };   /* files: NL Lean's, the others another server's */
static char last[N][64];
#define C " f7 f8 f9 f10 f11 f12"   /* the other server's, all open */
static const char *open_now(void)
{
	static char out[128];
	long was = -1;
	for (int quiet = 0, n = 0; quiet < 30 && n < 1000; n++, loop_once(10)) {   /* 10 s at most */
		long len = 0;
		for (int j = 0; j < 2; j++) {   /* a server yet to start is not quiet */
			FILE *f = fopen(logs[j], "r");
			if (f) fseek(f, 0, SEEK_END), len += ftell(f), fclose(f);
			else len = -2 - n;
		}
		quiet = len == was ? quiet + 1 : 0;
		was = len;
	}
	int on[N] = { 0 };
	char l[256], k, u[64], t[64];
	for (int j = 0; j < 2; j++) {
		FILE *f = fopen(logs[j], "r");
		while (f && fgets(l, sizeof l, f)) {
			*t = 0;
			CHECK(sscanf(l, "%c %63s %63s", &k, u, t) >= 2);
			if (k == 'i') {   /* a new server: none open */
				for (int i = j * NL; i < (j ? N : NL); i++) on[i] = 0;
				continue;
			}
			int i = atoi(u + 1);
			CHECK(i >= 0 && i < N);
			CHECK(on[i] == (k != 'p'));
			on[i] = k != 'l';
			snprintf(last[i], sizeof last[i], "%s", t);
		}
		CHECK(f && !fclose(f));
	}
	*out = 0;
	for (int i = 0; i < N; i++)
		if (on[i]) snprintf(out + strlen(out), sizeof out - strlen(out), "%sf%d", *out ? " " : "", i);
	return out;
}

/* file i: f0 to f6 Lean's, f7 to f12 another server's */
static const char *path(int i)
{
	static char p[96];
	snprintf(p, sizeof p, "%s/f%d.%s", dir, i, i < NL ? "lean" : "c");
	return p;
}

/* as main.c after a command */
static void after(void)
{
	lsp_flush(e.buf->lsp);
	lsp_goals(&e);
}

static int applied;
static int apply(const LspEdit *v, int n) { (void)v; applied = n; return 0; }
static void none(void *ctx, const char *err) { (void)ctx; CHECK(!err); }

static void show(int i)
{
	CHECK(!core_edit_file(&e, path(i), 1));
	after();
}

static Buf *buf(int i)
{
	for (Buf *b = e.bufs; b; b = b->next)
		if (b->path && strstr(b->path, path(i) + strlen(dir))) return b;
	CHECK(!"no buffer");
	return NULL;
}

int main(void)
{
	char p[96], cmd[160];
	CHECK(mkdtemp(dir));
	snprintf(p, sizeof p, "%s/lakefile.lean", dir);
	FILE *f = fopen(p, "w");
	CHECK(f && !fclose(f));
	for (int j = 0; j < 2; j++) snprintf(logs[j], sizeof logs[j], "%s/log%d", dir, j);
	static const char *lean[] = { "python3", "-c", fake, NULL, NULL }, *c[] = { "python3", "-c", fake, NULL, NULL };
	static const char *const roots[] = { "lakefile.lean", NULL };
	lean[3] = logs[0], c[3] = logs[1];
	static const LspServer table[] = { { "lean", "lean4", lean, roots, 1 }, { "c", "c", c, roots, 0 }, { 0 } };
	lsp_servers = table;
	for (int i = 0; i < N; i++) CHECK((f = fopen(path(i), "w")) && fprintf(f, "x%d\n", i) > 0 && !fclose(f));
	/* another server's files: all six stay open */
	CHECK(!core_open(&e, path(NL)));
	after();
	for (int i = NL + 1; i < N; i++) show(i);
	/* Lean's: the five shown last */
	for (int i = 0; i < NL; i++) show(i);
	CHECK(!strcmp(open_now(), "f2 f3 f4 f5 f6" C));
	/* a pin in a file then closed for the cap, owed an answer: not
	   asked while closed (the fake logs Lean's RPC as a message to it) */
	show(2);
	lsp_lean_key(&e, 'x');
	CHECK(!core_edit(&e, 0, 0, "z", 1));
	after();
	for (int i = 3; i < 7; i++) show(i);
	show(1);
	CHECK(!strcmp(open_now(), "f1 f3 f4 f5 f6" C));
	lsp_lean_key(&e, 'c');
	for (int i = 2; i < 7; i++) show(i);
	CHECK(!strcmp(open_now(), "f2 f3 f4 f5 f6" C));
	/* f0, typed into while closed, opens again with its text; f2 goes */
	CHECK(!core_edit_file(&e, path(0), 1));
	CHECK(!core_edit(&e, 0, 0, "y", 1));
	after();
	CHECK(!strcmp(open_now(), "f0 f3 f4 f5 f6" C) && !strcmp(last[0], "yx0"));
	/* a closed file changed and shown in a window that is not current: its
	   change reaches the server once (`:b f1 | s/^/y/ | b f6`, then `:sp f1
	   | wincmd p`, then CTRL-W p; the review of PR 269) */
	CHECK(!core_edit_file(&e, path(1), 1));
	CHECK(!core_edit(&e, 0, 0, "y", 1));
	show(6);
	CHECK(!core_split(&e, 0, 0) && !core_edit_file(&e, path(1), 1) && !core_win_goto(&e, 'p', 0));
	after();
	CHECK(!core_win_goto(&e, 'p', 0));
	after();
	CHECK(!strcmp(open_now(), "f0 f1 f4 f5 f6" C) && !strcmp(last[1], "yx1"));
	/* six files shown at once, in the windows of two tab pages: all six
	   open, none closed for the cap */
	Tab *first = e.tab;
	CHECK(!core_tabnew(&e, path(2)));
	for (int i = 3; i < 6; i++) CHECK(!core_split(&e, 0, 0) && !core_edit_file(&e, path(i), 1));
	after();
	core_tab_enter(&e, first);   /* f1 (current) and f6 */
	after();
	CHECK(!strcmp(open_now(), "f1 f2 f3 f4 f5 f6" C));
	/* a closed file saved, restarted, its buffer closed: nothing sent */
	CHECK(!core_write(&e, buf(0), 1));
	lsp_restart(buf(0)->lsp);
	CHECK(!core_buf_delete(&e, buf(0)->nr, 1));
	CHECK(!strcmp(open_now(), "f1 f2 f3 f4 f5 f6" C));
	/* Lean gone, then restarted: the shown files open again, not the
	   others (f1 is shown no more) */
	CHECK(!core_edit_file(&e, path(3), 1));
	after();
	CHECK(!strcmp(open_now(), "f2 f3 f4 f5 f6" C));
	/* a rename asked while f1 was closed to its server; f1 changed and
	   shown before the answer: not applied */
	lsp_apply = apply;
	CHECK(!lsp_rename(e.buf->lsp, 0, "f1.lean", none, NULL));
	CHECK(!core_edit_file(&e, path(1), 1) && !core_edit(&e, 0, 0, "w", 1));
	after();
	for (int i = 0; i < 500 && !applied; i++) loop_once(10);
	CHECK(applied == -1);
	show(3);
	CHECK(!strcmp(open_now(), "f2 f3 f4 f5 f6" C));
	snprintf(cmd, sizeof cmd, "pkill -f '^python3 -c.*%s'", logs[0]);   /* not this sh */
	CHECK(!system(cmd));
	for (int i = 0; i < 50; i++) loop_once(10);
	lsp_restart(e.buf->lsp);
	after();
	CHECK(!strcmp(open_now(), "f2 f3 f4 f5 f6" C));
	printf("test_lsp_park: 13 files of 2 servers: Lean's 5 shown last open, or every one shown; nothing sent to a closed one\n");
	core_free(&e);
	return 0;
}
