/* The LSP client (lsp.h).  Servers are child processes of the loop
   (loop.h proc_spawn); messages are JSON-RPC with Content-Length frames
   on their stdin and stdout.  The rules for what is shown are
   LspSync.tla's "ok" variant, which is VS Code's: a document's version
   counts the didChanges sent; every edit is logged in LSP's coordinates,
   and what the server says about an older version is mapped through the
   edits made since, the log pruned up to it.  The "simple" variant
   (ignore older versions) hid Lean's diagnostics for as long as typing
   went on, at a key every 250 ms (src/lsp/bench/stale.c), against the
   design's 2 s limit.  Replies are not mapped (LspSync "mapreply" fails):
   one is shown only while the text is as it was when asked. */
#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core.h"
#include "file.h"
#include "json.h"
#include "loop.h"
#include "lsp.h"
#include "sqlfmt.h"
#include "syntax.h"

static const char *const lean_argv[] = { "lake", "serve", NULL };
static const char *const lean_roots[] = { "lakefile.lean", "lakefile.toml", "lean-toolchain", NULL };
/* Davy's flags (my-nvim lua/lang/c.lua) but -j (half the cores there,
   clangd's own default here: hypothesis that it makes no difference to
   him); its init_options are not sent (hypothesis: --function-arg-placeholders
   covers usePlaceholders, and clangdFileStatus only feeds a status line) */
static const char *const clangd_argv[] = { "clangd", "--background-index", "--clang-tidy", "--completion-style=detailed",
	"--all-scopes-completion", "--function-arg-placeholders", "--header-insertion=iwyu", "--header-insertion-decorators",
	"--fallback-style=none", "--enable-config", "--pch-storage=memory", NULL };
static const char *const clangd_roots[] = { "compile_commands.json", "compile_flags.txt", ".git", NULL };
static const char *const ra_argv[] = { "rust-analyzer", NULL };
static const char *const ra_roots[] = { "Cargo.toml", NULL };
/* nvim-lspconfig's slang_server: .git and .slang have equal priority */
static const char *const slang_argv[] = { "slang-server", NULL };
static const char *const slang_roots[] = { ".git", ".slang", NULL };
/* nvim-lspconfig's csharp_ls, which runs it in the root: csharp-ls loads
   the root's .sln, else every .csproj below it.  The repository is the
   root, not lspconfig's nearest *.sln, *.slnx or *.csproj (no globs
   here): Pinta's solution moved down a directory gave the same answers
   (measured, 1 run); outside a repository it runs in the file's directory
   and finds no project above it (no definitions, 3 of 3 runs in PR 182's
   review).  Chosen over Microsoft's Roslyn server, which needs
   pull diagnostics and workspaceFolders that lsp.c lacks, on Pinta (67k
   lines, 5 alternating runs each, medians): diagnostics 240 ms after a
   key against 592, references 44 ms against 510, the same 293
   references, 425 MB against 519 (research/csharp.md) */
static const char *const csls_argv[] = { "csharp-ls", NULL };
static const char *const csls_roots[] = { ".git", NULL };
/* Davy's Bombus, built in (sqlfmt.h): no process; its findings when the
   file opens, is saved and 400 ms after a change, as its VS Code
   extension shows them; no roots: one per folder */
static const char *const bombus_argv[] = { "bombus", NULL };
static const char *const no_roots[] = { NULL };
/* nvim-lspconfig's zls */
static const char *const zls_argv[] = { "zls", NULL };
static const char *const zls_roots[] = { "zls.json", "build.zig", ".git", NULL };
/* nvim-lspconfig's ols: its last marker, *.odin, is the file's own
   folder, which file_root gives when neither is found */
static const char *const ols_argv[] = { "ols", NULL };
static const char *const ols_roots[] = { "ols.json", ".git", NULL };
/* nvim-lspconfig's lua_ls, but the nearest mark wins: there a .luarc.json
   beats a nearer stylua.toml */
static const char *const luals_argv[] = { "lua-language-server", NULL };
static const char *const luals_roots[] = { ".emmyrc.json", ".luarc.json", ".luarc.jsonc", ".luacheckrc",
	".stylua.toml", "stylua.toml", "selene.toml", "selene.yml", ".git", NULL };
/* nvim-lspconfig's gopls */
static const char *const gopls_argv[] = { "gopls", NULL };
static const char *const gopls_roots[] = { "go.work", "go.mod", ".git", NULL };
static const LspServer table[] = {
	{ "lean", "lean4", lean_argv, lean_roots, 1 },
	{ "c", "c", clangd_argv, clangd_roots, 0 },
	{ "cpp", "cpp", clangd_argv, clangd_roots, 0 },
	{ "rust", "rust", ra_argv, ra_roots, 0 },
	{ "cs", "csharp", csls_argv, csls_roots, 0 },
	{ "systemverilog", "systemverilog", slang_argv, slang_roots, 0 },
	{ "verilog", "verilog", slang_argv, slang_roots, 0 },
	{ "sql", "sql", bombus_argv, no_roots, 0 },
	{ "zig", "zig", zls_argv, zls_roots, 0 },
	{ "odin", "odin", ols_argv, ols_roots, 0 },
	{ "lua", "lua", luals_argv, luals_roots, 0 },
	{ "go", "go", gopls_argv, gopls_roots, 0 },
	{ NULL, NULL, NULL, NULL, 0 },
};
const LspServer *lsp_servers = table;

typedef struct { LspDiag *v; int n, cap; long ver; } Set;   /* ver: the version it came for */

/* An edit in LSP's coordinates: [s, e) became text ending at i, made
   while the document was version v. */
typedef struct { size_t l, c; } Pos;
typedef struct { long v; Pos s, e, i; } Ed;
enum { LOG = 4096, EDITS = 8 };

typedef struct Srv {
	const LspServer *def;
	char *root;
	int proc;               /* -1: not running */
	int ready;              /* initialize answered: messages may go */
	int loose;              /* no mark above its files: told of no folder */
	int asks;               /* initialize waits for nvim (on_dirs()) */
	int closing;            /* its last file closed: freed once it exits */
	Str in, held;           /* bytes read and not yet handled; messages waiting for ready */
	Str init;               /* a Lean server's answer to initialize, for a bridge opened later */
	Str cmds;               /* executeCommandProvider.commands, each NUL-ended */
	unsigned char legend[32];   /* the face of each semantic token type; ntypes 0: it has none */
	int ntypes;
	char trig[16], sig[16]; /* completionProvider's and signatureHelpProvider's triggerCharacters (one byte each) */
	int work;               /* $/progress tokens begun and not ended; -1 before any */
	long next;              /* request ids; 0 is initialize */
	LspDoc *docs;
	struct Srv *link;
} Srv;
static long tick;               /* didChanges sent for any file */

struct LspDoc {
	Srv *s;
	char *uri;
	const Text *t;
	long ver;               /* didChanges sent */
	long at;                /* the last one's tick */
	int bad;                /* holds what is not UTF-8: changes go as the whole text */
	Str chg;                /* this command's contentChanges, not yet sent */
	Set diag, prog, done;   /* done: Lean's goals accomplished (its silent diagnostics) */
	Set tok;                /* semantic tokens, sev their face */
	long tokid, tokver;     /* the tokens asked for at tokver; id 0: none pending */
	long hovid;             /* the hover, signature or workspace symbols pending, cancelled by the next */
	long compid;            /* the oldest completion whose answer is still wanted; 0 none asked */
	Ed *log;                /* the edits since floor, oldest first */
	int nlog;
	long floor;             /* the oldest version the log can map from */
	long seen;              /* a Lean file: when last in a window (lsp_goals' count) */
	int parked;             /* a Lean file closed to its server, not shown (lsp_goals) */
	Str sess;               /* Lean's RPC session (lean.nvim's rpc.open), its JSON token as Lean sent it */
	LspDoc *link;
};

static Srv *srvs;
static int builtin(const Srv *s) { return s->def->argv == bombus_argv; }
void (*lsp_tap)(int out, const char *msg, size_t n);
/* lsp_send's requests waiting for their answers */
typedef struct Raw { Srv *s; long id; LspRawFn fn; void *ctx; struct Raw *link; } Raw;
static Raw *raws;
static void out(void *ctx, int stream, const char *b, size_t n);
static Str o, line;             /* the message being built; one line of text */
static Jtok *tk;
static int ntk;

/* Text and one FACE_* per byte. */
typedef struct { Str t, f; } Out;

/* What one part of the window shows: what Lean says at pos in d, asked
   at d's version ver; want: owed a new answer; again: its session was
   renewed once for this question.  The last answers: ng goals (-1: none
   at all), drawn in goals, and the expected type in term; body is all of
   it as drawn.  d NULL: the cursor's file was closed. */
typedef struct {
	LspDoc *d;
	size_t pos;
	long ver;
	int want, again, shown, ng;
	Out goals, term, body;
} View;

static void vfree(View *v)
{
	Str *s[] = { &v->goals.t, &v->goals.f, &v->term.t, &v->term.f, &v->body.t, &v->body.f };
	for (int k = 0; k < 6; k++) str_free(s[k]);
}

/* The window: v[0] follows the cursor of the last current window on a
   Lean document (but while paused, \p), v[1..nv) are the pins (\x), as
   VS Code's infoview shows them.  One question at a time goes to Lean,
   about v[ask].  all is what the window holds, next the text that may
   replace it. */
static struct {
	Editor *e;
	int nr, off, busy, paused, nv, ask;
	View *v;
	Out all, next;
} G;
static Str q;                   /* a question's params */

/* file:// and the absolute path, percent-encoded (VS Code's). */
static char *uri(const char *abs)
{
	Str u = { 0 };
	if (abs[0] == '/') str_lit(&u, "file://");
	else str_lit(&u, "file:///");        /* C:/x is file:///C:/x (RFC 8089) */
	str_addurl(&u, abs);
	return u.s;
}

/* --- sending ------------------------------------------------------------ */

/* o, framed, to the server; held until it has answered initialize (the
   spec allows nothing else before), unless now. */
static void frame(Srv *s, int now)
{
	char h[40];
	int n = snprintf(h, sizeof h, "Content-Length: %zu\r\n\r\n", o.n);
	if (s->proc < 0) return;
	/* the infoview hears the edits as Lean does (vscode-lean4's
	   sentClientNotification) */
	if (lsp_tap && s->def->lean && (!strncmp(o.s, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didChange\"", 50) ||
	                                !strncmp(o.s, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didClose\"", 49)))
		lsp_tap(1, o.s, o.n);
	if (!s->ready && !now) { str_add(&s->held, h, (size_t)n); str_add(&s->held, o.s, o.n); return; }
	proc_write(s->proc, h, (size_t)n);
	proc_write(s->proc, o.s, o.n);
}

static void send(Srv *s) { frame(s, 0); }

static void begin(const char *method)
{
	o.n = 0;
	str_addf(&o, "{\"jsonrpc\":\"2.0\",\"method\":\"%s\",\"params\":", method);
}

static void end(Srv *s) { str_lit(&o, "}"); send(s); }

/* Bytes [a, a + n) of t, in line's buffer; n 0 when out of memory. */
static const unsigned char *bytes(const Text *t, size_t a, size_t *n)
{
	if (line.cap < *n + 1) {
		char *b = realloc(line.s, *n + 1);
		if (!b) { *n = 0; return (const unsigned char *)""; }
		line.s = b; line.cap = *n + 1;
	}
	*n = text_read(t, a, line.s, *n);
	return (const unsigned char *)line.s;
}

/* Line and UTF-16 column of byte pos in t. */
static void where(const Text *t, size_t pos, size_t *l, size_t *c)
{
	*l = text_line_of(t, pos);
	size_t a = text_line_start(t, *l), n = pos - a;
	const unsigned char *b = bytes(t, a, &n);
	*c = lsp_u16(b, n);
}

static void putpos(Str *s, const Text *t, size_t pos)
{
	size_t l, c;
	where(t, pos, &l, &c);
	str_addf(s, "{\"line\":%zu,\"character\":%zu}", l, c);
}

/* JSON token x of m as it stands, quotes too */
static void putraw(Str *s, const char *m, int x)
{
	str_add(s, m + tk[x].a - (tk[x].type == 's'), tk[x].z - tk[x].a + 2 * (tk[x].type == 's'));
}

/* The whole text as a JSON string; whether it holds what is not UTF-8.
   Read in one piece: U+FFFD for a byte depends on the bytes after it. */
static int put_text(const Text *t)
{
	size_t n = text_len(t);
	const unsigned char *b = bytes(t, 0, &n);
	return str_addq(&o, (const char *)b, n) != 0;
}

static void cancel(LspDoc *d, long *id);
static void clear(Set *v);

/* The semantic tokens of d's text as sent, the last request cancelled
   (Neovim's semantic_tokens: a new version, a new request).  No 200 ms
   debounce on top: bench/tokens.py, 5 alternating runs of 20 keys at 100 ms
   on Lean's 3,219 lines, measured no difference (last key to tokens of the
   whole file 6186 ms, 5789-6567, against 6328 ms, 6238-6772; Lean CPU
   23.6 s, 22.0-24.8, against 23.7 s, 22.4-24.9). */
static void tokens(LspDoc *d)
{
	if (!d->s->ntypes || !d->s->ready || d->parked) return;
	cancel(d, &d->tokid);
	d->tokid = d->s->next++;
	d->tokver = d->ver;
	o.n = 0;
	str_addf(&o, "{\"jsonrpc\":\"2.0\",\"id\":%ld,\"method\":\"textDocument/semanticTokens/full\",\"params\":{\"textDocument\":{\"uri\":\"%s\"}}}",
	         d->tokid, d->uri);
	send(d->s);
}

/* Every file of s asks: the server is ready, or its refreshes are over. */
static void retoken(void *s) { for (LspDoc *d = ((Srv *)s)->docs; d; d = d->link) tokens(d); }

/* Bombus's findings on d's text as it is now (the built-in server) */
static void lint(void *ctx)
{
	LspDoc *d = ctx;
	LspDiag *v;
	char *path = lsp_fname(d->uri);
	int n = path ? sqlfmt_check(path, d->t, &v) : -1;
	free(path);
	clear(&d->diag);
	if (n >= 0) free(d->diag.v), d->diag = (Set){ v, n, n, d->ver };
	core_changed = 1;
}

static void open_doc(LspDoc *d)
{
	if (builtin(d->s)) { lint(d); return; }
	begin("textDocument/didOpen");
	str_addf(&o, "{\"textDocument\":{\"uri\":\"%s\",\"languageId\":\"%s\",\"version\":%ld,\"text\":\"",
	         d->uri, d->s->def->lang, d->ver);
	d->bad = put_text(d->t);
	str_lit(&o, "\"}}");
	end(d->s);
	tokens(d);
}

static int is_lua(const Srv *s) { return s->def->argv == luals_argv; }
static int is_go(const Srv *s) { return s->def->argv == gopls_argv; }

