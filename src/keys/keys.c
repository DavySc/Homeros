/* keys_feed(): one typed key, then the keys it stuffed.  Neovim reads keys
   from its stuff buffers (readbuf1, then readbuf2: commands like x that
   stand for others, ".", an insert's count) before the typeahead holding
   executed registers (@a), and those before what the user types next
   (vgetorpeek()).  Typed keys alone sync undo and are recorded (gotchars(),
   may_sync_undo()); a beep drops the stuffed and executed keys
   (beep_flush()). */
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "debug.h"
#include "git.h"
#include "k.h"
#include "kitten.h"
#include "loop.h"
#include "snip.h"
#include "racket.h"
#include "sql.h"
#include "str.h"
#include "tools.h"
#include "uni.h"

Editor *E;
int key_stuffed, key_typed;

/* at: how many keys after head the next ones go in: one key's come before
   those still to be read (start_stuff()) */
typedef struct { int *k; long head, n, cap, at; } Queue;
static Queue rb1, rb2, tb;

static void q_room(Queue *q, long n)
{
	if (q->head + q->n + n <= q->cap) return;
	if (q->n) memmove(q->k, q->k + q->head, sizeof(int) * (size_t)q->n);
	q->head = 0;
	if (q->n + n > q->cap) {
		long c = (q->n + n) * 2 + 16;
		int *b = realloc(q->k, sizeof(int) * (size_t)c);
		if (!b) return;
		q->k = b;
		q->cap = c;
	}
}

static void q_add(Queue *q, const int *k, long n)
{
	if (n <= 0) return;
	q_room(q, n);
	if (q->head + q->n + n > q->cap) return;
	int *p = q->k + q->head + q->at;
	memmove(p + n, p, sizeof(int) * (size_t)(q->n - q->at));
	memcpy(p, k, sizeof(int) * (size_t)n);
	q->n += n;
	q->at += n;
}

void stuff(const int *k, long n) { q_add(&rb1, k, n); }
void stuff_redo(const int *k, long n) { q_add(&rb2, k, n); }
void stuff_key(int k) { q_add(&rb1, &k, 1); }

void stuff_str(const char *s, long n)
{
	for (long i = 0; i < n; i++) stuff_key((unsigned char)s[i]);
}

void stuff_num(long n)
{
	char b[24];
	int i = 0;
	do b[i++] = (char)('0' + n % 10); while (n /= 10);
	while (i) stuff_key(b[--i]);
}

/* ins_typebuf(): an executed register goes before the rest of the typeahead */
void typebuf_ins(const int *k, long n)
{
	if (n <= 0) return;
	if (tb.head < n) {
		q_room(&tb, n);
		if (tb.head + tb.n + n > tb.cap) return;
		memmove(tb.k + tb.head + n, tb.k + tb.head, sizeof(int) * (size_t)tb.n);
		tb.head += n;
	}
	tb.head -= n;
	tb.n += n;
	memcpy(tb.k + tb.head, k, sizeof(int) * (size_t)n);
}

int stuff_empty(void) { return !rb1.n && !rb2.n; }

/* flush_buffers(FLUSH_MINIMAL) */
static void flush(void) { rb1.n = rb2.n = tb.n = rb1.at = rb2.at = 0; }

void beep(void)
{
	flush();
	beeped = 1;
}

static int next(int *k)
{
	/* emsg() or got_int, as vgetorpeek() looks for: the rest of a macro is
	   not run; a Ctrl-C itself comes as the next typed key */
	if (core_error || loop_breakcheck()) flush();
	/* check_end_reg_executing(): a read with none of the register's keys
	   left in the typeahead ends its execution */
	if (!tb.n) E->ks.executing = 0;
	Queue *q = rb1.n ? &rb1 : rb2.n ? &rb2 : tb.n ? &tb : NULL;
	rb1.at = rb2.at = 0;
	if (!q) return 0;
	*k = q->k[q->head++];
	q->n--;
	key_stuffed = q != &tb || core_mc_replay;   /* a replay's keys are not mapped (feedkeys(…, "n")) */
	key_typed = 0;   /* an executed register's keys are not typed either */
	return 1;
}

/* ---- a paste (keys.h KEY_PASTE; Neovim's nvim_paste()) ---- */

Sbuf pasted;

/* 1 once k ends a paste whose text is all there; asking again changes
   nothing, so each way in (typed, stuffed, a prompt) may */
static int pasting(int k)
{
	static int ended;
	char c = (char)(k - KEY_PASTE);
	if (k == KEY_PASTE_START || (ended && k < KEY_PASTE_START)) free(pasted.s), pasted = (Sbuf){ 0 }, bput(&pasted, "", 0);
	if (k < KEY_PASTE_START) bput(&pasted, &c, 1);
	ended = k >= KEY_PASTE_END;
	return k >= KEY_PASTE_END && pasted.s && k - KEY_PASTE_END == pasted.n;
}

void paste_each(void (*add)(int))
{
	add(KEY_PASTE_START);
	for (long i = 0; i < pasted.n; i++) add(KEY_PASTE + (unsigned char)pasted.s[i]);
	add(KEY_PASTE_END + (int)pasted.n);
}

size_t keys_pasted(char *b, size_t n, size_t max)
{
	size_t l = strcspn(pasted.s, "\n");
	if (l > max - n) for (l = max - n; l && ((unsigned char)pasted.s[l] & 0xC0) == 0x80; l--) {}
	memcpy(b + n, pasted.s, l);
	return n + l;
}

static void cmdline_key(int k);
static void key(int k, int pending);

/* k, then the keys it stuffed; around each key, typed or stuffed (a
   repeat, a macro): Lean's abbreviations (snip.h), which may change the
   text between keys */
static void run(int k, int pending)
{
	core_error = 0;   /* one at another cursor does not end this one's macro */
	do snip_before(E, k), buf_changed(), key(k, pending || rb1.n || rb2.n || tb.n), snip_after(E);
	while (next(&k));
}

/* a cascade's replay (mc.c), as feedkeys(…, "nix") runs keys: in the
   typeahead, after what its commands stuff (a beep drops the rest), or typed, each on its own (a beep drops only what
   a register stuffed); then Esc while Insert or Visual mode or a command
   is left open */
void keys_run(const int *k, long n, int typed)
{
	if (typed) for (long i = 0; i < n; i++) run(k[i], 0);
	else if (n) typebuf_ins(k + 1, n - 1), run(*k, 0);
	while (E->mode == MODE_INSERT || E->mode == MODE_CMDLINE || VIsual_active || normal_pending()) run(KEY_ESC, 0);
}

static void key(int k, int pending)
{
	if (k >= KEY_PASTE && !pasting(k)) return;
	if (sub_asking) { sub_key(k); return; }
	switch (E->mode) {
	case MODE_INSERT: insert_key(k, pending); break;
	case MODE_CMDLINE: cmdline_key(k); break;
	default: normal_key(k); return;
	}
	/* normal_check() after edit() or the command line returns */
	if (E->mode == MODE_NORMAL && stuff_empty()) curs_columns();
}

/* ---- Davy's maps (FEATURES.md 4): nnoremap <Space>ff .. and - ---- */

/* only those whose targets exist; the SPC g and SPC h ones are git.h's.
   Each has the description which-key shows (my-nvim-keymaps.tsv's where
   it has one); one starting with + names a group, which-key's row for
   a prefix of the maps after it, and is never run.  In which-key's order
   (alphanum: by key, a lower-case letter before its capital) */