/* abs, of root root, is Go's own library (its go.mod is in GOROOT/src and
   src/cmd, with a VERSION saying "go1..." beside src) or a dependency in the
   module cache, GOPATH/pkg/mod/path@version/ (one moved by GOMODCACHE gets
   a gopls of its own) */
static int go_library(const char *abs, const char *root)
{
	char f[PATH_MAX + 32], v[4] = "";
	for (int i = 0; i < 2 && strcmp(v, "go1"); i++) {
		snprintf(f, sizeof f, "%s%s/../VERSION", root, i ? "/.." : "");
		FILE *h = fopen(f, "r");
		if (h) { if (!fgets(v, sizeof v, h)) *v = 0; fclose(h); }
	}
	const char *m = strstr(abs, "pkg/mod/");
	if (!m) m = strstr(abs, "pkg\\mod\\");
	return !strcmp(v, "go1") || (m && strchr(m, '@'));
}

/* Where Neovim keeps the Lua that LuaLS should know, a JSON array: its
   runtime and the folder of vim.pack's plugins, loaded or not (my-nvim
   lists that folder's own; LuaLS finds a module at any depth).  Asked of
   nvim once, while the first LuaLS starts: median 12 ms (10 to 28, 7
   runs), but over a second from a cold disk (measured in PR 329's review
   and after), so
   LuaLS's initialize waits for the answer and the editor does not.  None
   without nvim, or from one that says other things, which would leave
   LuaLS an answer it cannot read. */
static Str nvim_dirs;
static int nvim_asked;   /* an nvim runs: its answer is for every LuaLS waiting */
static void hello(Srv *s);
static void on_dirs(void *ctx, int stream, const char *b, size_t n)
{
	(void)ctx;
	if (stream == 1 && b) str_add(&nvim_dirs, b, n);
	if (stream) return;
	nvim_asked = 0;
	if (nvim_dirs.n && strncmp(nvim_dirs.s, "[\"", 2)) nvim_dirs.n = 0;
	for (Srv *s = srvs; s; s = s->link)
		if (s->asks && !s->closing) hello(s);
}
static int ask_nvim(void)
{
	char *argv[] = { "nvim", "--headless", "--clean", "+lua io.write(vim.json.encode({ vim.env.VIMRUNTIME, vim.fn.stdpath('data') .. '/site/pack/core/opt' }))", "+q", NULL };
	if (!nvim_asked && !nvim_dirs.n) nvim_asked = proc_spawn(argv, NULL, on_dirs, NULL) >= 0;
	return nvim_asked;
}

static void start(Srv *s)
{
	s->ready = s->ntypes = 0;
	s->in.n = s->held.n = 0;
	s->next = 1;
	s->work = -1;
	s->proc = builtin(s) ? -1 : proc_spawn((char *const *)s->def->argv, s->root, out, s);
	if (s->proc < 0) return;
	s->asks = is_lua(s) && ask_nvim();
	if (!s->asks) hello(s);
}

/* The initialize request */
static void hello(Srv *s)
{
	s->asks = 0;
	char *u = uri(s->root);
	o.n = 0;
	str_addf(&o, "{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"processId\":%ld", (long)getpid());
	/* Neovim's workspace_folders, the root its name: ZLS runs its
	   build-on-save only for a workspace folder (research/zig.md: none
	   without it, 5 of 5 runs) */
	if (!s->loose) {
		str_addf(&o, ",\"rootUri\":\"%s\",\"workspaceFolders\":[{\"uri\":\"%s\",\"name\":\"", u ? u : "", u ? u : "");
		str_addq(&o, s->root, strlen(s->root));
		str_lit(&o, "\"}]");
	}
	free(u);
	/* Lean: incremental diagnostics (else 420 MB of JSON, measured in
	   kittymax) and widgets (the infoview, package 14); $/progress for the
	   status line (lualine's lsp_status) */
	str_lit(&o, ",\"capabilities\":{\"textDocument\":{\"publishDiagnostics\":{\"versionSupport\":true,\"relatedInformation\":true},"
	        "\"hover\":{\"contentFormat\":[\"markdown\",\"plaintext\"]},\"synchronization\":{\"didSave\":true},"
	        /* Neovim's: links (a definition's name, not its whole range) and nested symbols */
	        "\"definition\":{\"linkSupport\":true},\"typeDefinition\":{\"linkSupport\":true},\"implementation\":{\"linkSupport\":true},"
	        "\"documentSymbol\":{\"hierarchicalDocumentSymbolSupport\":true},"
	        "\"semanticTokens\":{\"requests\":{\"full\":true},\"tokenTypes\":[],\"tokenModifiers\":[],\"formats\":[\"relative\"]},"
	        /* cmp_nvim_lsp's default_capabilities() (snippets for LuaSnip),
	           Neovim's signature help, rename and code action */
	        "\"completion\":{\"completionItem\":{\"snippetSupport\":true}},"
	        "\"signatureHelp\":{\"signatureInformation\":{\"activeParameterSupport\":true,\"parameterInformation\":{\"labelOffsetSupport\":true}}},"
	        "\"rename\":{},\"codeAction\":{\"isPreferredSupport\":true,\"codeActionLiteralSupport\":{\"codeActionKind\":{\"valueSet\":"
	        "[\"\",\"quickfix\",\"refactor\",\"refactor.extract\",\"refactor.inline\",\"refactor.rewrite\",\"source\",\"source.organizeImports\"]}}}},"
	        "\"workspace\":{\"semanticTokens\":{\"refreshSupport\":true},\"applyEdit\":true,\"workspaceEdit\":{\"documentChanges\":true}");
	/* LuaLS asks for its settings (handle()) only of a client that says it has some */
	if (is_lua(s)) str_lit(&o, ",\"configuration\":true");
	str_lit(&o, "},\"window\":{\"workDoneProgress\":true},\"general\":{\"positionEncodings\":[\"utf-16\"]},\"lean\":{\"incrementalDiagnosticSupport\":true,\"silentDiagnosticSupport\":true},"
	        /* csharp-ls: framework code's definitions as csharp:/ URIs (none without, measured with 0.28.0) */
	        "\"experimental\":{\"csharp\":{\"metadataUris\":true}}}");
	if (s->def->lean) str_lit(&o, ",\"initializationOptions\":{\"hasWidgets\":true}");
	/* completion fills in the parameters' names, as Davy has clangd do; no link to
	   pkg.go.dev under K; and
	   gopls watches the module's files itself, or a git checkout, a go get
	   or generated code would leave it with the old ones (measured: it never
	   saw a change on disk without this, in 1.6 s with it) */
	if (is_go(s)) str_lit(&o, ",\"initializationOptions\":{\"usePlaceholders\":true,\"linksInHover\":false,\"fileWatcher\":\"fsnotify\"}");
	str_lit(&o, "}}");
	frame(s, 1);
}

/* --- what is shown ---------------------------------------------------------- */

static void gpoke(const LspDoc *d);
static void commit(void);

static void dfree(LspDiag *g) { free(g->msg); free(g->code); free(g->rel); free(g->raw); }

static void clear(Set *v)
{
	for (int i = 0; i < v->n; i++) dfree(&v->v[i]);
	v->n = 0;
}

/* Cancels d's pending request *id. */
static void cancel(LspDoc *d, long *id)
{
	if (!*id) return;
	begin("$/cancelRequest");
	str_addf(&o, "{\"id\":%ld}", *id);
	end(d->s);
	*id = 0;
}

static void forget(LspDoc *d)
{
	clear(&d->diag);
	clear(&d->prog);
	clear(&d->done);
	clear(&d->tok);
	d->tokid = 0;
	d->prog.ver = -1;                   /* elaborated anew: no word on it yet */
	d->sess.n = 0;                      /* a new server: its own RPC sessions */
	for (int k = 0; k < G.nv; k++) G.v[k].shown &= G.v[k].d != d;
	core_changed = 1;
	gpoke(d);
}

static void close_doc(LspDoc *d)
{
	begin("textDocument/didClose");
	str_addf(&o, "{\"textDocument\":{\"uri\":\"%s\"}}", d->uri);
	end(d->s);
}

/* Opens d again as a new version, showing nothing, so what the server
   said about the old one, still on its way, is ignored. */
static void reopen(LspDoc *d)
{
	forget(d);
	d->ver++, d->at = ++tick;
	d->floor = d->ver;
	d->nlog = 0;
	d->chg.n = 0;   /* its didOpen sends the whole text */
	open_doc(d);
}

/* Bytes [a, z) of t keep pointing at the same characters while at pos
   ndel bytes become nins (as a delete, then an insert at pos). */
static size_t shift_end(size_t z, size_t pos, size_t ndel, size_t nins)
{
	return z <= pos ? z : z <= pos + ndel ? pos : z - ndel + nins;
}

/* where a goes: past what is inserted at it, as a mark that does not
   stay left (Neovim's extmark, right_gravity) */
static size_t shift_start(size_t a, size_t pos, size_t ndel, size_t nins)
{
	return a < pos ? a : (a > pos + ndel ? a : pos + ndel) - ndel + nins;
}

static int shift(LspDiag *g, size_t pos, size_t ndel, size_t nins)
{
	size_t a = shift_start(g->a, pos, ndel, nins);
	size_t z = shift_end(g->z, pos, ndel, nins), fz = shift_end(g->fz, pos, ndel, nins);
	if (g->a == g->z) z = a;
	else if (a >= z) return 0;
	g->a = a; g->z = z; g->fz = fz < z ? z : fz;
	return 1;
}

static void shift_set(Set *v, size_t pos, size_t ndel, size_t nins)
{
	int k = 0;
	for (int i = 0; i < v->n; i++)
		if (shift(&v->v[i], pos, ndel, nins)) v->v[k++] = v->v[i];
		else dfree(&v->v[i]);
	if (k != v->n) core_changed = 1;
	v->n = k;
}

/* --- the public calls ------------------------------------------------------- */

const char *lsp_failed;
static Str fail;

LspDoc *lsp_open(const char *path, const Text *t)
{
	const char *ft = syntax_filetype(path, t);
	lsp_failed = NULL;
	const LspServer *def = lsp_servers;
	while (def->ft && (!ft || strcmp(def->ft, ft))) def++;
	if (!def->ft) return NULL;
	char abs[PATH_MAX];
	int ok = !file_full(path, abs);
#ifdef _WIN32
	for (char *p = abs; ok && *p; p++) if (*p == '\\') *p = '/';   /* a URI has '/' */
#endif
	/* framework code gd wrote (decompiled()): no server of its own, which
	   would find no project there */
	char r[PATH_MAX];
	file_stdpath(r, sizeof r, 1, "/csharp/");
#ifdef _WIN32
	for (char *p = r; *p; p++) if (*p == '\\') *p = '/';   /* as abs */
#endif
	if (ok && !strncmp(abs, r, strlen(r))) return NULL;
	int none = ok && file_root(abs, def->roots, r);
	char *root = ok ? strdup(r) : NULL, *u = ok ? uri(abs) : NULL;
	LspDoc *d = calloc(1, sizeof *d);
	/* no $/lean/fileProgress yet; versions from 1, since a version 0 an
	   edit names is no version to Neovim (apply_text_document_edit()) */
	if (d) d->prog.ver = -1, d->ver = 1;
	if (!d || !root || !u) { free(d); free(root); free(u); return NULL; }
	Srv *s = srvs;
	/* gd into a library stays with the gopls that led there, as
	   nvim-lspconfig's root_dir has it: it has read the library already,
	   and a second one would read it again */
	int lib = def->argv == gopls_argv && go_library(abs, root);
	while (s && (s->def->argv != def->argv || s->closing || (!lib && strcmp(s->root, root)))) s = s->link;
	if (!s) {
		if (!(s = calloc(1, sizeof *s))) { free(root); free(d); free(u); return NULL; }
		s->def = def; s->root = root;
		/* as Neovim: LuaLS reads every Lua file of a folder it is told
		   of (1,983 MB beside 850 files, 242 MB alone, 1 run each) */
		s->loose = is_lua(s) && none;
		start(s);
		if (s->proc < 0 && !builtin(s)) {
			/* Neovim's message (vim/lsp/_transport.lua), shortened: Neovim
			   wraps its 148 bytes under a hit-enter prompt, our one message
			   line would cut the reason off at 80 columns (review of PR 264);
			   this one fits there with every server in the table */
			fail.n = 0;
			str_addf(&fail, "Spawning `%s` failed: not on PATH, or not executable", def->argv[0]);
			lsp_failed = fail.s;
			free(root); free(s); free(d); free(u); return NULL;
		}
		s->link = srvs; srvs = s;
	} else free(root);
	d->s = s; d->uri = u; d->t = t;
	d->link = s->docs; s->docs = d;
	open_doc(d);
	return d;
}

/* A server that is gone and has no files: off the list, freed. */
static void drop(Srv *s)
{
	Srv **q = &srvs;
	while (*q != s) q = &(*q)->link;
	*q = s->link;
	free(s->root); free(s->in.s); free(s->held.s); free(s->init.s); free(s->cmds.s); free(s);
}

void lsp_close(LspDoc *d)
{
	if (!d) return;
	Srv *s = d->s;
	if (builtin(s)) loop_timer(lint, d, -1);
	if (!d->parked) close_doc(d);
	LspDoc **p = &s->docs;
	while (*p != d) p = &(*p)->link;
	*p = d->link;
	forget(d);
	int was = G.nv;
	for (int k = G.nv; k-- > 1; )         /* VS Code drops its pins too */
		if (G.v[k].d == d) {
			vfree(&G.v[k]);
			memmove(G.v + k, G.v + k + 1, (size_t)(--G.nv - k) * sizeof *G.v);
			G.ask = G.ask == k ? -1 : G.ask - (G.ask > k);
		}
	if (G.nv && G.v->d == d) G.v->d = NULL, G.paused = 0;   /* nothing left to pause */
	if (G.nv < was) commit();             /* forget drew them still there */
	free(d->sess.s); free(d->diag.v); free(d->prog.v); free(d->done.v); free(d->tok.v); free(d->chg.s); free(d->log); free(d->uri); free(d);
	if (s->docs) return;
	/* the last file of the project: the server goes (it is freed once it
	   has exited, since the loop still calls lsp_out until then) */
	s->closing = 1;
	if (s->proc < 0) { drop(s); return; }
	o.n = 0;
	str_addf(&o, "{\"jsonrpc\":\"2.0\",\"id\":%ld,\"method\":\"shutdown\"}", s->next++);
	send(s);
	o.n = 0;
	str_lit(&o, "{\"jsonrpc\":\"2.0\",\"method\":\"exit\"}");
	send(s);
	proc_close(s->proc);
}

void lsp_edit(LspDoc *d, const Text *t, size_t pos, size_t ndel, const char *ins, size_t nins)
{
	if (!d) return;
	d->t = t;
	/* Bombus's findings are made again 400 ms after the command (chg.n
	   counts its edits): past a few edits they are dropped, not moved, as
	   moving every finding through each edit of a :%s costs edits times
	   findings (PR 214's review: 499 ms against 27 on sp_Blitz.sql) */
	if (builtin(d->s) && ++d->chg.n > EDITS) { clear(&d->diag); return; }
	shift_set(&d->diag, pos, ndel, nins);
	shift_set(&d->prog, pos, ndel, nins);
	shift_set(&d->done, pos, ndel, nins);
	shift_set(&d->tok, pos, ndel, nins);
	for (int k = 0; k < G.nv; k++)          /* a part moves as lean.nvim's pin's extmark does */
		if (G.v[k].d == d) G.v[k].pos = shift_start(G.v[k].pos, pos, ndel, nins);
	if (builtin(d->s)) return;
	Ed e = { d->ver, { 0, 0 }, { 0, 0 }, { 0, 0 } };
	where(t, pos, &e.s.l, &e.s.c);
	where(t, pos + ndel, &e.e.l, &e.e.c);
	size_t k = nins;
	while (k > 0 && ins[k - 1] != '\n') k--;
	e.i.l = e.s.l;
	for (size_t j = 0; j < k; j++) e.i.l += ins[j] == '\n';
	e.i.c = (k ? 0 : e.s.c) + lsp_u16((const unsigned char *)ins + k, nins - k);
	if (!d->log && !(d->log = malloc(LOG * sizeof *d->log))) d->nlog = LOG;   /* no log: nothing older maps */
	if (d->nlog == LOG) {                   /* full: the older half goes */
		if (d->log) memmove(d->log, d->log + LOG / 2, LOG / 2 * sizeof *d->log);
		d->nlog = d->log ? LOG / 2 : 0;
		d->floor = d->nlog ? d->log[0].v + 1 : d->ver + 1;
	}
	if (d->log) d->log[d->nlog++] = e;
	Str *c = &d->chg;
	Str keep = o;                   /* writes go to o */
	o = *c;
	if (o.n) str_lit(&o, ",");
	str_addf(&o, "{\"range\":{\"start\":{\"line\":%zu,\"character\":%zu},\"end\":{\"line\":%zu,\"character\":%zu}},\"text\":\"",
	         e.s.l, e.s.c, e.e.l, e.e.c);
	/* U+FFFD for a byte that is not UTF-8 depends on its neighbours, so
	   once the text holds one a change cannot be sent alone: from then on
	   the whole text goes (lsp_flush) ... */
	if (str_addq(&o, ins, nins)) d->bad = 1;
	str_lit(&o, "\"}");
	*c = o;
	o = keep;
	/* nor do its columns move by the edit alone (two bytes may become one
	   character), so nothing older maps across it: it is shown no more */
	if (d->bad) { d->nlog = 0; d->floor = d->ver + 1; }
}

void lsp_flush(LspDoc *d)
{
	if (!d || !d->chg.n || d->parked) return;   /* reopen() sends it all */
	d->ver++, d->at = ++tick;
	/* Bombus's extension checks 400 ms after the last change (a check
	   of a 585 KB script takes 34 ms: too long for every key) */
	if (builtin(d->s)) { d->chg.n = 0; loop_timer(lint, d, 400); return; }
	begin("textDocument/didChange");
	str_addf(&o, "{\"textDocument\":{\"uri\":\"%s\",\"version\":%ld},\"contentChanges\":[", d->uri, d->ver);
	if (d->bad) {
		str_lit(&o, "{\"text\":\"");
		put_text(d->t);
		str_lit(&o, "\"}");
	} else str_add(&o, d->chg.s, d->chg.n);
	str_lit(&o, "]}");
	d->chg.n = 0;
	end(d->s);
	tokens(d);
}

void lsp_saved(LspDoc *d)
{
	if (!d) return;
	lsp_flush(d);
	if (d->parked) return;
	if (builtin(d->s)) { loop_timer(lint, d, -1); lint(d); return; }   /* the extension's onDidSave */
	begin("textDocument/didSave");
	str_addf(&o, "{\"textDocument\":{\"uri\":\"%s\"}}", d->uri);
	end(d->s);
}

void lsp_restart(LspDoc *d)
{
	if (!d) return;
	Srv *s = d->s;
	lsp_flush(d);
	if (s->proc < 0) {
		start(s);
		for (LspDoc *e = s->docs; e; e = e->link) if (!e->parked) reopen(e);
		return;
	}
	if (d->parked) return;   /* opened again when shown */
	close_doc(d);
	reopen(d);
}

const LspDiag *lsp_diags(const LspDoc *d, int *n) { *n = d ? d->diag.n : 0; return d ? d->diag.v : NULL; }
const LspDiag *lsp_progress(const LspDoc *d, int *n) { *n = d ? d->prog.n : 0; return d ? d->prog.v : NULL; }

static int current(const LspDoc *d, long ver) { return ver == d->ver && !d->chg.n; }   /* no edit since ver */

/* --- receiving ------------------------------------------------------------- */

/* string i decoded, or number i's digits (a diagnostic's code), malloc'd;
   NULL for anything else */
static char *str(const char *m, int i)
{
	if (i < 0 || (tk[i].type != 's' && !(tk[i].type == 'p' && strchr("-0123456789", m[tk[i].a])))) return NULL;
	char *b = malloc(tk[i].z - tk[i].a + 1);
	if (b) json_str(m, tk, i, b);
	return b;
}

/* Value i's JSON text as it came (an object or array whole), NUL-ended */
static char *raw(const char *m, int i)
{
	Str s = { 0 };
	if (i >= 0) putraw(&s, m, i);
	return s.s;
}

/* Whether token i is the string (or number) w. */
static int is(const char *m, int i, const char *w)
{
	return i >= 0 && tk[i].z - tk[i].a == strlen(w) && !memcmp(m + tk[i].a, w, tk[i].z - tk[i].a);
}

static Pos pos(const char *m, int p)
{
	long l = json_int(m, tk, json_get(m, tk, p, "line")), c = json_int(m, tk, json_get(m, tk, p, "character"));
	return (Pos){ l < 0 ? (size_t)-1 : (size_t)l, c < 0 ? 0 : (size_t)c };
}

static int before(Pos a, Pos b) { return a.l < b.l || (a.l == b.l && a.c < b.c); }

/* Position p of an older version, after edit e (Neovim's extmarks, as
   lsp.h says): a start in the deleted text goes after the inserted text,
   an end to the start of the edit. */
static Pos after(Pos p, const Ed *e, int end)
{
	if (end ? !before(e->s, p) : before(p, e->s)) return p;
	if (end ? !before(e->e, p) : before(p, e->e)) return end ? e->s : e->i;
	return p.l == e->e.l ? (Pos){ e->i.l, e->i.c + (p.c - e->e.c) } : (Pos){ p.l - e->e.l + e->i.l, p.c };
}

/* Byte in d's text of position p of version v. */
static size_t byte(const LspDoc *d, Pos *p, long v, int end)
{
	for (int k = 0; k < d->nlog; k++) if (d->log[k].v >= v) *p = after(*p, &d->log[k], end);
	return lsp_byte(d->t, p->l, p->c);
}

size_t lsp_byte(const Text *t, size_t l, size_t c)
{
	if (l > text_lines(t)) return text_len(t);
	size_t a = text_line_start(t, l);
	size_t n = (l < text_lines(t) ? text_line_start(t, l + 1) - 1 : text_len(t)) - a;
	const unsigned char *b = bytes(t, a, &n);
	return a + lsp_u16_byte(b, n, c);
}

static int cmp(const void *x, const void *y)
{
	const LspDiag *a = x, *b = y;
	return (a->a > b->a) - (a->a < b->a);
}

/* open_float()'s lines for relatedInformation arr: vim.fs.basename() of
   the place's file, its start's line and UTF-16 column from 1, the
   message; NULL for none */
static char *related(const char *m, int arr)
{
	Str o = { 0 };
	for (int k = 0, e; (e = json_at(tk, arr, k)) >= 0; k++) {
		int l = json_get(m, tk, e, "location"), st = json_get(m, tk, json_get(m, tk, l, "range"), "start");
		char *u = str(m, json_get(m, tk, l, "uri")), *f = u ? lsp_fname(u) : NULL, *msg = str(m, json_get(m, tk, e, "message"));
		/* vim.uri_to_fname() keeps a URI of another scheme */
		const char *p = f ? f : u ? u : "", *b = strrchr(p, '/');
		b = b ? b + 1 : p;
		int bad = str_addf(&o, "%s%s:%ld:%ld: %s", k ? "\n" : "", b, json_int(m, tk, json_get(m, tk, st, "line")) + 1,
		                   json_int(m, tk, json_get(m, tk, st, "character")) + 1, msg ? msg : "");
		free(u); free(f); free(msg);
		if (bad) { o.n = 0; break; }
	}
	if (!o.n) str_free(&o);
	return o.n ? o.s : NULL;
}

/* A set of ranges for version ver of d from array arr: replaces v, or
   with add (Lean's incremental diagnostics) extends it.  The server goes
   through the versions in order, so nothing older than ver comes again:
   the log is pruned up to it. */
static void ranges(LspDoc *d, Set *v, long ver, const char *m, int arr, int add)
{
	if (ver < d->floor) return;
	if (!add || ver != v->ver) clear(v);
	v->ver = ver;
	int k = 0;
	while (k < d->nlog && d->log[k].v < ver) k++;
	if (k) memmove(d->log, d->log + k, (size_t)(d->nlog - k) * sizeof *d->log);
	d->nlog -= k;
	d->floor = ver;
	for (int k = 0, e; (e = json_at(tk, arr, k)) >= 0; k++) {
		int r = json_get(m, tk, e, "range");
		if (json_true(m, tk, json_get(m, tk, e, "isSilent")) != (v == &d->done)) continue;
		if (v->n == v->cap) {
			int c = v->cap ? 2 * v->cap : 16;
			LspDiag *n = realloc(v->v, (size_t)c * sizeof *n);
			if (!n) break;
			v->v = n; v->cap = c;
		}
		Pos a = pos(m, json_get(m, tk, r, "start")), z = pos(m, json_get(m, tk, r, "end"));
		int point = !before(a, z), f = json_get(m, tk, json_get(m, tk, e, "fullRange"), "end");
		LspDiag g = { byte(d, &a, ver, 0), 0, 0, (int)json_int(m, tk, json_get(m, tk, e, "severity")), 0, NULL, NULL, NULL, NULL };
		g.z = point ? g.a : byte(d, &z, ver, 1);
		/* all of it deleted since; a range past its line's end only
		   becomes a point there (LSP: a column past the end is the end) */
		if (!point && !before(a, z)) continue;
		Pos fp = pos(m, f);
		g.fz = f < 0 ? g.z : byte(d, &fp, ver, 1);
		if (g.fz < g.z) g.fz = g.z;
		if (g.sev < 1 || g.sev > 4) g.sev = 1;
		g.msg = str(m, json_get(m, tk, e, "message"));
		g.code = str(m, json_get(m, tk, e, "code"));
		g.k = v->n;
		g.rel = related(m, json_get(m, tk, e, "relatedInformation"));
		if (!d->s->def->lean) g.raw = raw(m, e);
		v->v[v->n++] = g;
	}
	if (v->n > 1) qsort(v->v, (size_t)v->n, sizeof *v->v, cmp);
	core_changed = 1;
}

/* the open document of URI u, or NULL.  A server's own spelling of it is
   ours again once decoded: gopls leaves an @ as it is (the module cache's
   path@version), where uri() writes %40 */
static LspDoc *doc_of(const char *u)
{
	LspDoc *d = NULL;
	char *f = lsp_fname(u), *own = f ? uri(f) : NULL;
	for (Srv *s = srvs; own && s && !d; s = s->link)
		for (d = s->docs; d && strcmp(d->uri, own); d = d->link) ;
	free(f); free(own);
	return d;
}

/* the one of server s that token tok of m names */
static LspDoc *doc(const Srv *s, const char *m, int tok)
{
	char *u = str(m, tok);
	LspDoc *d = u ? doc_of(u) : NULL;
	free(u);
	return d && d->s == s ? d : NULL;
}

/* The face of each token type the server named in its legend, as Neovim
   links @lsp.type.* (highlight_group.c) with Davy's catppuccin/nvim on top
   (semantic_tokens.lua clears @lsp.type.variable: the grammar knows
   variables better); a type not here keeps the grammar's face.  The
   colour of each face is the theme's. */
static void legend(Srv *s, const char *m)
{
	static const struct { const char *type; unsigned char face; } link[] = {
		{ "class", FACE_TYPE }, { "comment", FACE_COMMENT }, { "decorator", FACE_ATTRIBUTE },
		{ "enum", FACE_TYPE }, { "enumMember", FACE_CONSTANT }, { "event", FACE_TYPE },
		{ "function", FACE_FUNCTION }, { "interface", FACE_TYPE }, { "keyword", FACE_KEYWORD },
		{ "macro", FACE_CONSTANT_MACRO }, { "method", FACE_FUNCTION_METHOD }, { "modifier", FACE_KEYWORD_MODIFIER },
		{ "namespace", FACE_MODULE }, { "number", FACE_NUMBER }, { "operator", FACE_OPERATOR },
		{ "parameter", FACE_VARIABLE_PARAMETER }, { "property", FACE_PROPERTY }, { "regexp", FACE_STRING_REGEXP },
		{ "string", FACE_STRING }, { "struct", FACE_TYPE }, { "type", FACE_TYPE },
		{ "typeParameter", FACE_TYPE_DEFINITION },
	};
	int caps = json_get(m, tk, json_get(m, tk, 0, "result"), "capabilities");
	int types = json_get(m, tk, json_get(m, tk, json_get(m, tk, caps, "semanticTokensProvider"), "legend"), "tokenTypes");
	for (int i = types + 1; types >= 0 && tk[types].type == 'a' && i < tk[types].end && s->ntypes < (int)sizeof s->legend; i = tk[i].end) {
		unsigned char f = 0;
		for (size_t k = 0; k < sizeof link / sizeof *link; k++) if (is(m, i, link[k].type)) f = link[k].face;
		s->legend[s->ntypes++] = f;
	}
}

/* Tokens array arr (LSP's relative form: line and start from the last
   token's, length, type, modifiers; UTF-16 columns) as d's byte ranges.
   No data (an error): the tokens shown stay, as Neovim keeps them.  A
   line is walked once: each start from the last token's (pb, pc). */