static const struct { const char *lhs, *desc; } maps[] = {
	{ " ,", "Buffers" },
	/* Emacs's C-x 5 frame keys, as SPC 5 (C-x is Vim's decrement) */
	{ " 5", "+frame" }, { " 50", "Delete frame" }, { " 51", "Delete other frames" }, { " 52", "New frame" },
	{ " 5f", "Find file in new frame" }, { " 5m", "Move window to frame" }, { " 5n", "Frame letter" }, { " 5o", "Other frame" },
	{ " c", "+compile" }, { " ca", "Code action" }, { " cc", "Compile" }, { " cC", "Recompile" },
	{ " D", "Dashboard" },
	{ " e", "File manager" },   /* Davy, 2026-12-01: "spc e like dired" */
	{ " f", "+find" }, { " ff", "Find Files" }, { " fg", "Grep" }, { " fr", "Registers" },
	{ " g", "+git" }, { " gb", "Git branches" }, { " gB", "Open in the browser" }, { " gd", "Git diff (hunks)" },
	{ " gg", "Stage and commit" },   /* my-nvim's "Neogit (magit)", named by what it does (Davy, 2026-12-20) */
	{ " gi", "GitHub/Azure inbox" }, { " gl", "Git log" }, { " gL", "Git log (file)" }, { " gs", "Git status" },
	{ " h", "+hunks" }, { " hp", "Preview hunk" }, { " hr", "Reset hunk" }, { " hs", "Stage hunk" },
	{ " hS", "Stage buffer" }, { " hu", "Undo stage hunk" },
	{ " i", "+insert" }, { " is", "Snippet" },
	{ " l", "SQL estimated plan" }, { " L", "SQL actual plan (toggle)" },   /* SSMS's Ctrl+L, Ctrl+M (sql.h; Davy, 2026-12-06) */
	{ " m", "+C/C++" }, { " ma", "C++: alternate source/header" }, { " mb", "C++: select build type" }, { " md", "C++: debug" },
	{ " mg", "C++: configure" }, { " mm", "C++: build" }, { " mr", "C++: run" }, { " mt", "C++: select target" }, { " mT", "C++: run tests" },
	{ " m", "+Zig" }, { " mm", "Zig: build" }, { " mn", "Zig: test under cursor" }, { " mr", "Zig: run" }, { " mt", "Zig: test" },
	{ " m", "+.NET" }, { " mb", ".NET: select configuration" }, { " mg", ".NET: restore" }, { " mm", ".NET: build" },
	{ " mr", ".NET: run" }, { " mt", ".NET: select startup project" }, { " mn", ".NET: test under cursor" }, { " mT", ".NET: run tests" },
	{ " m", "+Odin" }, { " mm", "Odin: build" }, { " mr", "Odin: run" }, { " mt", "Odin: test" },
	{ " m", "+Lean" }, { " mc", "Lean: get prebuilt Mathlib (cache get)" }, { " mm", "Lean: lake build (quickfix)" },
	{ " mr", "Lean: run this file's main" },   /* Davy's my-nvim keymaps */
	{ " m", "+Go" }, { " ma", "Go: file/its test" }, { " mm", "Go: build module" }, { " mn", "Go: test under cursor" }, { " mr", "Go: run" },
	{ " mt", "Go: test package" }, { " mT", "Go: test module" },
	/* F5 runs SQL, as in SSMS, so SPC m r is free for the rows (Davy's pick, 2026-12-27) */
	{ " m", "+SQL" }, { " mr", "SQL: rows after each step" }, { " mw", "SQL: why is a row missing" }, { " mp", "SQL: preview UPDATE/DELETE" },
	{ " M", "Multicursor: every match of word" },   /* my-nvim multicursor.lua's zq* */
	{ " p", "+project" }, { " pp", "Switch project" }, { " pv", "File manager" },
	{ " r", "SQL results" },   /* the split below the query (sql.h; Davy, 2026-11-23) */
	{ " s", "+search" }, { " ss", "LSP Workspace Symbols" },   /* the C/C++ queue Davy approved, 2026-12-06 */
	{ " u", "+toggle" }, { " uk", "Toggle kitten on save" }, { " up", "Toggle pretty entities" },
	{ " x", "+diagnostics" }, { " xx", "Diagnostics (Trouble)" },
	{ "-", "Open parent directory (oil)" },
	/* lean.nvim's <LocalLeader> maps (\), buffer-local to .lean */
	{ "\\\\", "Show abbreviations for symbol under cursor" }, { "\\i", "Toggle the infoview" },
	{ "\\r", "Restart Lean in this file" }, { "\\x", "Place an infoview pin" }, { "\\c", "Clear all current infoview pins" },
	{ "\\p", "Pause the current infoview" }, { "\\\t", "Jump to the current infoview" }, { "\\S", "Lean: a sorry per open goal" },
	{ "gd", "vim.lsp.buf.definition()" },   /* Davy's (2026-11-27) */
	{ "gO", "vim.lsp.buf.document_symbol()" }, { "gra", "vim.lsp.buf.code_action()" }, { "gri", "vim.lsp.buf.implementation()" },
	{ "grc", "vim.lsp.buf.incoming_calls()" }, { "grC", "vim.lsp.buf.outgoing_calls()" },   /* Davy's (2026-12-06) */
	{ "grn", "vim.lsp.buf.rename()" }, { "grr", "vim.lsp.buf.references()" }, { "grt", "vim.lsp.buf.type_definition()" },
	{ "cit", "org next todo state" }, { "ciT", "org prev todo state" },  /* nvim-orgmode's, buffer-local to .org */
	/* window mode's (CTRL-W SPC), with which-key's own descriptions where
	   it has them; normal.c runs the keys */
	{ "\x17", "+window" },
	{ "\x17" "h", "Go to the left window" }, { "\x17" "j", "Go to the down window" }, { "\x17" "k", "Go to the up window" },
	{ "\x17" "l", "Go to the right window" }, { "\x17" "H", "Move window far left" }, { "\x17" "J", "Move window to the bottom" },
	{ "\x17" "K", "Move window to the top" }, { "\x17" "L", "Move window far right" }, { "\x17" "s", "Split window" },
	{ "\x17" "v", "Split window vertically" }, { "\x17" "c", "Close window" }, { "\x17" "o", "Close all other windows" },
	{ "\x17" "x", "Swap current with next" }, { "\x17" "m", "Zoom (toggle)" }, { "\x17" "w", "Switch windows" },
	{ "\x17" "<", "Decrease width" }, { "\x17" ">", "Increase width" }, { "\x17" "+", "Increase height" },
	{ "\x17" "-", "Decrease height" }, { "\x17" "=", "Equally high and wide" }, { "\x17" "_", "Max out the height" },
	{ "\x17" "|", "Max out the width" },
	{ "\x0e", "Multicursor: add at word, go to next match" },   /* my-nvim multicursor.lua's <C-n> */
};
enum { NMAPS = sizeof maps / sizeof *maps };
static int lead[3], nlead;   /* the keys typed of a map not yet complete */
static int frame;            /* SPC 5 m or n typed: the next key is a frame's letter */
static int hint;             /* which-key's panel is shown */
static int wtop, wh, wmax;   /* its first line shown, its height, the last first line */

/* maps[i] is a map of this buffer and mode: SPC m's those of its language
   (C or C++, Zig, .NET, Odin, Go, SQL, Lean: the first letter of the description after a +); in
   Visual mode only SPC i s, a snippet around the area (package 19's,
   agreed), gra and SPC c a, and their groups */
static int usable(int i)
{
	const char *m = maps[i].lhs, *d = maps[i].desc;
	return (*m != 23 || win_mode) && (*m != 'c' || is_ft(".org")) && (*m != '\\' || is_ft(".lean")) && (strncmp(m, " m", 2) || d[*d == '+'] == (is_ft(".lean") ? 'L' : "\0S\0ZC.O\0G"[fmt_kind()]))
	    && (!E->ks.visual || !strncmp(m, " is", strlen(m)) || !strncmp(m, " ca", strlen(m)) || !strcmp(m, "gra"));
}

/* Neovim 0.12's LSP maps, C-] (its tagfunc: the first definition, as a
   tag jump takes the first match; none or no server: the tag not found),
   gd (Davy's: vim.lsp.buf.definition()) and SPC m a (clangd's switch between source and header): what the
   server says about the cursor goes to tools_locs, a list for references
   and symbols, always one for calls (grc, grC: the quickfix list even
   empty); an error answer is none (vim.lsp.buf's get_locations()
   reads only results), but for symbols and calls (the default handler's); K's
   hover to the float, while the cursor is where K was typed
   (ctx_is_valid(); lsp_locs drops a hover the next K cancelled) */
static const char *const what[] = { "locations", "references", "document symbols", "calls", "locations", "hover", "signature help" };
static void unsupported(const char *method);
static char tagname[256];
static struct { Buf *b; size_t line, col; int k, turn; } asked;   /* turn: C-s pressed again, for the next overload */