static void decode(LspDoc *d, const char *m, int arr)
{
	if (arr < 0) return;
	clear(&d->tok);
	core_changed = 1;
	const Text *t = d->t;
	size_t l = 0, c = 0, ls = 0, n = 0, pb = 0, pc = 0, lines = text_lines(t);   /* a line past them: no bytes */
	const unsigned char *b = NULL;
	long v[5];
	for (int i = arr + 1, k = 0; i < tk[arr].end; i = tk[i].end) {
		if ((v[k++] = json_int(m, tk, i)) < 0) return;
		if (k < 5) continue;
		k = 0;
		if (v[0] || !b) {
			l += (size_t)v[0];
			c = pb = pc = 0;
			ls = text_line_start(t, l);
			n = (l + 1 < lines ? text_line_start(t, l + 1) - 1 : text_len(t)) - ls;
			b = bytes(t, ls, &n);
		}
		c += (size_t)v[1];
		if (v[3] >= d->s->ntypes || !d->s->legend[v[3]]) continue;
		if (d->tok.n == d->tok.cap) {
			int cap = d->tok.cap ? 2 * d->tok.cap : 256;
			LspDiag *g = realloc(d->tok.v, (size_t)cap * sizeof *g);
			if (!g) return;
			d->tok.v = g; d->tok.cap = cap;
		}
		pb += lsp_u16_byte(b + pb, n - pb, c - pc);
		pc = c;
		size_t a = ls + pb, z = a + lsp_u16_byte(b + pb, n - pb, (size_t)v[2]);
		d->tok.v[d->tok.n++] = (LspDiag){ a, z, z, d->s->legend[v[3]], 0, NULL, NULL, NULL, NULL };
	}
}

void lsp_faces(const Buf *b, size_t a, size_t z, unsigned char *face)
{
	syntax_faces(b->syn, a, z, face);
	const Set *v = b->lsp ? &b->lsp->tok : NULL;
	int lo = 0, hi = v ? v->n : 0;
	while (lo < hi) { int mid = (lo + hi) / 2; if (v->v[mid].z <= a) lo = mid + 1; else hi = mid; }   /* the first ending after a */
	for (int i = lo; v && i < v->n && v->v[i].a < z; i++)
		for (size_t j = v->v[i].a > a ? v->v[i].a : a; j < v->v[i].z && j < z; j++) face[j - a] = (unsigned char)v->v[i].sev;
}

static int apply(const char *m, int we, long at);
static long cmdat = -1;   /* executeCommand's tick while it runs */

/* the strings of array arr that are one byte once unescaped (clangd's
   "\"") into to, NUL-ended */
static void chars(char to[16], const char *m, int arr)
{
	char b[8];
	int n = 0;
	for (int k = 0, x; (x = json_at(tk, arr, k)) >= 0 && n < 15; k++)
		if (tk[x].type == 's' && tk[x].z - tk[x].a < sizeof b && json_str(m, tk, x, b) == 1) to[n++] = b[0];
	to[n] = 0;
}

static void handle(Srv *s, const char *m, size_t n)
{
	if (json_parse(m, n, &tk, &ntk) < 0) return;
	int id = json_get(m, tk, 0, "id"), meth = json_get(m, tk, 0, "method"), p = json_get(m, tk, 0, "params");
	if (meth >= 0 && id >= 0) {                 /* a request from the server */
		/* workspace/applyEdit (a code action's command, clangd's tweaks):
		   applied as Neovim's handler does, answered applied unless it
		   failed (refused as newer than the edits still is: its pcall saw
		   no error) */
		int ok = is(m, meth, "workspace/applyEdit") ? apply(m, json_get(m, tk, p, "edit"), cmdat) != 0 : -1;
		o.n = 0;
		str_lit(&o, "{\"jsonrpc\":\"2.0\",\"id\":");
		putraw(&o, m, id);
		/* Davy's settings (my-nvim lua/lang/lua.lua), which a .luarc.json
		   in the root overrides; the first item asked for is the section
		   Lua, the others are VS Code's own and stay unanswered */
		if (is_lua(s) && is(m, meth, "workspace/configuration"))
			str_addf(&o, ",\"result\":[{\"runtime\":{\"version\":\"LuaJIT\"},\"diagnostics\":{\"globals\":[\"vim\",\"Snacks\"]},"
			         "\"workspace\":{\"library\":%s,\"checkThirdParty\":false},\"telemetry\":{\"enable\":false}}]}", nvim_dirs.n ? nvim_dirs.s : "[]");
		else if (ok < 0) str_lit(&o, ",\"result\":null}");
		else str_addf(&o, ",\"result\":{\"applied\":%s}}", ok ? "true" : "false");
		send(s);
		/* Lean answers with what it has elaborated, then asks again, in
		   bursts when we read slowly: one request 200 ms after the last
		   (Neovim's semantic_tokens: _refresh, debounce_request) */
		if (is(m, meth, "workspace/semanticTokens/refresh")) loop_timer(retoken, s, 200);
		return;
	}
	if (meth >= 0) {
		if (lsp_tap && s->def->lean) lsp_tap(0, m, n);
		char name[64];
		if (tk[meth].type != 's' || tk[meth].z - tk[meth].a >= sizeof name) return;
		json_str(m, tk, meth, name);
		if (!strcmp(name, "textDocument/publishDiagnostics")) {
			LspDoc *d = doc(s, m, json_get(m, tk, p, "uri"));
			long v = json_int(m, tk, json_get(m, tk, p, "version"));
			/* without a version: taken as for the text sent last, as
			   Neovim does (Lean, clangd and rust-analyzer all send it) */
			for (int k = 0; d && k < 2; k++)
				ranges(d, k ? &d->done : &d->diag, v < 0 ? d->ver : v, m, json_get(m, tk, p, "diagnostics"),
				       json_true(m, tk, json_get(m, tk, p, "isIncremental")));
			if (d) gpoke(d);
		} else if (!strcmp(name, "$/lean/fileProgress")) {
			int td = json_get(m, tk, p, "textDocument");
			LspDoc *d = doc(s, m, json_get(m, tk, td, "uri"));
			long v = json_int(m, tk, json_get(m, tk, td, "version"));
			if (d && v >= 0) { ranges(d, &d->prog, v, m, json_get(m, tk, p, "processing"), 0); gpoke(d); }
		} else if (!strcmp(name, "$/progress")) {        /* lualine's lsp_status counts the tokens */
			int k = json_get(m, tk, json_get(m, tk, p, "value"), "kind");
			if (is(m, k, "begin")) s->work = (s->work < 0 ? 0 : s->work) + 1;
			else if (is(m, k, "end") && s->work > 0) s->work--;
			else return;
			core_changed = 1;
		}
		return;
	}
	long rid = json_int(m, tk, id);
	for (Raw **at = &raws, *r; (r = *at); at = &r->link)
		if (r->s == s && r->id == rid) {
			*at = r->link;
			r->fn(r->ctx, m, n);
			free(r);
			return;
		}
	if (rid == 0) {                              /* initialize answered */
		if (s->def->lean) { s->init.n = 0; str_add(&s->init, m, n); }
		legend(s, m);
		int cap = json_get(m, tk, json_get(m, tk, 0, "result"), "capabilities");
		chars(s->trig, m, json_get(m, tk, json_get(m, tk, cap, "completionProvider"), "triggerCharacters"));
		chars(s->sig, m, json_get(m, tk, json_get(m, tk, cap, "signatureHelpProvider"), "triggerCharacters"));
		int cs = json_get(m, tk, json_get(m, tk, cap, "executeCommandProvider"), "commands");
		for (int k = 0, x; (x = json_at(tk, cs, k)) >= 0; k++) {
			char *c = str(m, x);
			if (c) str_add(&s->cmds, c, strlen(c) + 1);
			free(c);
		}
		if (lsp_tap && s->def->lean) lsp_tap(0, m, n);
		s->ready = 1;
		begin("initialized");
		str_lit(&o, "{}");
		end(s);
		if (s->held.n) { proc_write(s->proc, s->held.s, s->held.n); s->held.n = 0; }
		retoken(s);
		return;
	}
	for (LspDoc *d = s->docs; d; d = d->link)
		if (d->tokid == rid) {
			d->tokid = 0;
			if (current(d, d->tokver)) decode(d, m, json_get(m, tk, json_get(m, tk, 0, "result"), "data"));
			return;
		}
}

static void dead(Srv *s)
{
	s->proc = -1;
	s->init.n = 0;
	loop_timer(retoken, s, -1);
	for (Raw **at = &raws, *r; (r = *at); )
		if (r->s == s) { *at = r->link; r->fn(r->ctx, NULL, 0); free(r); }
		else at = &r->link;
	for (LspDoc *d = s->docs; d; d = d->link) forget(d);
	if (s->closing) drop(s);
}

static void out(void *ctx, int stream, const char *b, size_t n)
{
	Srv *s = ctx;
	if (stream == 0) { dead(s); return; }
	if (stream != 1 || !n || str_add(&s->in, b, n)) return;
	for (;;) {
		char *e = strstr(s->in.s, "\r\n\r\n");   /* headers are text: no NUL before it */
		if (!e) return;
		size_t h = (size_t)(e - s->in.s) + 4, len = 0;
		int ok = 0;
		for (char *l = s->in.s; l < e; l = strstr(l, "\r\n") + 2)
			if (!strncasecmp(l, "Content-Length:", 15)) { len = strtoul(l + 15, NULL, 10); ok = 1; }
		if (!ok) { s->in.n = 0; return; }        /* not LSP: drop what came */
		if (s->in.n - h < len) return;
		handle(s, s->in.s + h, len);
		memmove(s->in.s, s->in.s + h + len, s->in.n - h - len);
		s->in.n -= h + len;
		s->in.s[s->in.n] = 0;
	}
}

const char *lsp_name(const LspDoc *d, int *work)
{
	*work = d ? d->s->work : -1;
	if (!d) return NULL;
	const char *a = d->s->def->argv[0], *b = strrchr(a, '/');
	return b ? b + 1 : a;
}

const char *lsp_uri(const LspDoc *d) { return d ? d->uri : NULL; }
const char *lsp_init(const LspDoc *d, size_t *n) { *n = d ? d->s->init.n : 0; return *n ? d->s->init.s : NULL; }

int lsp_send(const char *u, const char *method, const char *params, size_t n, LspRawFn fn, void *ctx)
{
	LspDoc *d = doc_of(u);
	Raw *r = fn ? malloc(sizeof *r) : NULL;
	if (!d || d->s->proc < 0 || (fn && !r)) { free(r); return -1; }
	lsp_flush(d);
	o.n = 0;
	str_lit(&o, "{\"jsonrpc\":\"2.0\",");
	if (r) {
		*r = (Raw){ d->s, d->s->next++, fn, ctx, raws };
		raws = r;
		str_addf(&o, "\"id\":%ld,", r->id);
	}
	str_lit(&o, "\"method\":\"");
	str_addq(&o, method, strlen(method));
	str_lit(&o, "\",\"params\":");
	str_add(&o, params, n);
	str_lit(&o, "}");
	send(d->s);
	return 0;
}

/* --- places (lsp_locs) ------------------------------------------------------- */

/* a request's caller, and the file it is about */
typedef struct {
	void *ctx;
	char *uri;
	long id, ver;   /* the request's, and the version it was sent at */
	int sort, one, hover;   /* lsp_locs': sort the places, a Location alone counts, hover 1 or signature help 2;
	                           3 workspace symbols, the last asked only, as a hover */
	int calls;              /* 1 incoming, 2 outgoing: the item asked for; -1, -2: its calls */
	long at; LspLocFn loc; LspErrFn ed; LspActionsFn ac; LspItemsFn it;
	char *first, *meta, *file;   /* the answer naming csharp:/ URI meta, and the file its source went to ("" none) */
	size_t nfirst;
} Ask;
static const Ask *sym;   /* the last workspace/symbol asked, from any file, while it waits */

static Ask *ask(const LspDoc *d, void *ctx)
{
	Ask *a = d ? calloc(1, sizeof *a) : NULL;
	if (a && !(a->uri = strdup(d->uri))) { free(a); a = NULL; }
	if (a) a->ctx = ctx;
	return a;
}

static void ask_free(Ask *a) { if (a == sym) sym = NULL; free(a->uri); free(a->first); free(a->meta); free(a->file); free(a); }

/* lsp_send's request with a's answer to fn: 0, or -1 with a freed; a
   keeps the version and the tick it was sent at */
static int asked(const char *method, LspRawFn fn, Ask *a)
{
	LspDoc *d = doc_of(a->uri);
	if (!lsp_send(a->uri, method, q.s, q.n, fn, a)) return a->id = d->s->next - 1, a->ver = d->ver, a->at = tick, 0;
	ask_free(a);
	return -1;
}

typedef struct { char *uri, *text; Pos p; size_t a, z; } Hit;
static Hit *hits;
static int nhits, caphits;

char *lsp_fname(const char *u)
{
	if (strncmp(u, "file://", 7)) return NULL;
	u += 7;
	char *f = malloc(strlen(u) + 1), *d = f;
	static const char hex[] = "0123456789ABCDEF0123456789abcdef";
	for (; f && *u && *u != '#'; u++) {
		const char *h = u[0] == '%' && u[1] && u[2] ? strchr(hex, u[1]) : NULL, *l = h ? strchr(hex, u[2]) : NULL;
		if (l) { *d++ = (char)((h - hex) % 16 * 16 + (l - hex) % 16); u += 2; }
		else *d++ = *u;
	}
	if (f) *d = 0;
	/* is_windows_file_uri() on the decoded URI: a letter and ':' after the
	   third slash, which goes */
	if (f && f[0] == '/' && isalpha((unsigned char)f[1]) && f[2] == ':') memmove(f, f + 1, strlen(f));
	return f;
}

/* A place in file uri (taken) at p (line -1: the file alone), text taken */
static void hit(char *uri, Pos p, char *text)
{
	if (nhits == caphits) {
		int c = caphits ? 2 * caphits : 16;
		Hit *h = realloc(hits, (size_t)c * sizeof *h);
		if (h) hits = h, caphits = c;
	}
	if (uri && nhits < caphits) hits[nhits++] = (Hit){ uri, text, p, 0, 0 };
	else free(uri), free(text);
}

static Pos start_of(const char *m, int range) { return pos(m, json_get(m, tk, range, "start")); }

/* symbols_to_items(): DocumentSymbol (in uri's file, its children after
   it) or SymbolInformation, as "[Kind] name in container (deprecated)" */