static void found(void *ctx, const LspLoc *v, int n)
{
	int k = (int)((const char *const *)ctx - what);
	if (k >= 5 && (E->buf != asked.b || E->win->line != asked.line || E->win->col != asked.col)) return;
	if (k >= 5 && n > 0) {
		v += asked.turn % n;   /* C-s again: the next signature */
		/* the active parameter in LspSignatureActiveParameter */
		size_t len = strlen(v->text);
		unsigned char *f = v->a < v->z && v->z <= len ? calloc(len, 1) : NULL;
		if (f) memset(f + v->a, FACE_LSP_SIG_ACTIVE, v->z - v->a);
		core_float(E, v->text, len, (int)v->line, f);
		free(f);
	} else if (k >= 5) core_msg(E, n < 0 ? k == 5 ? "No information available" : "No signature help available" : "Empty hover response");
	else if (k == 4 && n <= 0) core_msg(E, "E426: Tag not found: %s", tagname);
	else if ((k == 2 || k == 3) && v && n < 0) core_msg(E, "%s", v->text);
	else if (n < 0 || (n == 0 && k != 3)) core_msg(E, "No %s found", what[k]);
	else if (k < 4) tools_locs(E, v, n, k > 0);
	else if (stat(v->path, &(struct stat){ 0 })) core_msg(E, "E429: File \"%s\" does not exist", v->path);
	else {
		/* jumpto_tag(): the place's pattern /\%l\%c/ not in the file as
		   opened (past a line's end once its CRs are gone), its guesses
		   from the top, else the line it was on */
		Buf *b = E->buf;
		size_t l = E->win->line, c = E->win->col;
		tools_locs(E, v, 1, 0);
		if (v->line < (size_t)nlines() && (long)v->col <= ml_len((long)v->line)) { core_changed = 1; return; }
		static const char *const guess[] = { "^%s\\s*(", "^[#a-zA-Z_].*\\<%s\\s*(" };
		Pos s, z;
		long g = -1;
		for (int i = 0; i < 2 && g < 0; i++) {
			char p[sizeof tagname + 32];
			snprintf(p, sizeof p, guess[i], tagname);
			if (!re_compile(p, 1, &(const char *){ NULL })) for (g = 0; g < nlines() && re_exec(g, 0, &s, &z, NULL, NULL) <= 0; g++) ;
			if (g == nlines()) g = -1;
		}
		search_recompile();
		if (g >= 0) core_goto(E, (size_t)s.lnum, (size_t)s.col), core_msg(E, "E435: Couldn't find tag, just guessing!");
		else {
			if (E->buf == b) core_goto(E, l, c);
			else core_goto(E, 0, 0), beginline(BL_WHITE | BL_FIX);   /* as :edit leaves it */
			core_msg(E, "E434: Can't find tag pattern");
		}
	}
	core_changed = 1;
}

void lsp_go(const char *method, const char *tag)
{
	if (!strcmp(method, "textDocument/definition") && sql_def(E)) return;   /* SSMS's Modify (sql.h) */
	int k = tag ? 4 : !strcmp(method, "textDocument/references") ? 1 : !strcmp(method, "textDocument/documentSymbol") ? 2
	      : !strncmp(method, "callHierarchy/", 14) ? 3 : !strcmp(method, "textDocument/hover") ? 5 : !strcmp(method, "textDocument/signatureHelp") ? 6 : 0;
	if (k >= 5) {
		int again = k == 6 && asked.k == 6 && E->pop && asked.b == E->buf && asked.line == E->win->line && asked.col == E->win->col;
		asked.b = E->buf, asked.line = E->win->line, asked.col = E->win->col, asked.k = k, asked.turn = again ? asked.turn + 1 : 0;
	}
	if (tag) snprintf(tagname, sizeof tagname, "%s", tag);
	if (lsp_locs(E->buf->lsp, method, core_line_start(E, E->win->line) + E->win->col, tag != NULL, found, (void *)(what + k))) {
		if (tag) found((void *)(what + 4), NULL, 0);
		else unsupported(method);
	}
}

/* SPC x x (Davy's Trouble diagnostics): every open file's diagnostics as
   the quickfix list, as vim.diagnostic.setqflist() makes it (toqflist():
   by buffer, then place, as lsp.h keeps them), each message after its
   type's word as a compiler writes it ("error: "), its lines joined
   (qf_fmt_text()) and its leading blanks left out (skipwhite()) */
static void diag_list(Editor *e)
{
	static const char *const type[] = { "error", "warning", "info", "note" };
	LspLoc *v = NULL;
	Str t = { 0 };
	int n = 0;
	for (Buf *b = e->bufs; b; b = b->next) {
		int nd;
		const LspDiag *d = lsp_diags(b->lsp, &nd);
		if (!nd) continue;
		LspLoc *w = realloc(v, (size_t)(n + nd) * sizeof *v);
		if (!w) break;
		v = w;
		for (int i = 0; i < nd; i++, n++) {
			size_t l = text_line_of(b->text, d[i].a);
			v[n] = (LspLoc){ .path = b->full, .line = l, .col = d[i].a - text_line_start(b->text, l), .a = t.n };
			str_addf(&t, "%s: ", type[d[i].sev - 1]);
			for (const char *m = d[i].msg + strspn(d[i].msg, " \t"); *m; m++)
				if (*m != '\n') str_add(&t, m, 1);
				else for (str_add(&t, " ", 1); m[1] == ' ' || m[1] == '\t' || m[1] == '\n'; m++) {}
			str_add(&t, "", 1);
		}
	}
	for (int i = 0; i < n && t.s; i++) v[i].text = t.s + v[i].a, v[i].a = 0;
	if (t.s) tools_locs(e, v, n, 1);   /* botright cwindow: none for none */
	free(v);
	str_free(&t);
}

/* vim.lsp.util.apply_workspace_edit() (lsp.h's lsp_apply): a file's edits
   go in last first, so the places the server named hold, as one undo step
   per file; a file that is not current is opened in the current window,
   which then goes back to its buffer, the cursor kept on its text (it moves
   with an edit before it; inside one it goes to the edit's start).  Neovim
   loads such a file into a hidden buffer: here the window's alternate file
   changes too (hypothesis: no worse for Davy). */
/* an edit's start and end (swapped if reversed) and place in the list;
   apply_text_edits() applies them last first, each where the text then is */
typedef struct { size_t l, c, el, ec; int i; } Span;
static int later(const void *x, const void *y)
{
	const Span *a = x, *b = y;
	return a->l != b->l ? (a->l < b->l) - (a->l > b->l) : a->c != b->c ? (a->c < b->c) - (a->c > b->c) : b->i - a->i;
}

/* The name clangd gives what it extracts (a function's with its "(", which no
   type in the same text has), while an Extract action of its is being done:
   typed anew in place (snip_name).  NULL: none.  The next key ends it, and
   the places below (keys_feed()) */
static const char *extracted;
/* where the last one's name is, in each buffer the later in the text first
   (clangd's: the use, the definition, a method's declaration), while the
   command line asks it */
static struct { int nr; size_t at; } named[4];
static int nnamed;

/* Edit v[k] of an extraction as it goes in.  Without a .clang-format
   clangd puts a new variable on the line that uses it, and a new function's
   lines as they were, its first one without indent: here the variable gets
   a line of its own, and the function starts at its place, its lines as
   deep as the next function's body (moved only when no string can hold a line
   break) */
static char *laid(const LspEdit *v, int n, int k)
{
	static const char blanks[] = " \t";
	const char *t = v[k].text, *e = t + strlen(t), *b = strchr(t, '\n'), *l = ml_get((long)v[k].l), *y;
	size_t w = strspn(l, blanks), deep = w, from = 0;
	Str o = { 0 }, ind = { 0 };
	int var = e - t > 2 && !strcmp(e - 2, "; ");
	if (v[k].c > w || !strstr(t, extracted) || !(var || (b && (!b[1] || !strchr(blanks, b[1]))))) return strdup(t);
	str_add(&ind, l, w);   /* the place's */
	if (var) str_add(&o, t, (size_t)(e - t) - 1), str_addz(&o, "\n");
	else if (!b[1]) str_addz(&o, t);   /* the declaration in the header */
	else {
		for (int i = 0; i < n; i++) if (i != k && !strcmp(v[i].path, v[k].path) && strstr(v[i].text, extracted)) from = strspn(ml_get((long)v[i].l), blanks);
		for (long j = (long)v[k].l, in = 0; j < nlines() && deep <= w; j++) {   /* in: past a { left open */
			l = ml_get(j);
			if (in) deep = strspn(l, blanks);
			else in = (y = strrchr(l, '{')) && !strchr(y, '}');
		}
		size_t cut = from > deep && !strstr(t, "R\"") && !strstr(t, "\\\n") ? from - deep : 0;
		str_add(&o, t, (size_t)(b - t) + 1);
		str_add(&o, l, deep);
		for (const char *q = b + 1, *z; (z = strchr(q, '\n')); q = z + 1) {   /* q: a line, its break at z */
			size_t s = q == b + 1 ? 0 : strspn(q, blanks);
			if (z + 1 == e) str_add(&o, ind.s, w);   /* its } */
			if (s > cut) s = cut;
			str_add(&o, q + s, (size_t)(z - q) + 1 - s);
		}
	}
	str_add(&o, ind.s, w);
	str_free(&ind);
	return o.s;
}