static void symbols(const char *m, int arr, const char *uri)
{
	static const char *const kind[] = { "File", "Module", "Namespace", "Package", "Class", "Method",
		"Property", "Field", "Constructor", "Enum", "Interface", "Function", "Variable", "Constant",
		"String", "Number", "Boolean", "Array", "Object", "Key", "Null", "EnumMember", "Struct",
		"Event", "Operator", "TypeParameter" };
	for (int k = 0, e; (e = json_at(tk, arr, k)) >= 0; k++) {
		int loc = json_get(m, tk, e, "location"), sel = json_get(m, tk, e, "selectionRange"), tags = json_get(m, tk, e, "tags");
		long kd = json_int(m, tk, json_get(m, tk, e, "kind"));
		char *name = str(m, json_get(m, tk, e, "name")), *in = str(m, json_get(m, tk, e, "containerName"));
		int dep = json_true(m, tk, json_get(m, tk, e, "deprecated"));
		for (int t = 0, x; (x = json_at(tk, tags, t)) >= 0; t++) dep |= json_int(m, tk, x) == 1;   /* SymbolTag.Deprecated */
		Str t = { 0 };
		str_addf(&t, "[%s] %s%s%s%s", kd >= 1 && kd <= 26 ? kind[kd - 1] : "Unknown", name ? name : "",
		         in ? " in " : "", in ? in : "", dep ? " (deprecated)" : "");
		free(name); free(in);
		if (loc >= 0) hit(str(m, json_get(m, tk, loc, "uri")), start_of(m, json_get(m, tk, loc, "range")), t.s);
		else if (sel >= 0) {   /* DocumentSymbol: its range's lines kept */
			int n0 = nhits, g = json_get(m, tk, e, "range");
			Pos z = pos(m, json_get(m, tk, g, "end"));
			hit(strdup(uri), start_of(m, sel), t.s);
			if (nhits > n0) hits[n0].a = start_of(m, g).l, hits[n0].z = z.l + (z.c > 0);
		}
		else free(t.s);
		symbols(m, json_get(m, tk, e, "children"), uri);
	}
}

static int hitcmp(const void *x, const void *y)
{
	const Hit *a = x, *b = y;
	int c = strcmp(a->uri, b->uri);
	return c ? c : before(a->p, b->p) ? -1 : before(b->p, a->p);
}

/* split_lines(): '\r\n' and '\r' as '\n', empty lines at either end
   dropped; with noblank, the blank lines after the description (once a line
   starts like "@param" or "@return") but one before an indented code
   block, and a blank line put before each such line.  Into o, each line
   ended by '\n'. */
static void split(Str *o, const char *m, int i, int noblank)
{
	char *v = str(m, i), *p = v ? v : "";
	size_t k = 0, a = 0;
	for (char *q = p; *q; q++) if (*q != '\r' || (q[1] != '\n' && (*q = '\n'))) p[k++] = *q;
	while (k && p[k - 1] == '\n') k--;
	while (a < k && p[a] == '\n') a++;
	int desc = 1, wasblank = 1;
	for (size_t z; a < k; a = z + 1) {
		z = a + strcspn(p + a, "\n");
		if (z > k) z = k;
		const char *l = p + a, *at = l + (*l == ' ');
		int ann = at[0] == '@' && (at[1] == 'p' || at[1] == 'r' || (at[1] && at[1] != '\n' && (at[2] == 'p' || at[2] == 'r')));
		desc &= !ann;
		if (ann && noblank && !wasblank) str_lit(o, "\n"), wasblank = 1;
		int blank = strspn(l, " \t\v\f") >= z - a;
		int code = z < k && (!strncmp(p + z + 1, "    ", 4) || p[z + 1] == '\t');   /* the next line an indented code block */
		if (desc || !noblank || !blank || code) str_add(o, l, z - a), str_lit(o, "\n"), wasblank = blank;
	}
	free(v);
}

/* convert_input_to_markdown_lines(): a MarkedString (a string, or a code
   block for {language, value}), MarkupContent's value, or a list */
static void mdlines(Str *o, const char *m, int c)
{
	int lang = json_get(m, tk, c, "language");
	if (tk[c].type == 's') split(o, m, c, 1);
	else if (tk[c].type == 'a') for (int k = 0, e; (e = json_at(tk, c, k)) >= 0; k++) mdlines(o, m, e);
	else if (json_get(m, tk, c, "kind") >= 0) split(o, m, json_get(m, tk, c, "value"), 1);
	else if (lang >= 0) {
		char *g = str(m, lang);
		str_addf(o, "```%s\n", g ? g : "");
		free(g);
		split(o, m, json_get(m, tk, c, "value"), 0);
		str_lit(o, "```\n");
	}
}

/* convert_signature_help_to_markdown_lines(): "---" before documentation
   that is not empty */
static void documented(Str *o, const char *m, int doc)
{
	int v = doc >= 0 && tk[doc].type == 'o' ? json_get(m, tk, doc, "value") : doc;
	if (doc >= 0 && !(v >= 0 && tk[v].type == 's' && tk[v].z == tk[v].a)) str_lit(o, "---\n");
	if (doc >= 0) mdlines(o, m, doc);
}

/* vim.lsp.buf.signature_help() of one answer (Neovim 0.12.6): the active
   signature as convert_signature_help_to_markdown_lines() writes it, its
   label as a code block in the file's type, "---" and its documentation,
   its active parameter's documentation, under a title when there are
   several; v->a, v->z the active parameter's bytes in the label (its
   LspSignatureActiveParameter); -1 none ("No signature help available").
   list: every signature so, from the active one on and around. */
static int signature(const LspDoc *d, const char *m, int r, LspLoc **list)
{
	int ss = json_get(m, tk, r, "signatures"), n = ss >= 0 && tk[ss].type == 'a' ? tk[ss].n : 0, w;
	if (!n) return -1;
	/* process_signature_help_results(): the active one, the first when it
	   names none there; each takes the answer's activeParameter */
	long k = json_int(m, tk, json_get(m, tk, r, "activeSignature"));
	if (k < 0 || k >= n) k = 0;
	if (!(*list = calloc((size_t)n, sizeof **list))) return -1;
	for (int i = 0; i < n; i++, k = (k + 1) % n) {
		LspLoc *v = &(*list)[i];
		int s = json_at(tk, ss, (int)k), lb = json_get(m, tk, s, "label"), doc = json_get(m, tk, s, "documentation");
		int ps = json_get(m, tk, s, "parameters"), np = ps >= 0 && tk[ps].type == 'a' ? tk[ps].n : 0;
		long ap = json_int(m, tk, json_get(m, tk, s, "activeParameter"));
		if (ap < 0) ap = json_int(m, tk, json_get(m, tk, r, "activeParameter"));
		Str o = { 0 };
		/* signature_help(): a title line over several (no 'winborder') */
		if (n > 1) str_addf(&o, "# Signature Help: %s (%ld/%d) (<C-s> to cycle)\n", lsp_name(d, &w), k + 1, n);
		str_addf(&o, "```%s\n", d->s->def->ft);
		size_t at = o.n;
		split(&o, m, lb, 0);
		str_lit(&o, "```\n");
		documented(&o, m, doc);   /* the active parameter's documentation after it */
		*v = (LspLoc){ NULL, NULL, 1, 0, 0, 0 };
		if (ap >= 0 && ap < np) {
			int p = json_at(tk, ps, (int)ap), pl = json_get(m, tk, p, "label"), pd = json_get(m, tk, p, "documentation");
			long a = -1, z = -1;
			if (pl >= 0 && tk[pl].type == 'a') a = json_int(m, tk, json_at(tk, pl, 0)), z = json_int(m, tk, json_at(tk, pl, 1));
			else {
				/* the labels in turn, from the first trigger character found */
				char *t = str(m, lb), *f = t;
				for (const char *c = d->s->sig; t && *c; c++) {
					char *x = strchr(t, *c);
					if (x && (f == t || x < f)) f = x;   /* Neovim's test, the label's start being "none yet" */
				}
				for (int j = 0; f && j <= ap; j++) {
					char *pt = str(m, json_get(m, tk, json_at(tk, ps, j), "label"));
					f = pt ? strstr(f, pt) : NULL;
					if (f && j == ap) a = f - t, z = a + (long)strlen(pt);
					if (f) f += strlen(pt) + (f[strlen(pt)] != 0);
					free(pt);
				}
				free(t);
			}
			if (pd >= 0) mdlines(&o, m, pd);
			/* get_pos_from_offset() finds no line for offset 0 */
			if (a > 0 && a <= z) v->a = at + (size_t)a, v->z = at + (size_t)z;
		}
		v->text = o.s;
	}
	return n;
}

/* vim.lsp.buf.hover()'s answer in v: -2 none once the text changed
   (ctx_is_valid()) or a later hover cancelled it, -1 none ("No information available"), 0 empty ("Empty
   hover response"), 1 its lines (Markdown, or plain text) */
static int hover(const Ask *w, const char *m, int r, LspLoc **v)
{
	LspDoc *d = doc_of(w->uri);
	if (!d || d->hovid != w->id) return -2;
	d->hovid = 0;
	if (!current(d, w->ver)) return -2;
	if (w->hover == 2) return signature(d, m, r, v);
	int c = r >= 0 ? json_get(m, tk, r, "contents") : -1, e = c >= 0 && tk[c].type == 'a' ? json_at(tk, c, 0) : -1;
	if (c < 0) return -1;
	/* valid: the first value (MarkupContent's, MarkedString[]'s) not empty */
	int x = tk[c].type == 's' ? c : json_get(m, tk, c, "value");
	if (x < 0 && e >= 0) x = tk[e].type == 's' ? e : json_get(m, tk, e, "value");
	if (x < 0 || tk[x].type != 's' || tk[x].z == tk[x].a) return 0;
	/* plain text as it is (vim.split()); the float drops its empty lines
	   at either end */
	int plain = is(m, json_get(m, tk, c, "kind"), "plaintext");
	Str o = { 0 };
	if (plain) o.s = str(m, x);
	else mdlines(&o, m, c), str_lit(&o, "");
	if (!(*v = malloc(sizeof **v))) { free(o.s); return -1; }
	**v = (LspLoc){ NULL, o.s, !plain, 0, 0, 0 };
	return 1;
}

/* an error answer as Neovim's handlers say it: the server's name, the
   code, the message; NULL when m holds none */
static char *failed(const char *m, const char *uri)
{
	int e = json_get(m, tk, 0, "error"), c = json_get(m, tk, e, "code"), wk;
	if (e < 0) return NULL;
	Str t = { 0 };
	char *s = str(m, json_get(m, tk, e, "message"));
	const char *name = lsp_name(doc_of(uri), &wk);
	str_addf(&t, "%s: %.*s: %s", name ? name : "", c < 0 ? 0 : (int)(tk[c].z - tk[c].a), c < 0 ? "" : m + tk[c].a, s ? s : "");
	free(s);
	return t.s;
}

static void located(void *ctx, const char *m, size_t n);

/* csharp/metadata's answer for w->meta: its source as
   stdpath("state")/csharp/<assembly>/<symbol>.cs, then the first answer
   read again */
static void decompiled(void *ctx, const char *m, size_t n)
{
	Ask *w = ctx;
	int r = m && json_parse(m, n, &tk, &ntk) >= 0 ? json_get(m, tk, 0, "result") : -1;
	char *as = str(m, json_get(m, tk, r, "assemblyName")), *sy = str(m, json_get(m, tk, r, "symbolName")), *src = str(m, json_get(m, tk, r, "source"));
	char f[PATH_MAX] = "", name[600];
	FILE *o = NULL;
	/* the names come from an assembly's metadata, a package's too: one holding a separator, or an assembly named "..", would be
	   a file outside the folder (a symbol's ".." is the file "...cs") */
	if (as && sy && src && !strpbrk(as, "/\\") && !strpbrk(sy, "/\\") && strcmp(as, "..") && snprintf(name, sizeof name, "/csharp/%.250s/%.250s.cs", as, sy) > 0) {
		file_stdpath(f, sizeof f, 1, name);
		file_mkdirs(f);
		o = fopen(f, "wb");
	}
	if (!o || fputs(src, o) < 0) *f = 0;
	if (o && fclose(o)) *f = 0;
	w->file = strdup(f);
	free(as); free(sy); free(src);
	if (w->file) located(w, w->first, w->nfirst);
	else w->loc(w->ctx, NULL, -1), ask_free(w);
}