static int apply_edits(const LspEdit *v, int n)
{
	if (n < 0) {
		core_msg(E, "Nothing changed: %s was edited meanwhile, ask again", strrchr(v->text, '/') + 1);
		core_changed = 1;
		return -1;
	}
	Buf *home = B;
	size_t l = W->line, c = W->col;
	int r = 0, away = 0;
	for (int i = 0; i < n && !r; i++)   /* every file opened before the first edit */
		if (!i || strcmp(v[i].path, v[i - 1].path)) {
			r = core_buf_path(E, v[i].path) != B && (away = 1, core_edit_file(E, v[i].path, 0));
			if (!r && B->nomodifiable) core_msg(E, "E21: Cannot make changes, 'modifiable' is off"), r = -1;
		}
	Span *s = r ? NULL : malloc((size_t)n * sizeof *s + 1);   /* with every file's place: no half a rename when it fails */
	r |= !s;
	nnamed = 0;
	for (int i = 0, j; i < n && !r; i = j) {
		for (j = i; j < n && !strcmp(v[j].path, v[i].path); j++) ;
		if (core_buf_path(E, v[i].path) != B && (r = core_edit_file(E, v[i].path, 0))) break;
		for (int k = i; k < j; k++) {
			const LspEdit *x = &v[k];
			int rev = x->el < x->l || (x->el == x->l && x->ec < x->c);
			s[k - i] = rev ? (Span){ x->el, x->ec, x->l, x->c, k } : (Span){ x->l, x->c, x->el, x->ec, k };
		}
		qsort(s, (size_t)(j - i), sizeof *s, later);
		int eol = 0;
		for (int k = 0; k < j - i && !r; k++) {
			const Span *p = &s[k];
			char *own = extracted ? laid(v, n, p->i) : NULL;
			const char *t = own ? own : v[p->i].text, *nm = extracted ? strstr(t, extracted) : NULL;
			size_t a = lsp_byte(B->text, p->l, p->c), z = lsp_byte(B->text, p->el, p->ec), m = strlen(t), at = B == home ? core_line_start(E, l) + c : 0;
			/* apply_text_edits(): an end past the last line is the last
			   line's end, an edit starting there adds lines, and the last
			   line left empty goes; a newline put past a line's end stands
			   for the line's own (clangd on Windows counts its CR), the
			   column compared as bytes */
			int add = p->l >= core_lines(E);
			if (p->el >= core_lines(E)) eol = 1, z = text_len(B->text) - 1, a = add ? z : a;
			else if (m && t[m - 1] == '\n' && p->ec > z - core_line_start(E, p->el)) m--;
			r = core_edit(E, a, z - a, t, m) || (add && core_edit(E, a, 0, "\n", 1));
			for (int i = 0; i < nnamed; i++) if (named[i].nr == B->nr) named[i].at += m - (z - a);
			if (nm && nnamed < 4) named[nnamed].nr = B->nr, named[nnamed++].at = a + (size_t)(nm - t);
			if (B != home) { free(own); continue; }
			/* nvim_buf_set_text()'s fix_cursor_cols(): past the text
			   replaced the cursor moves with it; inside, it keeps its line
			   and column while the new text reaches them, else goes to the
			   new text's end, onto its last byte if its last line has one;
			   then check_cursor_col() keeps it on its line */
			if (at > a || at >= z) {
				size_t to = at >= z ? at - (z - a) + m : a + m, el = text_line_of(B->text, to), ec = to - text_line_start(B->text, el);
				if (at >= z) l = el, c = ec;
				else if (l > el || (l == el && c > ec)) l = el, c = ec - (m && t[m - 1] != '\n');
			}
			core_goto(E, l, c);
			l = W->line, c = W->col;
			free(own);
		}
		if (!r && eol && core_lines(E) > 1 && !core_line_len(E, core_lines(E) - 1)) r = core_delete_lines(E, core_lines(E) - 1, core_lines(E));
	}
	free(s);
	/* Neovim loads another file hidden (bufload()), saying nothing: not
	   its "file" NL, NB message (PR 205's review) */
	if (B != home) r |= core_buf_enter(E, home);
	if (away && !r) core_msg(E, "");
	size_t at[4];
	int k = 0;
	for (int i = 0; i < nnamed; i++) if (named[i].nr == B->nr) at[k++] = named[i].at;
	if (r || !k) core_goto(E, l, c);
	else {
		l = text_line_of(B->text, at[0]);
		core_goto(E, l, at[0] - core_line_start(E, l));
		if (k < nnamed) cmdline(':', "Rename ");   /* a header's place too: rename_new() */
		else snip_name(E, at, k, strcspn(extracted, "("));
	}
	core_changed = 1;
	return r;
}
int (*lsp_apply)(const LspEdit *v, int n) = apply_edits;

static void unsupported(const char *method)
{
	core_msg(E, "vim.lsp: method \"%s\" is not supported by any server activated for this buffer", method);
}

/* grn: vim.lsp.buf.rename() asks the new name with input(), the word under
   the cursor its default; here the command line holds ":Rename word",
   as SPC cc holds ":make ..." (a prompt of its own is the core's to add) */
static void rename_ask(void)
{
	long z, col;
	int i;
	if (!B->lsp) { unsupported("textDocument/rename"); return; }
	char c[sizeof E->cmd];
	col = find_ident(1, &z, &i);
	snprintf(c, sizeof c, "Rename %.*s", col < 0 ? 0 : (int)(z - col), col < 0 ? "" : ml_get((long)W->line) + col);
	cmdline(':', c);
}

static void renamed(void *ctx, const char *err)
{
	(void)ctx;
	core_msg(E, "%s", *err ? err : "Language server couldn't provide rename result");
	core_changed = 1;
}

/* :Rename on the command line an extraction opened, its declaration in a
   header: clangd knows the function only once that is saved, so its places
   are changed here.  0: another :Rename, or no name (clangd says so) */