static void located(void *ctx, const char *m, size_t n)
{
	Ask *w = ctx;
	int ok = m && json_parse(m, n, &tk, &ntk) >= 0, r = ok ? json_get(m, tk, 0, "result") : -1, nv = -1;
	LspLoc *v = NULL, err = { 0 };
	nhits = 0;
	if (w->hover == 3) {
		LspDoc *d = doc_of(w->uri);
		if (!d || d->hovid != w->id || w != sym) { ask_free(w); return; }   /* (sym: asked in another file since) */
		d->hovid = 0;
	} else if (w->hover) {
		int k = hover(w, m, r, &v);
		if (k > -2) w->loc(w->ctx, v, k);
		for (int i = 0; i < k; i++) free(v[i].text);
		free(v);
		ask_free(w);
		return;
	}
	if (w->calls > 0) {
		/* vim.lsp.buf's hierarchy(): the item's calls; of several items
		   (Neovim's vim.ui.select()) the first, as clangd names one */
		int it = r >= 0 && tk[r].type == 'a' ? json_at(tk, r, 0) : -1;
		if (it < 0) w->loc(w->ctx, &(LspLoc){ .text = "No item resolved" }, -1), ask_free(w);
		else {
			q.n = 0;
			str_lit(&q, "{\"item\":"); putraw(&q, m, it); str_lit(&q, "}");
			w->calls = -w->calls;
			asked(w->calls == -1 ? "callHierarchy/incomingCalls" : "callHierarchy/outgoingCalls", located, w);
		}
		return;
	}
	if (ok && r < 0) err.text = failed(m, w->uri);
	if (w->calls && r >= 0 && tk[r].type != 'a') { ask_free(w); return; }   /* no list for none */
	if (r >= 0) {
		/* a Location, Location[], LocationLink[], a symbol list, or
		   switchSourceHeader's URI */
		int one = tk[r].type == 'o', e0 = one ? r : json_at(tk, r, 0), sym = e0 >= 0 && json_get(m, tk, e0, "name") >= 0;
		if (w->calls)   /* make_call_hierarchy_handler(): each range named by its function, the caller's file or this */
			for (int k = 0, c; (c = json_at(tk, r, k)) >= 0; k++) {
				int f = json_get(m, tk, c, w->calls == -1 ? "from" : "to"), g = json_get(m, tk, c, "fromRanges");
				for (int j = 0, x; (x = json_at(tk, g, j)) >= 0; j++)
					hit(w->calls == -1 ? str(m, json_get(m, tk, f, "uri")) : strdup(w->uri), start_of(m, x), str(m, json_get(m, tk, f, "name")));
			}
		else if (tk[r].type == 's') hit(str(m, r), (Pos){ (size_t)-1, 0 }, NULL);
		else if (sym) symbols(m, r, w->uri);
		/* a Location alone: none for references (vim.lsp.buf.references()
		   takes a list) */
		else for (int k = 0, e; (e = one ? (k || !w->one ? -1 : r) : json_at(tk, r, k)) >= 0; k++) {
			int u = json_get(m, tk, e, "uri"), g = json_get(m, tk, e, "range");
			if (u < 0) u = json_get(m, tk, e, "targetUri"), g = json_get(m, tk, e, "targetSelectionRange");
			if (u >= 0 && g >= 0) hit(str(m, u), start_of(m, g), NULL);
		}
		/* locations_to_items(): by URI, then position; symbols as given,
		   and a tag's (vim.lsp.tagfunc's) */
		if (!sym && w->sort && nhits > 1) qsort(hits, (size_t)nhits, sizeof *hits, hitcmp);
		/* framework code (csharp-ls's csharp:/ URIs): the first such
		   file's decompiled source, from csharp/metadata, written to the
		   state directory, then its places named in that file
		   (csharpls-extended-lsp.nvim shows it in a buffer of the URI's
		   name); the others none */
		for (int i = 0; i < nhits && !w->calls; i++) {
			if (strncmp(hits[i].uri, "csharp:/", 8)) continue;
			if (w->file) {
				if (*w->file && !strcmp(hits[i].uri, w->meta)) free(hits[i].uri), hits[i].uri = uri(w->file);
				continue;
			}
			if (!(w->meta = strdup(hits[i].uri)) || !(w->first = malloc(n))) break;
			memcpy(w->first, m, n), w->nfirst = n;
			for (int k = 0; k < nhits; k++) free(hits[k].uri), free(hits[k].text);
			q.n = 0;
			str_lit(&q, "{\"textDocument\":{\"uri\":\""); str_addq(&q, w->meta, strlen(w->meta)); str_lit(&q, "\"}}");
			LspLocFn fn = w->loc;
			void *c = w->ctx;
			if (asked("csharp/metadata", decompiled, w)) fn(c, NULL, -1);   /* the server is gone, and asked() freed w */
			return;
		}
		v = calloc((size_t)nhits + 1, sizeof *v);
		nv = v ? 0 : -1;
	}
	/* each file read once (get_lines()): an open document's text, else the
	   file as saved */
	char *data = NULL, *at = NULL;
	size_t dn = 0;
	const LspDoc *d = NULL;
	for (int i = 0; v && i < nhits; i++) {
		Hit *h = &hits[i];
		char *f = lsp_fname(h->uri);
		if (!f) { free(h->text); free(h->uri); continue; }
		/* a call's column is the server's, taken as the byte */
		if (w->calls) { v[nv++] = (LspLoc){ f, h->text, h->p.l, h->p.c, 0, 0 }; free(h->uri); continue; }
		if (!at || strcmp(at, h->uri)) {
			free(data); data = NULL; dn = 0;
			d = doc_of(h->uri);
			FileId id;
			if (!d && file_load(f, &data, &dn, &id)) data = NULL, dn = 0;
		}
		free(at);
		at = h->uri;
		LspLoc *l = &v[nv++];
		*l = (LspLoc){ f, h->text, h->p.l, 0, h->a, h->z };
		if (h->p.l == (size_t)-1) continue;
		const unsigned char *b = (const unsigned char *)"";
		size_t len = 0;
		if (d && h->p.l < text_lines(d->t)) {
			size_t a = text_line_start(d->t, h->p.l);
			len = text_line_start(d->t, h->p.l + 1) - 1 - a;
			b = bytes(d->t, a, &len);
		} else if (dn) {   /* a file not open, read (unreadable: no text) */
			size_t a = 0;
			for (size_t k = 0; k < h->p.l && a < dn; k++) { char *e = memchr(data + a, '\n', dn - a); a = e ? (size_t)(e - data) + 1 : dn; }
			char *e = a < dn ? memchr(data + a, '\n', dn - a) : NULL;
			b = (const unsigned char *)data + a;
			len = (e ? (size_t)(e - data) : dn) - a;
		}
		/* str_byteindex(..., false): a unit inside a character is its end */
		l->col = lsp_u16_byte(b, len, h->p.c);
		if (l->col < len && lsp_u16(b, l->col) != h->p.c) l->col = lsp_u16_byte(b, len, h->p.c + 1);
		if (!l->text && (l->text = malloc(len + 1))) { memcpy(l->text, b, len); l->text[len] = 0; }
	}
	free(at); free(data);
	if (!v) for (int i = 0; i < nhits; i++) { free(hits[i].uri); free(hits[i].text); }
	w->loc(w->ctx, err.text ? &err : v, nv);
	for (int i = 0; i < nv; i++) { free(v[i].path); free(v[i].text); }
	free(v); free(err.text); ask_free(w);
}

int lsp_locs(LspDoc *d, const char *method, size_t pos, int tag, LspLocFn fn, void *ctx)
{
	Ask *w = ask(d, ctx);
	if (!w) return -1;
	w->calls = !strncmp(method, "callHierarchy/", 14) ? 1 + (method[14] == 'o') : 0;
	w->loc = fn; w->sort = !tag && !w->calls;
	w->one = strcmp(method, "textDocument/references") != 0;
	w->hover = !strcmp(method, "textDocument/hover") ? 1 : !strcmp(method, "textDocument/signatureHelp") ? 2 : 0;
	q.n = 0;
	if (!strcmp(method, "textDocument/switchSourceHeader")) str_addf(&q, "{\"uri\":\"%s\"}", d->uri);
	else {
		str_addf(&q, "{\"textDocument\":{\"uri\":\"%s\"}", d->uri);
		if (strcmp(method, "textDocument/documentSymbol")) { str_lit(&q, ",\"position\":"); putpos(&q, d->t, pos); }
		if (!strcmp(method, "textDocument/references")) str_lit(&q, ",\"context\":{\"includeDeclaration\":true}");
		str_lit(&q, "}");
	}
	/* DESIGN.md: a new hover cancels the last, whose reply is dropped */
	if (w->hover) cancel(d, &d->hovid);
	if (asked(w->calls ? "textDocument/prepareCallHierarchy" : method, located, w)) return -1;
	if (w->hover) d->hovid = w->id;
	return 0;
}

int lsp_symbols(LspDoc *d, const char *query, LspLocFn fn, void *ctx)
{
	Ask *w = ask(d, ctx);
	if (!w) return -1;
	w->loc = fn; w->hover = 3;
	q.n = 0;
	str_lit(&q, "{\"query\":\""); str_addq(&q, query, strlen(query)); str_lit(&q, "\"}");
	cancel(d, &d->hovid);
	if (asked("workspace/symbol", located, w)) return -1;
	d->hovid = w->id, sym = w;
	return 0;
}

/* --- edits: rename, code actions, completion ------------------------------- */

/* the edits of the answer being read */
static LspEdit *eds;
static int neds, capeds;

static void edits_free(void)
{
	for (int i = 0; i < neds; i++) free(eds[i].path), free(eds[i].text);
	neds = 0;
}

/* TextEdit e of m in file f (copied) */
static void edit_add(const char *f, const char *m, int e)
{
	if (neds == capeds) {
		int c = capeds ? 2 * capeds : 16;
		LspEdit *v = realloc(eds, (size_t)c * sizeof *v);
		if (!v) return;
		eds = v; capeds = c;
	}
	int r = json_get(m, tk, e, "range");
	Pos a = start_of(m, r), z = pos(m, json_get(m, tk, r, "end"));
	char *t = str(m, json_get(m, tk, e, "newText")), *p = strdup(f);
	if (t && p && a.l != (size_t)-1 && z.l != (size_t)-1) eds[neds++] = (LspEdit){ p, t, a.l, a.c, z.l, z.c };
	else free(t), free(p);
}

/* the TextEdits of array arr in the file of uri token u, made for its
   version named (0: not named; then at, the tick when all was asked, -1
   not asked).  Its URI instead when it is open and changed since
   (LspEdits.tla; vim.lsp.util's "newer than edits") */
static const char *edits_of(const char *m, int u, int arr, long named, long at)
{
	char *s = str(m, u), *f = s ? lsp_fname(s) : NULL;
	LspDoc *d = s ? doc_of(s) : NULL;
	const char *r = d && (named > 0 ? !current(d, named) : at >= 0 && (d->at > at || d->chg.n)) ? d->uri : NULL;
	for (int k = 0, e; !r && f && (e = json_at(tk, arr, k)) >= 0; k++) edit_add(f, m, e);
	free(s); free(f);
	return r;
}

/* A WorkspaceEdit's text edits into eds, as apply_workspace_edit() takes
   them: documentChanges' TextDocumentEdits when it has them (a file
   created, renamed or deleted there is not done: no resourceOperations
   are offered), else changes, file by file.  NULL, or the URI of a file
   that changed since (edits_of) */
static const char *wsedit(const char *m, int we, long at)
{
	int dc = json_get(m, tk, we, "documentChanges"), ch = json_get(m, tk, we, "changes");
	const char *r = NULL, *s;
	edits_free();
	for (int k = 0, x; (x = json_at(tk, dc, k)) >= 0; k++) {
		int td = json_get(m, tk, x, "textDocument"), v = json_get(m, tk, td, "version");
		if ((s = edits_of(m, json_get(m, tk, td, "uri"), json_get(m, tk, x, "edits"), v >= 0 && tk[v].type == 'p' ? json_int(m, tk, v) : 0, at))) r = s;
	}
	if (dc < 0 && ch >= 0 && tk[ch].type == 'o')
		for (int u = ch + 1; u < tk[ch].end; u = tk[tk[u].end].end) if ((s = edits_of(m, u, tk[u].end, 0, at))) r = s;
	return r;
}

/* WorkspaceEdit we of m through lsp_apply, asked at tick at (-1: not
   asked): 1 applied (also when it holds no edits), 0 not, -1 none of it
   (a file changed since; lsp_apply was told): apply_workspace_edit()
   leaves only that file out, Davy wants all or none (2026-12-23) */
static int apply(const char *m, int we, long at)
{
	const char *u = wsedit(m, we, at);
	int ok = u || !neds || (lsp_apply && !lsp_apply(eds, neds));
	edits_free();
	if (u && lsp_apply) lsp_apply(&(LspEdit){ .text = (char *)u }, -1);
	return u ? -1 : ok;
}

/* the answer's result, its parse in tk; *err the error it holds (NULL:
   none) */
static int result(const char *m, size_t n, const Ask *a, char **err)
{
	int ok = m && json_parse(m, n, &tk, &ntk) >= 0;
	*err = ok ? failed(m, a->uri) : NULL;
	return ok ? json_get(m, tk, 0, "result") : -1;
}

static void renamed(void *ctx, const char *m, size_t n)
{
	Ask *a = ctx;
	char *err;
	int r = result(m, n, a, &err);
	if (r >= 0 && tk[r].type == 'o') apply(m, r, a->at);
	else a->ed(a->ctx, err ? err : "");
	free(err); ask_free(a);
}

int lsp_rename(LspDoc *d, size_t pos, const char *name, LspErrFn fn, void *ctx)
{
	Ask *a = ask(d, ctx);
	if (!a) return -1;
	a->ed = fn;
	q.n = 0;
	str_addf(&q, "{\"textDocument\":{\"uri\":\"%s\"},\"position\":", d->uri);
	putpos(&q, d->t, pos);
	str_lit(&q, ",\"newName\":\"");
	str_addq(&q, name, strlen(name));
	str_lit(&q, "\"}");
	return asked("textDocument/rename", renamed, a);
}

/* the last code actions' answer (its result, as JSON), their file and
   the tick they were asked at */
static Str acts;
static char *actsuri;
static long actsat;

static void acted(void *ctx, const char *m, size_t n)
{
	Ask *a = ctx;
	char *err;
	int r = result(m, n, a, &err), k = 0;
	acts.n = 0;
	free(actsuri);
	actsuri = a->uri;
	actsat = a->at;
	a->uri = NULL;
	if (r >= 0 && tk[r].type == 'a') putraw(&acts, m, r);
	const char **t = calloc(r >= 0 && tk[r].type == 'a' ? (size_t)tk[r].n + 1 : 1, sizeof *t);
	/* format_item(): line breaks shown as \r\n and \n, " (disabled)" */
	for (int x; t && (x = json_at(tk, r, k)) >= 0; k++) {
		char *s = str(m, json_get(m, tk, x, "title"));
		Str f = { 0 };
		for (const char *c = s ? s : ""; *c; c++)
			if (*c == '\r' && c[1] == '\n') str_lit(&f, "\\r\\n"), c++;
			else if (*c == '\n') str_lit(&f, "\\n");
			else str_add(&f, c, 1);
		if (json_get(m, tk, x, "disabled") >= 0) str_lit(&f, " (disabled)");
		str_add(&f, "", 0);
		t[k] = f.s ? f.s : strdup("");
		free(s);
	}
	a->ac(a->ctx, t, k);   /* an error answer is none (on_code_action_results()) */
	for (int i = 0; t && i < k; i++) free((char *)t[i]);
	free(t); free(err); ask_free(a);
}

int lsp_actions(LspDoc *d, size_t at, size_t a, size_t z, LspActionsFn fn, void *ctx)
{
	Ask *k = ask(d, ctx);
	if (!k) return -1;
	k->ac = fn;
	q.n = 0;
	str_addf(&q, "{\"textDocument\":{\"uri\":\"%s\"},\"range\":{\"start\":", d->uri);
	putpos(&q, d->t, a);
	str_lit(&q, ",\"end\":");
	putpos(&q, d->t, z);
	/* code_action()'s: vim.diagnostic.get() on the cursor's line, without
	   a selection those that hold the cursor (diagnostic_contains_cursor()),
	   in the server's order, as it sent them */
	str_lit(&q, "},\"context\":{\"diagnostics\":[");
	size_t l = text_line_of(d->t, at);
	for (int last = -1, c = 0;; c++) {
		const LspDiag *g = NULL;
		for (int i = 0; i < d->diag.n; i++) {
			const LspDiag *x = &d->diag.v[i];
			if (x->k > last && (!g || x->k < g->k) && x->raw && text_line_of(d->t, x->a) <= l && l <= text_line_of(d->t, x->z) && (a < z || (x->a == x->z ? at == x->a : x->a <= at && at < x->z))) g = x;
		}
		if (!g) break;
		last = g->k;
		if (c) str_lit(&q, ",");
		str_addz(&q, g->raw);
	}
	str_lit(&q, "],\"triggerKind\":1}}");
	return asked("textDocument/codeAction", acted, k);
}

/* the command answered: a later applyEdit was not asked for */
static void ran(void *ctx, const char *m, size_t n)
{
	Ask *a = ctx;
	char *err;
	result(m, n, a, &err);
	if (err) a->ed(a->ctx, err);
	free(err); ask_free(a);
	cmdat = -1;
}

/* the CodeAction's edit, then its command; an element that is a Command
   itself is run (Neovim's on_code_action_results(), Client:exec_cmd()) */