static int rename_new(const char *name)
{
	size_t w = strlen("extracted"), l = W->line, c = W->col;
	Buf *home = B;
	if (!nnamed || name[strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")]) return 0;
	for (int i = 0, r = 0; i < nnamed && !r; i++) r = core_buf_enter(E, core_buf_find(E, named[i].nr)) || core_edit(E, named[i].at, w, name, strlen(name));
	core_buf_enter(E, home), core_goto(E, l, c);
	return 1;
}

/* :Rename {name}: an empty name does nothing, as an empty input() */
static void rename_to(const char *name)
{
	if (*name && !rename_new(name) && lsp_rename(B->lsp, core_line_start(E, W->line) + W->col, name, renamed, NULL)) unsupported("textDocument/rename");
}

/* gra and SPC ca: vim.lsp.buf.code_action() at the cursor or for the
   Visual area (block-wise: at the cursor, as there), its actions
   picked in a list ("Code actions", snacks' ui_select) */
static Str kinds;   /* each action's: v extracts a variable, f a function, - neither */
static void chosen(Editor *e, int i)
{
	E = e;
	extracted = kinds.s[i] == 'v' ? "placeholder" : kinds.s[i] == 'f' ? "extracted(" : NULL;
	const char *m = lsp_action(i, renamed, NULL);
	if (m) core_msg(E, "%s", m);
	core_changed = 1;
}

static void offered(void *ctx, const char *const *t, int n)
{
	(void)ctx;
	kinds.n = 0;
	for (int i = 0; i < n; i++) str_add(&kinds, strncmp(t[i], "Extract ", 8) ? "-" : strstr(t[i], "variable") ? "v" : "f", 1);
	if (!n) core_msg(E, "No code actions available");
	else tools_select(E, "Code actions", t, n, chosen);
	core_changed = 1;
}

static void code_action(void)
{
	size_t at = core_line_start(E, W->line) + W->col, a = at, z = at;
	if (E->ks.visual == 'v' || E->ks.visual == 'V') core_visual(E, &a, &z), z -= E->ks.visual == 'V';
	if (E->ks.visual) keys_feed(E, KEY_ESC, 0);
	if (lsp_actions(B->lsp, at, a, z, offered, NULL)) unsupported("textDocument/codeAction");
}

/* how many of the typed keys m starts with */
static int typed(const char *m)
{
	int j = 0;
	while (j < nlead && m[j] && m[j] == lead[j]) j++;   /* a typed NUL is not the end */
	return j;
}

/* maps[i] is one key more than the keys typed: a row of the panel.  SPC
   l, L and r are SQL's: they still run elsewhere (SPC r shows a REPL's
   interactions too), but are shown in a SQL buffer only, so a C file's
   panel lists what applies to it */
static int child(int i)
{
	const char *m = maps[i].lhs;
	return usable(i) && typed(m) == nlead && m[nlead] && !m[nlead + 1]
	    && (m[0] != ' ' || m[2] || !strchr("lLr", m[1]) || is_ft(".sql"));
}

/* which-key.nvim's delay (200 ms, its default and Davy's): typed fast, a
   map never shows the panel; once shown, it follows each key at once */
static void hint_show(void *ctx) { (void)ctx; hint = 1; core_changed = 1; }
static void hint_end(void) { hint = 0; loop_timer(hint_show, NULL, -1); }

/* which-key.nvim's sort (config.lua's sort, then view.lua's natural and
   case): maps before groups, letters and digits before the rest, then the
   key ignoring case, lower case first */
static int rank(int i)
{
	unsigned char k = (unsigned char)maps[i].lhs[nlead];
	return (*maps[i].desc == '+') * 1024 + !isalnum(k) * 512 + tolower(k) * 2 + (isupper(k) != 0);
}

/* which-key.nvim's classic panel, with its defaults (view.lua's show()):
   the full width at the bottom, above the command line; a blank row, the
   maps and groups under the typed keys in columns filled one after the
   other (at least 2 rows; each column at least 20 cells wide, 3 apart,
   after 2 of padding: "key ➜ description", a group's in WhichKeyGroup), a
   blank row, then the trail of keys typed (a group by its name) and the
   help, centred.  Only after Space, so a c pausing in an Org buffer is
   Vim's c with nothing over it.  No allocation. */
static void panel(Grid *g)
{
	int n = 0, w = 20;
	for (int i = 0; i < NMAPS; i++)
		if (child(i)) {
			int iw = 4 + grid_width(maps[i].desc, strlen(maps[i].desc));
			if (iw > w) w = iw;
			n++;
		}
	int cols = g->cols / (w + 3) > 1 ? g->cols / (w + 3) : 1, h = (n + cols - 1) / cols;
	if (h < 2) h = 2;
	int H = h + 3 < g->rows - 1 ? h + 3 : g->rows - 1, top = g->rows - 1 - H, last = g->rows - 2;
	/* which-key's no_overlap (view.lua's check_overlap()): over the
	   cursor's row or the one above it, the panel starts 2 rows below the
	   cursor, at least 4 high, and Neovim moves the float up to fit
	   (nvim_open_win's fixed off) */
	if (g->crow >= top - 1 && g->crow <= last) {
		top = g->crow + 2 < g->rows - 4 ? g->crow + 2 : g->rows - 4;
		last = g->rows - 1;
		H = g->rows - top;
	}
	if (top < 0 || H < 4) return;   /* a screen under 4 rows: no room */
	/* the panel shows H of its h + 3 lines (a blank, the h rows, a blank,
	   and the empty line the footer covers) from line wtop, which <c-d>
	   and <c-u> move (Win:scroll()) */
	wh = H, wmax = h + 3 - H;
	if (wtop > wmax) wtop = wmax;   /* the screen changed since the key */
	w = g->cols / cols;
	grid_blank(g, top, 0, H, g->cols);
	for (int k = 0, prev = -1; k < n; k++) {
		int b = -1;
		for (int i = 0; i < NMAPS; i++)
			if (child(i) && rank(i) > prev && (b < 0 || rank(i) < rank(b))) b = i;
		prev = rank(b);
		int c = 2 + 3 + k / h * w, r = top + 1 + k % h - wtop;
		if (r < top || r >= last) continue;
		const char *d = maps[b].desc;
		char key[2] = { maps[b].lhs[nlead], 0 };
		c = grid_str(g, r, c, key, FACE_NORMAL_FLOAT);
		c = grid_str(g, r, c, " \xe2\x9e\x9c ", FACE_WK_SEPARATOR);
		grid_str(g, r, c, d, *d == '+' ? FACE_WK_GROUP : FACE_WK_DESC);
	}
	int c = 1;
	for (int i = 0; i < nlead; i++) {
		char key[2] = { (char)lead[i], 0 };
		const char *s = lead[i] == ' ' ? "SPC" : key;
		for (int j = 0; j < NMAPS; j++)
			if (usable(j) && typed(maps[j].lhs) > i && !maps[j].lhs[i + 1]) s = maps[j].desc;
		c = grid_str(g, last, c, i ? " \xc2\xbb " : "", FACE_WK_SEPARATOR);
		c = grid_str(g, last, c, s, FACE_WK_GROUP);
	}
	int cut = H < h + 3, hw = cut ? 41 : 22;   /* the help's width */
	c = (g->cols - hw) / 2 > c ? (g->cols - hw) / 2 : c;
	c = grid_str(g, last, c, "<esc>", FACE_NORMAL_FLOAT);
	c = grid_str(g, last, c, " close  ", FACE_WK_SEPARATOR);
	c = grid_str(g, last, c, "<bs>", FACE_NORMAL_FLOAT);
	c = grid_str(g, last, c, " back", FACE_WK_SEPARATOR);
	if (cut) {
		c = grid_str(g, last, c, "  <c-d>/<c-u>", FACE_NORMAL_FLOAT);
		grid_str(g, last, c, " scroll", FACE_WK_SEPARATOR);
	}
	for (int i = top * g->cols; i < (last + 1) * g->cols; i++) g->c[i].bg = FACE_NORMAL_FLOAT;
}

void keys_draw(Editor *e, Grid *g)
{
	E = e;
	if (win_mode) {
		lead[0] = 23, nlead = 1;
		panel(g);
		nlead = 0;
	} else if (hint) panel(g);
}

/* snacks' :Dashboard, also SPC D: the start screen on a new empty buffer
   (:enew) (package 5's, agreed) */
static void dashboard(Editor *e) { if (!core_edit_file(e, "", 0)) tools_dash(e, 0); }

/* a frame's letter: one SPC 5 has no key of its own for */
static int letter(int k) { return k >= 'a' && k <= 'z' && !strchr("fmno", k); }

/* the number of the frame with letter k, 0 if none has it */
static int frame_nr(const Editor *e, int k)
{
	int n = 1;
	if (letter(k))
		for (const Tab *t = e->tabs; t; t = t->next, n++) if (t->key == k) return n;
	return 0;
}

/* SPC 5 n {letter}: one no other frame has */
static int frame_key(Editor *e, int k)
{
	if (!letter(k) || (frame_nr(e, k) && e->tab->key != k)) return -1;
	e->tab->key = (char)k;
	return 0;
}

/* a map, a frame jump or a beep ends the leader keys and the count before them */
static void lead_end(Editor *e)
{
	nlead = e->ks.pending = 0;
	hint_end();
	normal_mappable(1);
}

/* A map completed runs; one that may still be
   completed waits (a lone SPC as with which-key, without 'timeoutlen');
   otherwise the first key runs unmapped and the rest are checked again
   (Neovim's vgetorpeek() when no map matches) */
static int map(Editor *e, int k)
{
	if (frame) {
		int f = frame;
		frame = e->ks.pending = 0;
		int n = frame_nr(e, k);
		if (f == 'm' ? !n || core_win_to_tab(e, n) : frame_key(e, k)) beep();
		return 1;
	}
	if (!nlead && (e->mode != MODE_NORMAL || !normal_mappable(0))) return 0;
	E = e;   /* for is_ft() and the maps that edit */
	if (!nlead && k == KEY_F5 && (fmt_kind() == 4 || fmt_kind() == 5)) return tools_cmake(e, 'd', NULL), 1;   /* Visual Studio's F5 with no session: build, then debug */
	/* which-key's <c-d> and <c-u> scroll the panel half its height
	   (state.lua); any other key shows a list from its top */
	if (hint && (k == 4 || k == 21)) {
		wtop += (k == 4 ? wh + 1 : -wh) / 2;   /* ceil((up and -1 or 1) * height / 2) */
		wtop = wtop < 0 ? 0 : wtop > wmax ? wmax : wtop;
		return 1;
	}
	wtop = 0;
	/* after Space, which-key's <Esc> closes (and ends a count, a register
	   or Visual mode, as Esc does), <BS> goes up a level; from the first
	   which-key goes to the root, the list of every Normal key, which has
	   no descriptions here, so it closes */
	if (nlead && lead[0] == ' ' && (k == KEY_ESC || k == KEY_BS)) {
		nlead = k == KEY_BS ? nlead - 1 : 0;
		if (nlead) return 1;
		hint_end();
		keys_feed(e, KEY_ESC, 0);
		return 1;
	}
	lead[nlead++] = k;
	int to = nlead == 3 && lead[0] == ' ' && lead[1] == '5' ? frame_nr(e, k) : 0;
	if (to) {   /* SPC 5 {letter}: that frame */
		lead_end(e);
		goto_tabpage(to);
		return 1;
	}
	int part = 0;
	for (int i = 0; i < NMAPS; i++) {
		const char *m = maps[i].lhs;
		int j = typed(m);
		if (!usable(i) || j < nlead) continue;
		if (m[j]) { part = 1; continue; }
		if (*maps[i].desc == '+') continue;
		lead_end(e);
		undo_close(e->buf->undo);   /* a map is a command of its own: keys_feed() closes before each */
		if (*m == '\\') {
			if (m[1] == 'i') lsp_goals_toggle(e);
			else if (m[1] == 'r') lsp_restart(e->buf->lsp);
			else if (m[1] != '\\') lsp_lean_key(e, m[1]);
			else snip_lookup(e);
			return 1;
		}
		if (!strcmp(m, "grn")) { rename_ask(); return 1; }
		if (*m == 14) { if (mc_next()) keys_feed(e, 'n', 0); return 1; }
		if (!strcmp(m, " M")) { for (const char *z = "zq*"; *z; z++) keys_feed(e, *z, 0); return 1; }
		if (!strcmp(m, "gra") || !strcmp(m, " ca")) { code_action(); return 1; }
		if (*m == 'g' || (!strcmp(m, " ma") && fmt_kind() == 4)) {
			lsp_go(m[1] == 'O' ? "textDocument/documentSymbol" : m[1] == 'd' ? "textDocument/definition" : m[2] == 'r' ? "textDocument/references"
			       : m[2] == 'i' ? "textDocument/implementation" : m[2] == 't' ? "textDocument/typeDefinition"
			       : m[2] == 'c' ? "callHierarchy/incomingCalls" : m[2] == 'C' ? "callHierarchy/outgoingCalls"
			       : "textDocument/switchSourceHeader", NULL);
			return 1;
		}
		switch (m[0] == '-' ? 'p' : !strcmp(m, " is") ? 's' : m[1]) {
		case 'f': tools_pick(e, m[2] == 'f' ? PICK_SMART : m[2] == 'g' ? PICK_GREP : PICK_REGISTERS); break;
		case ',': tools_pick(e, PICK_BUFFERS); break;
		case 'e': case 'p': if (m[0] == ' ' && m[2] == 'p') tools_pick(e, PICK_PROJECTS); else tools_oil(e, NULL); break;
		case 'u': if (m[2] == 'k') kitten_toggle(e);
		          else e->win->conceal = e->win->conceal ? 0 : 2;   /* Davy's org-toggle-pretty-entities */
		          break;
		case 'i': org_cycle(m[2] == 't' ? 1 : -1); break;
		case 'D': dashboard(e); break;
		/* C-x 5 2 make-frame, 5 f find-file-other-frame (the picker in a
		   new frame), 5 o other-frame, 5 0 delete-frame, 5 1
		   delete-other-frames; 5 m {letter} moves the window to that frame
		   (DESIGN.md, New approaches) */
		case '5':
			switch (m[2]) {
			case '2': core_tabnew(e, NULL); break;
			case 'f': if (!core_tabnew(e, NULL)) tools_pick(e, PICK_SMART); break;
			case 'o': goto_tabpage(0); break;
			case '0': core_tabclose(e, NULL); break;
			case '1': core_tabonly(e); break;
			default: frame = m[2]; e->ks.pending = 1;
			}
			break;
		case 's': tools_pick(e, m[0] == ' ' && m[1] == 's' ? PICK_SYMBOLS : PICK_SNIPPETS); break;
		case 'm':
			if (fmt_kind() != 1) tools_cmake(e, m[2], NULL);
			else if (m[2] == 'w') cmdline(':', "Why ");
			else if (m[2] == 'p') sql_preview(e);
			else sql_count(e, "");
			break;
		case 'x': diag_list(e); break;
		case 'r': if (racket_interactions(e) > 0) sql_results(e); break;
		case 'l': case 'L': sql_plan(e, m[1] == 'L'); break;
		/* Davy's emacs SPC cc compile (prompts) and cC recompile */
		case 'c':
			if (m[2] == 'C') { tools_make(e, NULL); break; }
			/* Emacs's compile: the last command, to edit */
			char c[sizeof e->cmd];
			const char *l = tools_make_last();
			snprintf(c, sizeof c, "make %s", l ? l : "");
			cmdline(':', c);
			break;
		default: git_leader(e, m[1], m[2]);
		}
		return 1;
	}
	if (part) {
		if (lead[0] == ' ' && !hint) loop_timer(hint_show, NULL, 200);
		return e->ks.pending = 1;   /* keys_input() sends the next keys here first */
	}
	int n = nlead, l[3];
	memcpy(l, lead, sizeof l);
	nlead = 0;
	if (n == 1) return 0;
	if (n == 3 && l[1] == '5' && l[0] == ' ') {   /* SPC 5 and no frame's key: beep, as SPC 5 m and n do (Visual mode has no SPC 5 map) */
		lead_end(e);
		beep();
		return 1;
	}
	hint_end();
	keys_feed(e, l[0], 1);
	/* the rest as typed: a picker, the dashboard or magit may take them
	   (Neovim checks them against buffer-local maps too) */
	for (int i = 1; i < n; i++) keys_input(e, l[i], i < n - 1);
	return 1;
}

/* keys_secret's: its prompt, the text typed (never drawn), what Enter calls */
static struct { char p[512], t[256]; size_t n; void (*fn)(Editor *e, const char *text); } sec;

static void secret_show(Editor *e)
{
	char d[3 * 64 + 1] = "";
	for (size_t i = 0, n = 0; i < sec.n && n < 64; i += uni_len((const unsigned char *)sec.t, sec.n, i), n++) strcat(d, "\xe2\x80\xa2");
	core_msg(e, "%s %s", sec.p, d);
}

void keys_secret(Editor *e, const char *prompt, void (*fn)(Editor *e, const char *text))
{
	snprintf(sec.p, sizeof sec.p, "%s", prompt), sec.n = 0, sec.fn = fn;
	secret_show(e);
}

static int secret(Editor *e, int k)
{
	void (*fn)(Editor *, const char *) = sec.fn;
	if (!fn || k == KEY_FOCUS) return !!fn;
	if (k == KEY_ENTER || k == KEY_ESC || k == KEY_CTRL_C) {
		sec.fn = NULL, sec.t[sec.n] = 0, core_msg(e, "");
		if (k == KEY_ENTER) fn(e, sec.t);   /* which may ask again */
		memset(sec.t, 0, sizeof sec.t);   /* the password gone from memory */
		return 1;
	}
	if (k >= KEY_PASTE) sec.n = keys_pasted(sec.t, sec.n, sizeof sec.t - 1), memset(pasted.s, 0, (size_t)pasted.n);
	else if (k == KEY_BS && sec.n) sec.n = uni_prev((const unsigned char *)sec.t, sec.n, sec.n);
	else if (k >= ' ' && k != 127 && k < 0x110000 && sec.n + 4 < sizeof sec.t) sec.n += (size_t)uni_put((unsigned char *)sec.t + sec.n, (unsigned)k);
	secret_show(e);
	return 1;
}

void keys_input(Editor *e, int k, int pending)
{
	/* a terminal's program gets the bytes as they come (term.c) */
	if (k >= KEY_PASTE && (!tools_term() || sec.fn) && !pasting(k)) {
		if (k >= KEY_PASTE_END) core_msg(e, "E: the paste lost text on the way: not put in");
		return;
	}
	if (secret(e, k)) return;
	/* a key while the mouse holds a line lets go of it, Esc putting the
	   line back first; KEY_FOCUS is no key: the pointer leaving the OS
	   window during the drag can take the focus along */
	if (e->drag && k < KEY_MOUSE && k != KEY_FOCUS) {
		if (k == KEY_ESC) core_drag(e, 0);
		core_drag_end(e);
		if (k == KEY_ESC) return;
	}
	/* keys.h KEY_FOCUS: what is half done ends, as Esc would end it */
	if (k == KEY_FOCUS) {
		int m = nlead || frame;
		nlead = frame = 0;
		hint_end();
		if (e->mode == MODE_INSERT || e->ks.visual || (!m && (e->ks.pending || !normal_mappable(0)))) keys_feed(e, KEY_ESC, 0);
		else e->ks.pending = 0;
		return;
	}
	if (!(e->ks.pending ? map(e, k) : tools_key(e, k) || git_key(e, k) || sql_key(e, k) || racket_key(e, k) || debug_key(e, k) || snip_key(e, k, pending) || map(e, k))) keys_feed(e, k, pending);
}

/* what the core draws of Visual mode */
static void visual_sync(void)
{
	E->ks.visual = VIsual_active ? VIsual_mode : 0;
	E->ks.vline = (size_t)VIsual.lnum;
	E->ks.vcol = (size_t)VIsual.col;
}

void keys_visual(Editor *e, int mode, size_t line)
{
	E = e;
	buf_changed();
	if (!mode) { if (VIsual_active) end_visual_mode(); }
	else VIsual_active = 1, VIsual_mode = mode, VIsual = (Pos){ (long)line, 0, 0 };
	visual_sync();
}

void keys_feed(Editor *e, int k, int pending)
{
	if (k >= KEY_PASTE && !pasting(k)) return;
	/* the window's close button: :qa, as Neovim's GUIs do (E37 if
	   modified) */
	if (k == KEY_CLOSE) {
		if (sub_asking) E = e, sub_key(KEY_ESC), e->ks.pending = 0;   /* the question ends first, as Esc */
		core_close(e, 0);
		return;
	}
	E = e;
	buf_changed();
	if (B != op_buf) opmarks(1);
	/* :s with the c flag is one undo step, however many keys answer it */
	if (!sub_asking && ((E->mode != MODE_INSERT && E->mode != MODE_CMDLINE) || arrow_used)) undo_close(B->undo);
	if (e->ks.recording) { if (k >= KEY_PASTE) paste_each(record_key); else record_key(k); }
	mc_typed(k, E->mode == MODE_NORMAL && !E->ks.pending && !VIsual_active && !sub_asking);
	key_stuffed = 0, key_typed = 1;
	E->ks.executing = 0;   /* typed: the typeahead holds no register keys */
	run(k, pending);
	/* the command again at every cursor, once it is over (mc.c) */
	mc_clock_edge();
	if (B == op_buf) opmarks(0);   /* not into a buffer the key went to */
	visual_sync();
	E->ks.pending = E->mode == MODE_CMDLINE || sub_asking || (E->mode != MODE_INSERT && normal_pending());
	if (E->mode != MODE_CMDLINE) nnamed = 0, extracted = NULL;
	core_update(e);
}

/* ---- the command line: ranges, :w :q :wq :x :Format ---- */

/* k.h: the formatter that runs now.  conform.nvim's conditions in
   Davy's config: clang-format only under a .clang-format (gq, :Format and
   :w alike; :w only the lines changed since HEAD, ops.c's since_head), verible on :w only under a .slang, Bombus, zig fmt,
   stylua and goimports always (Davy, 2026-12-04: "format every .sql file on save"), dotnet
   format on gq and :Format only; odinfmt on :w under an odinfmt.json, as
   clang-format under a .clang-format (Odin's own core library is not laid
   out as odinfmt's defaults), and on gq and :Format always */
int fmt_on(int save)
{
	char d[4096];
	size_t n = 0;
	int k = fmt_kind();
	if (k == 5 && save) return 0;
	if (k == 1 || k == 3 || k == 7 || k == 8 || !k || (!save && k != 4)) return k;
	const char *mark = k == 4 ? ".clang-format" : k == 6 ? "odinfmt.json" : ".slang";
	if (B->path[0] != '/' && B->path[0] != '\\' && B->path[1] != ':') {
		if (!getcwd(d, sizeof d - 1)) d[0] = 0;
		n = strlen(d);
		if (n) d[n++] = '/';
	}
	size_t p = strlen(B->path);
	if (n + p + 13 < sizeof d) {
		memcpy(d + n, B->path, p);
		n += p;
		for (struct stat st;;) {
			while (n && d[n - 1] != '/' && d[n - 1] != '\\') n--;
			memcpy(d + n, mark, strlen(mark) + 1);
			if (!stat(d, &st)) return k;
			if (n <= 1 || (n == 3 && d[1] == ':')) break;
			n--;
		}
	}
	return 0;
}

/* Davy, 2026-11-23: "zig should format on every :w" */
void keys_write_pre(Editor *e)
{
	E = e;
	if (fmt_on(1)) buf_format(0, text_len(B->text), 1);
}

/* one address and its offsets, 1-based, from line cur (Neovim's
   get_address()); NONE when there is none, FAIL after E20 (or a bare ', silent).  Past BIG a number
   saturates, where Neovim's overflows. */
static const long BIG = LONG_MAX / 4, NONE = LONG_MIN, FAIL = LONG_MIN + 1;
static long sat(long v) { return v > BIG ? BIG : v < -BIG ? -BIG : v; }
static long address(char **pp, long cur)
{
	char *p = *pp;
	long l = NONE;
	if (*p >= '0' && *p <= '9') l = sat(strtol(p, &p, 10));
	else if (*p == '.' || *p == '$') l = *p++ == '.' ? cur : nlines();
	else if (*p == '\'') {
		Pos m;
		if (!p[1] || !getmark((unsigned char)p[1], &m)) return FAIL;   /* get_address(): ' alone fails silently */
		l = m.lnum + 1;
		p += 2;
	}
	for (;;) {
		while (*p == ' ' || *p == '\t') p++;
		if (*p != '-' && *p != '+' && (*p < '0' || *p > '9')) break;
		int sign = *p == '-' ? -1 : 1;
		if (l == NONE) l = cur;
		p += *p == '-' || *p == '+';
		l = sat(l + sign * (*p >= '0' && *p <= '9' ? sat(strtol(p, &p, 10)) : 1));
	}
	*pp = p;
	return l;
}

void write_close(void)
{
	if (!core_modified(B) || !core_write(E, B, 0)) core_close(E, 0);
}

static void ex(void)
{
	char *c = E->cmd, *p;
	E->cmd[E->cmdlen] = 0;
	set_last_cmdline(c);
	while (*c == ' ' || *c == ':') c++;
	/* the range (Neovim's parse_cmd_range()): % is 1,$; a missing address
	   next to a separator is the cursor's line; ";" moves the cursor to its
	   address, which the next one counts from */
	long cur = (long)W->line + 1, l1 = NONE, l2 = NONE, n = 0;
	for (p = c;; p++) {
		p += strspn(p, " \t");
		int all = *p == '%';
		long a = all ? (p++, nlines()) : address(&p, cur);
		if (a == FAIL) return;
		if (a == NONE && (n || *p == ',' || *p == ';')) a = cur;
		if (a == NONE) break;
		l1 = all ? 1 : n ? l2 : a, l2 = a;
		n++;
		if (*p == ';') W->line = (size_t)((cur = a > nlines() ? nlines() : a) < 1 ? 1 : cur) - 1, check_cursor_col();
		else if (*p != ',') break;
	}
	while (*p == ' ' || *p == '\t' || *p == ':') p++;
	/* :s[ubstitute] :& :~ (:&& is :& with the flag &), on the cursor's
	   line by default; line 0 is line 1 (no EX_ZEROR) */
	size_t k = strspn(p, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
	/* :noh[lsearch], :sp, :vs, :new, :vne, and :mak[e] {cmd} (tools.h), :Connect [name], :Use [db],
	   :Compare {name ...}, :Why [condition] and :Declare [@name type = value] (sql.h),
	   :Debug {command line}, :Watch [expression], :Memory [expression] and :Break if [expression]
	   (debug.h), :CMake [sub]
	   (tools.h) with the rest of the line their argument */
	int nohl = k >= 3 && k <= 10 && !strncmp(p, "nohlsearch", k) && !p[k];
	int make = k >= 3 && k <= 4 && !strncmp(p, "make", k), conn = k == 7 && !strncmp(p, "Connect", 7), use = k == 3 && !strncmp(p, "Use", 3),
	    cmp = k == 7 && !strncmp(p, "Compare", 7), decl = k == 7 && !strncmp(p, "Declare", 7), dbg = k == 5 && !strncmp(p, "Debug", 5),
	    ren = k == 6 && !strncmp(p, "Rename", 6), watch = k == 5 && !strncmp(p, "Watch", 5), memo = k == 6 && !strncmp(p, "Memory", 6), brk = k == 5 && !strncmp(p, "Break", 5),
	    why = k == 3 && !strncmp(p, "Why", 3),
	    cmk = k == 5 && !strncmp(p, "CMake", 5), dsm = k == 11 && !strncmp(p, "Disassembly", 11),
	    sp = k >= 2 && k <= 5 && !strncmp(p, "split", k), vs = k >= 2 && k <= 6 && !strncmp(p, "vsplit", k),
	    nw = k == 3 && !strncmp(p, "new", 3), vnw = k >= 3 && k <= 4 && !strncmp(p, "vnew", k),
	    edit = k && k <= 4 && !strncmp(p, "edit", k), force = edit && p[k] == '!';
	k += (size_t)force;
	if (nohl || ((make || conn || use || cmp || decl || dbg || ren || watch || memo || brk || dsm || cmk || why || sp || vs || nw || vnw || edit) &&
	             (!p[k] || p[k] == ' ' || p[k] == '\t'))) {
		const char *a = p + k + strspn(p + k, " \t");
		if (n) core_msg(E, "E481: No range allowed");
		else if (nohl) no_hlsearch = 1;
		/* :e[dit][!] [file] (ex_edit()): the file, made when written if
		   it is not there yet; none is :e, the buffer read again */
		else if (edit) core_edit_file(E, *a ? a : NULL, force);
		/* :sp[lit] and :vs[plit] [file] (ex_splitview()): CTRL-W s or v,
		   then :e file; :new and :vne[w] alone an empty buffer (core_new) */
		else if (!*a && (nw || vnw)) core_new(E, vnw);
		else if (sp || vs || nw || vnw) {
			if (!core_split(E, vs || vnw, 0) && *a) core_edit_file(E, a, 0);
		}
		else if (make) tools_make(E, a);
		else if (conn) sql_connect(E, a);
		else if (use) sql_use(E, a);
		else if (cmp) sql_compare(E, a);
		else if (why) sql_count(E, a);
		else if (decl) sql_declare(E, a);
		else if (ren) rename_to(a);
		else if (watch) debug_watch(E, a);
		else if (memo) debug_memory(E, a);
		else if (brk) debug_break(E, a);
		else if (dsm && *a) core_msg(E, "E488: Trailing characters: %s", a);
		else if (dsm) debug_disassembly(E);
		else if (cmk) tools_cmake(E, 0, a);
		else debug_start(E, a);
		return;
	}
	if (k ? k <= 10 && !strncmp(p, "substitute", k) : (k = *p == '&' || *p == '~')) {
		if (!n) l1 = l2 = cur;
		if (l1 > l2) { core_msg(E, "E493: Backwards range given"); return; }
		if (l1 < 0 || l2 > nlines()) { core_msg(E, "E16: Invalid range"); return; }
		ex_sub(l1 > 0 ? l1 - 1 : 0, l2 > 0 ? l2 - 1 : 0, *p, p + k + strspn(p + k, " \t"));
		return;
	}
	static const char *const cmds[] = { "", "w", "w!", "q", "q!", "wq", "wq!", "x", "Format", "KittenPaw", "Disconnect", "Dashboard", "wa", "wa!" };
	int i = 0;
	while (i < 14 && strcmp(p, cmds[i])) i++;
	if (i == 14) { core_msg(E, "E492: Not an editor command: %s", c); return; }
	if (n && i) { core_msg(E, "E481: No range allowed"); return; }
	switch (i) {
	case 0:   /* a range alone goes to its last line (do_one_cmd()) */
		if (l2 < 0 && n) core_msg(E, "E16: Invalid range");
		else if (n) {
			W->line = (size_t)(l2 < 1 ? 1 : l2 > nlines() ? nlines() : l2) - 1;
			beginline(BL_SOL | BL_FIX);
		}
		break;
	case 1: case 2: core_write(E, B, i == 2); break;
	case 3: case 4: core_close(E, i == 4); break;
	case 5: case 6: if (!core_write(E, B, i == 6)) core_close(E, 0); break;
	case 7: write_close(); break;
	/* Davy's :Format (conform.nvim): the whole buffer */
	case 8: if (fmt_on(0)) buf_format(0, text_len(B->text), 0); break;
	case 9: kitten_paw(E); break;
	case 10: sql_disconnect(E); break;
	case 11: dashboard(E); break;
	default: core_write_all(E, i == 13);
	}
}

/* leaving the command line: / and ? wait in normal.c for K_PAT (entered)
   or another key (left) */
static void cmdline_end(int entered)
{
	E->mode = MODE_NORMAL;
	if (E->cmdtype != ':') normal_key(entered ? K_PAT : KEY_ESC);
	else if (entered) ex(), checkpcmark();
	restart_insert();
}

/* put_on_cmdline() at the end: as much as fits, a line break between a
   register's lines going in as CR (cmdline_paste_reg()) */
static void cmdline_put(const char *s, long n)
{
	for (long i = 0, l; i < n && E->cmdlen + 4 < sizeof E->cmd; i += l) {
		l = (long)uni_len((const unsigned char *)s, (size_t)n, (size_t)i);
		memcpy(E->cmd + E->cmdlen, s[i] == '\n' ? "\r" : s + i, (size_t)l);
		E->cmdpos = E->cmdlen += (size_t)l;
	}
}

static void cmdline_key(int k)
{
	/* CTRL-R {register} (Davy, 2026-12-21: paste a server after
	   :Connect): getcmdline()'s CTRL-R, which reads the clipboard for "+
	   and "*; CTRL-R CTRL-R or CTRL-O first change nothing here, as the
	   text goes in as it is (CTRL-R CTRL-P, the path under the cursor, is
	   not built: nothing goes in); Esc cancels and stays */
	static int reg;
	/* vim.paste(): the first line only, so no command runs */
	if (k >= KEY_PASTE) { reg = 0, E->cmdlen = E->cmdpos = keys_pasted(E->cmd, E->cmdlen, sizeof E->cmd - 1); return; }
	if (reg) {
		const char *s;
		long n;
		if (reg++ == 1 && (k == 18 || k == 15)) return;
		reg = 0;
		if ((n = reg_text(k, &s)) >= 0) cmdline_put(s, n);
		return;
	}
	if (k == KEY_CTRL_R) { reg = 1; return; }
	if (k == KEY_ESC || k == KEY_CTRL_C) { cmdline_end(0); return; }
	if (k == KEY_ENTER || k == '\n') { core_msg(E, ""); cmdline_end(1); return; }
	if (k == KEY_BS || k == 8) {
		if (!E->cmdlen) { cmdline_end(0); return; }
		E->cmdlen = E->cmdpos = uni_gprev((unsigned char *)E->cmd, E->cmdlen, E->cmdlen);
		return;
	}
	if (k < 0x20 || k >= KEY_UP) return;
	char b[4];
	cmdline_put(b, key_to_bytes(k, b));
}