static Str said, once;
static int in(const Str *set, const char *s)   /* set: strings after each other, each with its NUL */
{
	for (size_t k = 0; k < set->n; k += strlen(set->s + k) + 1) if (!strcmp(set->s + k, s)) return 1;
	return 0;
}
const char *lsp_action(int i, LspErrFn fn, void *ctx)
{
	int x = acts.n && json_parse(acts.s, acts.n, &tk, &ntk) >= 0 ? json_at(tk, 0, i) : -1;
	if (x < 0) return "Code action failed";
	const char *m = acts.s;
	int c = json_get(m, tk, x, "command"), e = json_get(m, tk, x, "edit"), off = json_get(m, tk, x, "disabled");
	if (c >= 0 && tk[c].type == 's') c = x;
	char *why = off >= 0 && !(c == x) ? str(m, json_get(m, tk, off, "reason")) : NULL, *name = c >= 0 ? str(m, json_get(m, tk, c, "command")) : NULL;
	said.n = 0;
	if (why) str_addz(&said, why);
	/* a command the server does not list: vim.notify_once()'s warning */
	const Srv *s = doc_of(actsuri)->s;
	int unknown = !why && name && !in(&s->cmds, name);
	if (unknown) {   /* not run; said once (vim.notify_once()) */
		str_addf(&said, "Language server `%s` does not support command `%s`. This command may require a client extension.", lsp_name(doc_of(actsuri), &(int){ 0 }), name);
		if (in(&once, said.s)) said.s[said.n = 0] = 0;
		else str_add(&once, said.s, said.n + 1);
	}
	free(why); free(name);
	if (said.n && off >= 0 && c != x) return said.s;   /* disabled: nothing done */
	/* the command's params first: applying the edit may parse again */
	q.n = 0;
	if (c >= 0) {
		str_lit(&q, "{\"command\":");
		putraw(&q, m, json_get(m, tk, c, "command"));
		int args = json_get(m, tk, c, "arguments");
		if (args >= 0) str_lit(&q, ",\"arguments\":"), putraw(&q, m, args);
		str_lit(&q, "}");
	}
	int ok = e < 0 ? 1 : apply(m, e, actsat);
	if (!ok) return "Code action failed";
	if (c < 0) return NULL;   /* refused or not, the command runs (apply_action()) */
	if (unknown) return said.s;
	Ask *a = ask(doc_of(actsuri), ctx);
	if (a) a->ed = fn;
	if (!a || asked("workspace/executeCommand", ran, a)) return "Code action failed";
	cmdat = tick;
	return NULL;
}

int lsp_trigger(const LspDoc *d, int c) { return d && c > 0 && c < 128 && strchr(d->s->trig, c); }

/* CompletionItemKind's names, as cmp shows them */
static const char *const kinds[] = { "Text", "Method", "Function", "Constructor", "Field", "Variable", "Class", "Interface",
	"Module", "Property", "Unit", "Value", "Enum", "Keyword", "Snippet", "Color", "File", "Reference", "Folder", "EnumMember",
	"Constant", "Struct", "Event", "Operator", "TypeParameter" };

/* the last answer's items, kept until the next (lsp.h) */
static LspItem *items;
static int nitems;

static void items_free(void)
{
	for (int i = 0; i < nitems; i++) {
		for (int k = 0; k < items[i].nedits; k++) free(items[i].edits[k].path), free(items[i].edits[k].text);
		free(items[i].word); free(items[i].menu); free(items[i].insert); free(items[i].info); free(items[i].sort); free(items[i].edits);
	}
	free(items);
	items = NULL;
	nitems = 0;
}

static void completed(void *ctx, const char *m, size_t n)
{
	Ask *a = ctx;
	LspDoc *d = doc_of(a->uri);
	char *err;
	int r = result(m, n, a, &err), arr = r >= 0 && tk[r].type == 'o' ? json_get(m, tk, r, "items") : r;
	int inc = !!err || json_true(m, tk, json_get(m, tk, r, "isIncomplete")), cnt = arr >= 0 && tk[arr].type == 'a' ? tk[arr].n : 0;
	free(err);
	/* cancelled, or a later one was answered first */
	if (!d || !d->compid || a->id < d->compid) { ask_free(a); return; }
	if (r < 0) { a->it(a->ctx, NULL, -1, inc); ask_free(a); return; }   /* an older answer may still come */
	d->compid = a->id;
	items_free();
	char *f = lsp_fname(d->uri);   /* the edits' file, as lsp_apply takes them */
	items = calloc((size_t)cnt + 1, sizeof *items);
	for (int k = 0, x; items && (x = json_at(tk, arr, k)) >= 0; k++) {
		LspItem *it = &items[nitems];
		int te = json_get(m, tk, x, "textEdit"), add = json_get(m, tk, x, "additionalTextEdits");
		long kd = json_int(m, tk, json_get(m, tk, x, "kind"));
		char *label = str(m, json_get(m, tk, x, "label")), *l = label;
		it->word = str(m, json_get(m, tk, x, "filterText"));
		if (!it->word && label) it->word = strdup(label);
		int st = json_get(m, tk, x, "sortText");
		it->sort = str(m, st >= 0 && tk[st].z > tk[st].a ? st : json_get(m, tk, x, "label"));
		/* clangd's detailed label holds the signature after the name, its
		   decorator (•, an #include it will add) and indent before it */
		while (l && (*l == ' ' || !strncmp(l, "\xE2\x80\xA2", 3))) l += *l == ' ' ? 1 : 3;
		it->menu = str(m, json_get(m, tk, x, "detail"));
		if (l && it->word && strcmp(l, it->word)) free(it->menu), it->menu = strdup(l);
		it->kind = kd >= 1 && kd <= 25 ? kinds[kd - 1] : NULL;
		it->snippet = json_int(m, tk, json_get(m, tk, x, "insertTextFormat")) == 2;
		it->insert = str(m, te >= 0 ? json_get(m, tk, te, "newText") : json_get(m, tk, x, "insertText"));
		if (!it->insert && label) it->insert = strdup(label);
		/* C's type before the name, as declared; another server's detail below */
		char *det = str(m, json_get(m, tk, x, "detail"));
		const char *t = det ? det : "", *lang = d->s->def->lang;
		int c = det && (!strcmp(lang, "c") || !strcmp(lang, "cpp"));
		Str o = { 0 };
		str_addf(&o, "```%s\n%s%s%s%s%s\n```\n", d->s->def->ft, c ? t : "", c ? " " : "", l ? l : "", c || !det ? "" : "\n", c ? "" : t);
		documented(&o, m, json_get(m, tk, x, "documentation"));
		it->info = o.s;
		free(det); free(label);
		if (!it->word || !it->insert || !it->sort) { free(it->word); free(it->menu); free(it->insert); free(it->info); free(it->sort); continue; }
		neds = 0;
		if ((it->range = te >= 0 && f)) edit_add(f, m, te);
		for (int j = 0, e; f && (e = json_at(tk, add, j)) >= 0; j++) edit_add(f, m, e);
		if (neds && (it->edits = malloc((size_t)neds * sizeof *eds))) memcpy(it->edits, eds, (size_t)neds * sizeof *eds), it->nedits = neds;
		else edits_free();
		neds = 0;   /* the item owns them now */
		nitems++;
	}
	free(f);
	a->it(a->ctx, items, nitems, inc);
	ask_free(a);
}

/* A key's gap is shorter than clangd's answer (100 ms and more behind heavy
   headers): cancelling at each key, as VS Code does while a list is
   incomplete, showed none until the typing stopped, and clangd finishes
   what it began.  Two out at once: measured, one waits longer for the list
   that holds the name, more gained nothing (DESIGN.md, New approaches). */
enum { COMPS = 2 };
int lsp_complete(LspDoc *d, size_t pos, int trig, int more, LspItemsFn fn, void *ctx)
{
	int out = 0;
	for (Raw *r = raws; d && d->compid && r; r = r->link)
		if (r->fn == completed && r->id >= d->compid && !strcmp(((Ask *)r->ctx)->uri, d->uri)) {   /* still wanted */
			long id = r->id;
			if (more) out++; else cancel(d, &id);
		}
	if (out >= COMPS) return 1;
	if (!fn) return d ? d->compid = 0 : 0;
	Ask *a = ask(d, ctx);
	if (!a) return -1;
	a->it = fn;
	q.n = 0;
	str_addf(&q, "{\"textDocument\":{\"uri\":\"%s\"},\"position\":", d->uri);
	putpos(&q, d->t, pos);
	/* cmp's context: invoked, or by the trigger character typed */
	if (trig) {
		char c = (char)trig;
		str_lit(&q, ",\"context\":{\"triggerKind\":2,\"triggerCharacter\":\"");
		str_addq(&q, &c, 1);
		str_lit(&q, "\"}}");
	} else str_lit(&q, ",\"context\":{\"triggerKind\":1}}");
	if (asked("textDocument/completion", completed, a)) return -1;
	if (!more || !d->compid) d->compid = a->id;
	return 0;
}

/* --- the goals window (lean.nvim's infoview as text, lsp.h) ---------------- */

static void put(Out *o, const char *p, size_t n, unsigned char f)
{
	str_add(&o->t, p, n);
	while (n--) str_add(&o->f, (const char *)&f, 1);
}

static void putz(Out *o, const char *p, unsigned char f) { put(o, p, strlen(p), f); }

static void putj(Out *o, const char *m, int i, unsigned char f)
{
	char *s = str(m, i);
	if (s) putz(o, s, f);
	free(s);
}

/* blocks are one blank line apart (lean.nvim's Element:concat) */
static void block(Out *o) { if (o->t.n) put(o, "\n\n", 2, FACE_NONE); }

static void range(Out *o, const Text *t, size_t a, size_t z, const char *fmt, unsigned char f)
{
	size_t l, c, k, d;
	where(t, a, &l, &c);
	where(t, z, &k, &d);
	q.n = 0;
	str_addf(&q, fmt, l + 1, c + 1, k + 1, d + 1);    /* std.lsp's range_to_string */
	put(o, q.s, q.n, f);
}

/* Lean's TaggedText, with lean.nvim's colours for its diff marks */
static void tagged(Out *o, const char *m, int t, unsigned char f)
{
	static const char *const tag[] = { "wasChanged", "willChange", "wasInserted", "willInsert", "wasDeleted", "willDelete" };
	static const unsigned char face[] = { FACE_DIFF_DELTA, FACE_DIFF_MINUS, FACE_DIFF_PLUS, FACE_DIFF_PLUS, FACE_DIFF_MINUS, FACE_DIFF_MINUS };
	int x;
	if ((x = json_get(m, tk, t, "text")) >= 0) putj(o, m, x, f);
	else if ((x = json_get(m, tk, t, "append")) >= 0)
		for (int k = 0, y; (y = json_at(tk, x, k)) >= 0; k++) tagged(o, m, y, f);
	else if ((x = json_get(m, tk, t, "tag")) >= 0) {
		int s = json_get(m, tk, json_at(tk, x, 0), "diffStatus");
		for (int k = 0; k < 6; k++) if (is(m, s, tag[k])) f = face[k];
		tagged(o, m, json_at(tk, x, 1), f);
	}
}

static unsigned char marked(const char *m, int g, unsigned char f)
{
	return json_true(m, tk, json_get(m, tk, g, "isInserted")) ? FACE_DIFF_PLUS
	     : json_true(m, tk, json_get(m, tk, g, "isRemoved")) ? FACE_DIFF_MINUS : f;
}

/* An InteractiveGoal as lean.nvim's interactive_goal.Goal draws it */
static void goal(Out *o, const char *m, int g)
{
	int x = json_get(m, tk, g, "userName");
	if (x >= 0) { putz(o, "case ", FACE_KEYWORD); putj(o, m, x, FACE_NONE); putz(o, "\n", FACE_NONE); }
	for (int k = 0, h; (h = json_at(tk, json_get(m, tk, g, "hyps"), k)) >= 0; k++) {
		int nm = json_get(m, tk, h, "names");
		if (json_at(tk, nm, 0) < 0) continue;
		for (int j = 0, y; (y = json_at(tk, nm, j)) >= 0; j++) {
			if (j) putz(o, " ", FACE_NONE);
			char *s = str(m, y);       /* ✝: inaccessible, lean.nvim's Comment */
			if (s) putz(o, s, marked(m, h, strstr(s, "\xE2\x9C\x9D") ? FACE_COMMENT : FACE_TYPE));
			free(s);
		}
		putz(o, " : ", FACE_NONE);
		tagged(o, m, json_get(m, tk, h, "type"), FACE_NONE);
		if ((x = json_get(m, tk, h, "val")) >= 0) { putz(o, " := ", FACE_NONE); tagged(o, m, x, FACE_NONE); }
		putz(o, "\n", FACE_NONE);
	}
	x = json_get(m, tk, g, "goalPrefix");
	if (x >= 0) putj(o, m, x, marked(m, g, FACE_OPERATOR));
	else putz(o, "\xE2\x8A\xA2 ", marked(m, g, FACE_OPERATOR));          /* ⊢ */
	tagged(o, m, json_get(m, tk, g, "type"), FACE_NONE);
}

static Buf *gbuf(void) { return G.e && G.nr ? core_buf_find(G.e, G.nr) : NULL; }

static void gfaces(const Buf *b, size_t a, size_t z, unsigned char *f)
{
	(void)b;
	for (size_t i = a; i < z; i++) f[i - a] = i < G.all.f.n ? (unsigned char)G.all.f.s[i] : FACE_NONE;
}

static void cat(Out *o, const Out *p) { str_add(&o->t, p->t.s, p->t.n); str_add(&o->f, p->f.s, p->f.n); }

/* Whether set s has a range over the line of v's position (lean.nvim's
   progress.at and goals_accomplished_at). */
static int over(const View *v, const Set *s)
{
	size_t line = text_line_of(v->d->t, v->pos);
	for (int k = 0; k < s->n; k++)
		if (text_line_of(v->d->t, s->v[k].a) <= line && line <= text_line_of(v->d->t, s->v[k].z)) return 1;
	return 0;
}

/* What lean.nvim's components draw for v, in its order: the goals
   (wrap_goals' title), the expected type, the messages that start on its
   line (diagnostics_at) with their full range; or its words while Lean has
   said nothing there yet, or once the server is dead. */
static void body(View *v)
{
	static const char *const sev[] = { "error", "warning", "information", "hint" };
	Out *o = &v->body;
	o->t.n = o->f.n = 0;
	if (v->d->s->proc < 0) putz(o, "\xF0\x9F\xAA\xA6 The Lean language server is dead.", FACE_NONE);   /* 🪦 */
	else if (!v->shown) putz(o, "Processing file...", FACE_NONE);
	else {
		if (over(v, &v->d->done)) putz(o, "Goals accomplished \xF0\x9F\x8E\x89", FACE_MARKUP_HEADING);   /* 🎉 */
		else if (!v->ng) putz(o, "No goals.", FACE_MARKUP_HEADING);
		if (v->goals.t.n) block(o), cat(o, &v->goals);
		if (v->term.t.n) block(o), cat(o, &v->term);
		size_t line = text_line_of(v->d->t, v->pos);
		for (int k = 0; k < v->d->diag.n; k++) {
			const LspDiag *g = &v->d->diag.v[k];
			unsigned char f = (unsigned char)(FACE_DIAG_ERROR + g->sev - 1);
			if (text_line_of(v->d->t, g->a) != line) continue;
			block(o);
			putz(o, "\xE2\x96\xBC ", f);                  /* ▼ */
			range(o, v->d->t, g->a, g->fz, "%zu:%zu-%zu:%zu: ", f);
			putz(o, sev[g->sev - 1], f);
			putz(o, ":\n", f);
			if (g->msg) putz(o, g->msg, FACE_NONE);
		}
	}
}

/* The window gets the pins, then the cursor's part (VS Code's order),
   with pins or paused each under VS Code's InfoStatusBar line (lean.nvim
   draws none: it has a window for each) */
static void commit(void)
{
	Buf *b = gbuf();
	if (!b) return;
	Out *o = &G.next;
	o->t.n = o->f.n = 0;
	for (int k = 1; k <= G.nv; k++) {
		View *v = &G.v[k % G.nv];
		if (!v->d) continue;
		if (k < G.nv || !G.paused) body(v);
		block(o);
		if (G.nv > 1 || G.paused) {          /* basename(pos.uri), as it is in the URI */
			size_t l, c;
			where(v->d->t, v->pos, &l, &c);
			q.n = 0;
			str_addf(&q, "\xE2\x96\xBC %s:%zu:%zu%s\n", strrchr(v->d->uri, '/') + 1, l + 1, c,   /* ▼ */
			         k < G.nv ? " (pinned)" : G.paused ? " (paused)" : "");
			put(o, q.s, q.n, FACE_PUNCTUATION_SPECIAL);
		}
		cat(o, &v->body);
	}
	put(o, "\n", 1, FACE_NONE);              /* core's lines end in one: the last is drawn */
	if (o->t.n == G.all.t.n && !memcmp(o->t.s, G.all.t.s, o->t.n) && !memcmp(o->f.s, G.all.f.s, o->f.n)) return;
	Out t = G.all;
	G.all = *o;
	*o = t;
	core_buf_fill(G.e, b, G.all.t.s, G.all.t.n, SIZE_MAX);
}

static void on_sess(void *ctx, const char *m, size_t n);
static void on_goals(void *ctx, const char *m, size_t n);
static void on_term(void *ctx, const char *m, size_t n);

/* Asks fn's question about v: Lean's RPC session, or a call in it */
static void gsend(const View *v, const char *method, LspRawFn fn)
{
	LspDoc *d = v->d;
	q.n = 0;
	if (fn == on_sess) str_addf(&q, "{\"uri\":\"%s\"}", d->uri);
	else {
		str_lit(&q, "{\"sessionId\":");
		str_add(&q, d->sess.s, d->sess.n);
		str_addf(&q, ",\"method\":\"%s\",", method);
		for (int k = 0; k < 2; k++) {       /* Lean wants both: the call's and its method's */
			str_addf(&q, "\"textDocument\":{\"uri\":\"%s\"},\"position\":", d->uri);
			putpos(&q, d->t, v->pos);
			str_addz(&q, k ? "}}" : ",\"params\":{");
		}
	}
	G.busy = !lsp_send(d->uri, fn == on_sess ? "$/lean/rpc/connect" : "$/lean/rpc/call", q.s, q.n, fn, d);
}

/* Asks about the first part owed an answer whose file Lean has done with
   there, the cursor's first */
static void gask(void)
{
	if (G.busy || !gbuf()) return;
	for (int k = 0; k < G.nv; k++) {
		View *v = &G.v[k];
		if (!v->d || !v->want || v->d->parked) continue;
		if (v->d->s->proc < 0) { commit(); continue; }
		if (over(v, &v->d->prog) || v->d->prog.ver < 0) { if (!v->shown) commit(); continue; }   /* elaborating there (or no word yet) */
		v->want = 0;
		G.ask = k;
		if (!v->d->sess.n) gsend(v, NULL, on_sess);
		else gsend(v, "Lean.Widget.getInteractiveGoals", on_goals);
		return;
	}
}

/* What d's server said changed: shown again. */
static void gpoke(const LspDoc *d)
{
	for (int k = 0; k < G.nv; k++)
		if (G.v[k].d == d) { commit(); gask(); return; }
}

/* Lean gave no answer there: what was shown for elsewhere goes (the
   expected type alone when the goals there were answered) */
static void none(View *v, int term)
{
	if (v->want) return;
	v->term.t.n = v->term.f.n = 0;
	if (!term) v->goals.t.n = v->goals.f.n = 0, v->ng = -1;
	v->shown = 1;
	commit();
}

/* The part the answer is for, or NULL for an answer that came too late
   (the cursor or the text moved, the server died, the pin went) or from an
   outdated session (Lean's -32900, after it elaborated the file anew): ask
   again, after -32900 once a question, so a server that keeps refusing is
   not asked in a loop. */
static View *asking(const void *ctx) { return G.ask >= 0 && G.ask < G.nv && G.v[G.ask].d == ctx ? &G.v[G.ask] : NULL; }

static View *late(const void *ctx, const char *m, int term)
{
	View *v = asking(ctx);
	int e = m ? json_get(m, tk, 0, "error") : 0;   /* no answer at all: none */
	G.busy = 0;
	if (v && (!m || is(m, json_get(m, tk, e, "code"), "-32900"))) { v->d->sess.n = 0; v->want |= !v->again; v->again = 1; }
	if (v && e >= 0) none(v, term);
	if (!v || v->want || e >= 0) { gask(); return NULL; }
	return v;
}

static void on_sess(void *ctx, const char *m, size_t n)
{
	(void)n;
	View *v = asking(ctx);
	int x = m ? json_get(m, tk, json_get(m, tk, 0, "result"), "sessionId") : -1;
	G.busy = 0;
	/* refused: asked again only once the cursor or the text moves */
	if (v && x >= 0) { v->d->sess.n = 0; putraw(&v->d->sess, m, x); v->want = 1; }
	else if (v && m) none(v, 0);
	gask();
}

/* lean.nvim's components.goal_at and its wrap_goals */
static void on_goals(void *ctx, const char *m, size_t n)
{
	(void)n;
	View *v = late(ctx, m, 0);
	if (!v) return;
	int gs = json_get(m, tk, json_get(m, tk, 0, "result"), "goals");
	Out *o = &v->goals;
	o->t.n = o->f.n = 0;
	v->ng = gs >= 0 && tk[gs].type == 'a' ? tk[gs].n : -1;
	if (v->ng > 1) { q.n = 0; str_addf(&q, "\xE2\x96\xBC %d goals\n", v->ng); put(o, q.s, q.n, FACE_DIAG_HINT); }
	for (int k = 0; k < v->ng; k++) { if (k) put(o, "\n\n", 2, FACE_NONE); goal(o, m, json_at(tk, gs, k)); }
	gsend(v, "Lean.Widget.getInteractiveTermGoal", on_term);
}

/* lean.nvim's interactive_term_goal */
static void on_term(void *ctx, const char *m, size_t n)
{
	(void)n;
	View *v = late(ctx, m, 1);
	if (!v) return;
	int r = json_get(m, tk, 0, "result"), x = json_get(m, tk, r, "range");
	v->term.t.n = v->term.f.n = 0;
	if (x >= 0) {
		Pos a = pos(m, json_get(m, tk, x, "start")), z = pos(m, json_get(m, tk, x, "end"));
		q.n = 0;
		str_addf(&q, "\xE2\x96\xBC expected type (%zu:%zu-%zu:%zu)\n", a.l + 1, a.c + 1, z.l + 1, z.c + 1);
		put(&v->term, q.s, q.n, FACE_PUNCTUATION_SPECIAL);
		goal(&v->term, m, r);
	}
	v->shown = 1;
	commit();
	gask();                                  /* the next part owed one */
}

/* Davy, 2026-12-19 (a card): a Lean file's worker holds its imports
   whether the file is shown or not (1.47 GB for `import Lean`, measured),
   so only the WORKERS Lean files shown last keep one; another is closed to
   its server, which ends its worker, and opened again once a window shows
   it (measured: `import Lean` is checked again in 0.54 s, a 7,219-line
   proof file in 17.4 s; DESIGN.md's "New approaches").  VS Code keeps a
   worker for every open tab (hypothesis). */
enum { WORKERS = 5 };   /* Davy, 2026-12-19: "Up the cap to 5" */
static void seen(LspDoc *d, long now)
{
	if (!d) return;
	d->seen = now;
	if (d->parked) d->parked = 0, reopen(d);
}

static void park(Editor *e)
{
	static long now;
	now++;
	for (Tab *t = e->tabs; t; t = t->next)
		for (Win *w = t == e->tab ? e->wins : t->wins; w; w = w->next) seen(w->buf->lsp, now);
	for (;;) {
		int n = 0;
		LspDoc *old = NULL;
		for (Srv *s = srvs; s; s = s->link)
			for (LspDoc *d = s->docs; d; d = d->link)
				if (s->def->lean && !d->parked && (n++, !old || d->seen < old->seen)) old = d;
		if (n <= WORKERS || old->seen == now) return;   /* every one left is shown */
		close_doc(old);
		old->parked = 1;
	}
}

void lsp_goals(Editor *e)
{
	park(e);
	G.e = e;
	LspDoc *d = e->buf->lsp;
	if (!G.nv && (G.v = calloc(1, sizeof *G.v))) G.nv = 1;
	if (!d || !d->s->def->lean || !G.nv) return;
	int fresh = !G.off && !gbuf();
	if (fresh) {
		int v = 2 * e->cols > 5 * e->rows;      /* lean.nvim: wider than 2.5 times as tall */
		static ToolPane pane;
		if (pane.how != (v ? 'l' : 'j')) pane = (ToolPane){ .how = v ? 'l' : 'j' };   /* a width is no height */
		pane.usual = (v ? e->cols : e->rows) / 3;
		if (core_pane(e, &G.nr, &pane, 0)) return;
		gbuf()->nonumber = gbuf()->nomodifiable = gbuf()->nofile = 1;
		gbuf()->faces = gfaces;
	}
	size_t pos = core_line_start(e, e->win->line) + e->win->col;
	View *c = G.v;
	if (!G.paused && (d != c->d || pos != c->pos)) { c->shown &= d == c->d; c->d = d; c->pos = pos; c->ver = -1; }
	for (View *v = G.v + G.paused; v < G.v + G.nv; v++)
		if (v->d && v->ver != v->d->ver) { v->ver = v->d->ver; v->want = 1; v->again = 0; }
	if (fresh) { G.all.t.n = 0; commit(); }   /* the new buffer holds nothing yet */
	gask();
}

/* Closes the window if one shows it (its buffer goes too), else opens it */
void lsp_goals_toggle(Editor *e)
{
	G.e = e;
	Buf *b = gbuf();
	G.off = 0;
	for (Win *w = e->wins; b && w; w = w->next) G.off |= w->buf == b;
	if (b) core_buf_delete(e, b->nr, 1);
	G.nr = 0;
	if (!G.off) lsp_goals(e);
}

/* lean.nvim's sorry.fill, given Lean's answer to $/lean/plainGoal at the
   line S asked from: a sorry below it, or a "· sorry" a goal; dropped once
   the text changed or the cursor left the line meanwhile */
static struct { const Buf *b; size_t line; unsigned long tick; uintptr_t n; } S;

/* vim.fn.indent() of line l (tabs 8), its blanks' bytes in *a and its
   length in *n */
static size_t ind(Editor *e, size_t l, size_t *a, size_t *n)
{
	const unsigned char *s = core_line(e, l, n);
	size_t w = 0;
	for (*a = 0; *a < *n && (s[*a] == ' ' || s[*a] == '\t'); ++*a) w += s[*a] == '\t' ? 8 - w % 8 : 1;
	return w;
}

static void on_sorry(void *ctx, const char *m, size_t len)
{
	(void)len;
	Editor *e = G.e;
	if (!m || (uintptr_t)ctx != S.n) return;  /* the server died first, or a later \\S asked */
	int gs = json_get(m, tk, json_get(m, tk, 0, "result"), "goals"), ng = gs >= 0 && tk[gs].type == 'a' ? tk[gs].n : 0;
	if (!ng || e->buf != S.b || e->buf->tick != S.tick || e->win->line != S.line) return;
	size_t a, n, b, bn, w = ind(e, S.line, &a, &n);
	for (size_t l = S.line, t; !w && a == n && l--; )   /* calculate_indent: prevnonblank()'s */
		if (t = ind(e, l, &b, &bn), b < bn) { w = t; break; }
	const unsigned char *s = core_line(e, S.line, &bn);
	w += 2 * (n - a >= 2 && !memcmp(s + a, "\xC2\xB7", 2));   /* below a "·", its goal's indent */
	q.n = 0;
	for (int k = 0; k < ng; k++) str_addf(&q, "\n%*s%ssorry", (int)w, "", ng > 1 ? "\xC2\xB7 " : "");
	if (core_edit(e, core_line_start(e, S.line) + n, 0, q.s, q.n)) return;   /* one change, as nvim_buf_set_lines */
	core_goto(e, S.line + 1, w + 3 * (ng > 1));   /* on the s */
	core_changed = 1;                         /* no key comes to draw it, */
	lsp_goals(e);                             /* nor to show the sorry's goals and tell Lean */
}

/* lean.nvim's \\x, \\c and \\p: the cursor's part is pinned where it is
   (it keeps what it shows) and a new one follows the cursor; the pins go;
   the cursor's part stops following and asking, or goes on.  \\Tab: its
   window, opened if closed (infoview.go_to); \\S: Lean asked for the goals
   at the cursor, for on_sorry. */
void lsp_lean_key(Editor *e, int c)
{
	View *p;
	LspDoc *d = e->buf->lsp;
	if (c == 'S' && d) {
		S.b = e->buf, S.tick = e->buf->tick, S.line = e->win->line;
		q.n = 0;
		str_addf(&q, "{\"textDocument\":{\"uri\":\"%s\"},\"position\":", d->uri);
		putpos(&q, d->t, core_line_start(e, e->win->line) + e->win->col);
		str_lit(&q, "}");
		lsp_send(d->uri, "$/lean/plainGoal", q.s, q.n, on_sorry, (void *)++S.n);
		return;
	}
	if (c == '\t') {
		if (!core_buf_shown(e, G.nr)) lsp_goals_toggle(e);   /* :q or C-w o left it hidden */
		long n = core_buf_shown(e, G.nr);
		if (n) core_win_goto(e, 'w', n);
		return;
	}
	if (!G.nv) return;
	if (c == 'p') G.paused = !G.paused;
	else if (c == 'c') {
		for (View *v = G.v + 1; v < G.v + G.nv; v++) vfree(v);
		G.nv = 1;
		G.ask = G.ask ? -1 : 0;         /* an answer on its way for a pin is no one's */
	} else if (c == 'x' && G.v->d && (p = realloc(G.v, (size_t)(G.nv + 1) * sizeof *p))) {
		G.v = p;
		p[G.nv++] = p[0];               /* its strings go with it */
		p[0] = (View){ 0 };
		G.paused = 0;
		if (G.ask == 0) G.ask = G.nv - 1;   /* an answer on its way is the pin's */
	}
	lsp_goals(e);
	commit();
}
