/* Language servers (package 13, src/lsp/).  Sync as Helix: incremental,
   one didChange per command, versions +1.  What the server says is shown
   by LspSync.tla's "ok" rules, as VS Code shows it: what it says about a
   version the text has since left is mapped through the edits made since,
   shown ranges move with every edit, and a reply is shown only if the text
   has not changed since the request (else dropped; the caller asks
   again).  A file holding bytes that are not UTF-8 is sent with U+FFFD for
   them, one per UTF-16 unit lsp_u16 counts, as the whole text on every
   change; nothing older is mapped across its edits.  One server per
   project root, shared by its files; Lean's is `lake serve` with Lean's
   extensions (file progress, plain goals, widgets, incremental
   diagnostics). */
#ifndef LSP_H
#define LSP_H
#include <stddef.h>
#include "text.h"

typedef struct LspDoc LspDoc;
struct Buf;

/* A file type's server: ft is Neovim's file type (syntax_filetype), lang
   LSP's languageId; argv runs in the nearest directory above the file
   holding one of roots (else the file's own); lean adds Lean's options.
   The table ends with ft NULL; tests point lsp_servers at a fake server. */
typedef struct { const char *ft, *lang; const char *const *argv, *const *roots; int lean; } LspServer;
extern const LspServer *lsp_servers;

/* What the server said, as bytes [a, z) of the current text.  Its ends
   follow their characters through every edit, as Neovim's extmarks: when
   the first character is deleted the start goes to the character after
   the deletion, when the last is, the end goes to the one before it; a
   range left with nothing is dropped (an empty one stays, as a point).
   Diagnostics are sorted by a; sev is 1 error .. 4 hint.  Lean's file
   progress is the ranges still being elaborated.  fz: where Lean's
   fullRange ends (the range z is clipped from, lean.nvim's infoview shows
   it); z for other servers.  It follows the edits as z does.  raw: the
   diagnostic's JSON as the server sent it (not Lean's), which a code
   action request sends back as Neovim does (vim.diagnostic's
   user_data.lsp): clangd finds its fix-its by it. */
/* k: its place in the server's list (from 0), the order open_float()
   keeps; code: the server's code as text (a number as its digits), NULL
   without one; rel: its relatedInformation as open_float() writes it, one
   "file:line:col: message" per line, the file's base name, line and col
   (UTF-16 units) from 1; NULL without any */
typedef struct { size_t a, z, fz; int sev, k; char *msg, *code, *rel, *raw; } LspDiag;

/* NULL: no server for path's type, or it could not start; then
   lsp_failed holds Neovim's message for it (vim/lsp/_transport.lua:
   "Spawning language server with cmd: `clangd` failed. ..."),
   for the caller to show; NULL after any other lsp_open. */
LspDoc *lsp_open(const char *path, const Text *t);
extern const char *lsp_failed;
void    lsp_close(LspDoc *d);
/* Before every change to the text (the core's edits and undo's UndoHook),
   while t is still the old text, as syntax_edit: at pos, ndel bytes
   become ins. */
void    lsp_edit(LspDoc *d, const Text *t, size_t pos, size_t ndel, const char *ins, size_t nins);
/* After each command: the command's edits go as one didChange. */
void    lsp_flush(LspDoc *d);
void    lsp_saved(LspDoc *d);                     /* didSave */
/* Buf.faces for a buffer with a server: syntax_faces of b->syn (none
   without one), then the server's semantic tokens over them, shifted by
   the edits since they came (as diagnostics): Neovim's priority 125 over
   tree-sitter's 100 */
void    lsp_faces(const struct Buf *b, size_t a, size_t z, unsigned char *face);
/* Lean's \r: close and open the file again (as a new version), so it is
   elaborated anew.  After the server died, it starts the server again and
   opens every file it had (DESIGN.md: on restart clear and resend
   didOpen). */
void    lsp_restart(LspDoc *d);

const LspDiag *lsp_diags(const LspDoc *d, int *n);
const LspDiag *lsp_progress(const LspDoc *d, int *n);
/* lualine's lsp_status: the server's name (argv[0]'s basename, a client's
   default name), NULL for d NULL; *work is -1 before any $/progress, else
   the tokens begun and not yet ended (the core draws a spinner or a check
   mark).  No allocation: asked every frame. */
const char    *lsp_name(const LspDoc *d, int *work);

/* Places a server names, as Neovim's quickfix entries
   (locations_to_items, symbols_to_items): the file, the line from 0 and
   the byte in it, and the text: the line's, or "[Kind] name" for a
   symbol.  line SIZE_MAX: the file alone (clangd's switchSourceHeader).
   a, z: signature help's active parameter, bytes [a, z) of text (a == z:
   none); a documentSymbol's range, the lines [a, z) it spans (its end's
   line too when the end is past that line's start: test at the cursor
   asks what holds it); 0 otherwise. */
typedef struct { char *path, *text; size_t line, col, a, z; } LspLoc;
/* n -1: no answer: an error (v->text says it as Neovim's handlers do,
   "server: code: message") or the server died (v NULL).  v is freed
   after fn. */
typedef void (*LspLocFn)(void *ctx, const LspLoc *v, int n);
/* method's answer about byte pos of d's text (textDocument/definition,
   references, implementation, typeDefinition; documentSymbol about the
   file; clangd's textDocument/switchSourceHeader): locations sorted by
   file and position as Neovim sorts them (csharp-ls's framework code,
   csharp:/ URIs: the first one's decompiled source, from csharp/metadata,
   written to stdpath("state")/csharp/<assembly>/<symbol>.cs, its places
   there, the others none); symbols in the server's order,
   their children after them; tag: places in the server's order, as
   vim.lsp.tagfunc takes them for C-]; references only from a list.  A
   file's lines come from its open document, else from the file (none if
   it cannot be read).  textDocument/hover (vim.lsp.buf.hover()): one
   with path NULL, text the lines (convert_input_to_markdown_lines()),
   line 1 for Markdown, 0 for plain text; n 0 an empty answer, -1 none; fn
   is not called once d's text changed (ctx_is_valid()).
   textDocument/signatureHelp (vim.lsp.buf.signature_help(), insert C-s)
   answers as hover does, once for each signature, from the active one on
   and around (C-s again shows the next), its text the signature as
   convert_signature_help_to_markdown_lines() makes it (under
   signature_help()'s title when there are several), a and z its active
   parameter.  callHierarchy/incomingCalls and outgoingCalls
   (vim.lsp.buf.incoming_calls(), outgoing_calls()): asked of the item
   textDocument/prepareCallHierarchy names at pos (the first of several),
   each call's ranges in the server's order, text the function's name,
   col the server's character (make_call_hierarchy_handler()); an item
   that is none is v->text "No item resolved" with n -1, a null list
   no call of fn.  0 asked, -1 no server. */
int lsp_locs(LspDoc *d, const char *method, size_t pos, int tag, LspLocFn fn, void *ctx);
/* workspace/symbol for query (snacks' lsp_workspace_symbols, live): the
   symbols as lsp_locs gives documentSymbol's, in the server's order; an
   answer to an earlier ask is dropped.  0 asked, -1 no server. */
int lsp_symbols(LspDoc *d, const char *query, LspLocFn fn, void *ctx);

/* A TextEdit a server asks for: in file path, from line l, UTF-16 column
   c to line el, column ec (as the text was when the server answered)
   becomes text.  In a list the edits of one file are together, in the
   server's order. */
typedef struct { char *path, *text; size_t l, c, el, ec; } LspEdit;
/* The byte of line l, UTF-16 column c of t; a column past the line's end is
   its end, a line past the last the text's end (LSP's rule) */
size_t lsp_byte(const Text *t, size_t l, size_t c);
/* The editor's (keys.c): applies edits as vim.lsp.util.apply_workspace_edit()
   does, for a rename, a code action and a server's workspace/applyEdit
   request, but in all their files or in none (Davy, 2026-12-23).  0
   applied, -1 not.  n -1: v->text, a file's URI, changed since the edits
   were made for it, so none were (design/specs/LspEdits.tla). */
extern int (*lsp_apply)(const LspEdit *v, int n);

/* One completion item as nvim-cmp's LSP source takes it: word is matched
   and shown (filterText, else label), kind CompletionItemKind's name, menu
   the detail; insert goes in (textEdit's newText, insertText or the
   label), a snippet in VS Code's syntax when snippet; with range,
   edits[0] is the textEdit (its start replaced to the cursor); the
   additionalTextEdits follow (clangd's #include).  info: Markdown, the
   label with its detail (C's type before it, as declared) as a code block,
   then the documentation.  sort: sortText, else the label. */
typedef struct { char *word, *menu, *insert, *info, *sort; const char *kind; int snippet, range, nedits; LspEdit *edits; } LspItem;
/* fn gets the items in the server's order, and incomplete as the list said
   (asked again as the word grows).  n -1: no answer came, and the list
   shown before stays.  After an error incomplete is 1: the word is asked
   about again as it grows.  When the server died it is 0: nobody is left
   to ask.  A list
   that comes after the text changed is still given: completion filters
   the last list locally (DESIGN.md, the LSP row). */
typedef void (*LspItemsFn)(void *ctx, const LspItem *v, int n, int incomplete);
/* textDocument/completion at byte pos of d, typed trigger character trig
   (0: invoked).  When to ask is nvim-cmp's rule: at a new word, and as it
   grows only while the last list was incomplete; a complete one the caller
   filters.  Homeros differs where cmp sends while an answer is out: with
   more (the same word has grown) those pending are answered too, unless a
   later one was first, and none is asked past two (1); without it they are
   cancelled (design/specs/Complete.tla).  The items stay valid until the
   next answer.  0 asked, -1 no server; fn NULL only cancels. */
int lsp_complete(LspDoc *d, size_t pos, int trig, int more, LspItemsFn fn, void *ctx);
/* whether d's server lists c among its completionProvider.triggerCharacters */
int lsp_trigger(const LspDoc *d, int c);

/* an answer without edits: err "server: code: message" (Neovim's handlers'
   words), "" when the server gave none */
typedef void (*LspErrFn)(void *ctx, const char *err);
/* vim.lsp.buf.rename(name) at byte pos of d: the WorkspaceEdit's edits go
   to lsp_apply, an answer without to fn.  0 asked, -1 no server. */
int lsp_rename(LspDoc *d, size_t pos, const char *name, LspErrFn fn, void *ctx);
/* vim.lsp.buf.code_action() with the cursor at byte at of d, for bytes
   [a, z), with the diagnostics on the cursor's line (a == z, no selection:
   those that hold the cursor, diagnostic_contains_cursor()): fn gets the
   actions' titles as format_item() shows them (none on an error, as
   Neovim); lsp_action(i, fn, ctx) then does action i, kept until the next
   ask: its edit through lsp_apply, then its command
   (workspace/executeCommand), whose edits the server sends back as
   workspace/applyEdit, or fn gets the error it answers, as lsp_rename's.
   0 asked, -1 no server; lsp_action: NULL done (or refused by lsp_apply,
   n -1), else what to say (a disabled action's reason, a command the
   server does not list: "" after the first time, a failure). */
typedef void (*LspActionsFn)(void *ctx, const char *const *title, int n);
int lsp_actions(LspDoc *d, size_t at, size_t a, size_t z, LspActionsFn fn, void *ctx);
const char *lsp_action(int i, LspErrFn fn, void *ctx);

/* When something shown changes (a reply comes in, the server dies) it
   sets core_changed (core.h). */

/* lean.nvim's infoview as text: the goals at the cursor
   (Lean.Widget.getInteractiveGoals over Lean's RPC, with Lean's diff marks
   coloured as lean.nvim does), then the cursor line's messages, in a
   window of its own.  lean.nvim's defaults: it opens when a window shows a
   Lean buffer (autoopen), on the right at a third of the width, or at the
   bottom at a third of the height when the screen is less than 2.5 times
   wider than tall.  It shows what is at the cursor of the last current
   window whose buffer has a Lean LspDoc, so an Org note whose b->lsp is a
   Lean shadow document gets it too.  At most one question to Lean at a
   time.  main.c calls it after each command. */
struct Editor;
void lsp_goals(struct Editor *e);
void lsp_goals_toggle(struct Editor *e);   /* \i: close it, or open it again */
/* lean.nvim's keys: \x ('x') pins what the goals window shows at the
   cursor, \c ('c') clears every pin, \p ('p') pauses the cursor's part
   or lets it follow the cursor again; the pins show above it, as in VS
   Code's infoview.  \Tab ('\t') goes to the goals window, opening it if
   closed (infoview.go_to).  \S ('S') puts a sorry per open goal below the
   cursor's line, as lean.nvim's sorry.fill: one 'sorry', or a '· sorry'
   line per goal.  Any other c does nothing (thread 0's, agreed
   2026-12-27). */
void lsp_lean_key(struct Editor *e, int c);

/* The infoview bridge (package 14) relays Lean's JSON as it passes,
   unparsed.  lsp_tap, when set, is given each message a Lean server
   (LspServer.lean) sends that is not the answer to a request (its
   notifications), its answer to initialize (the capabilities), and each
   didChange and didClose sent to it (out 1), whole. */
extern void (*lsp_tap)(int out, const char *msg, size_t n);
/* A message to the server that has uri open: method with params (JSON
   text, n bytes).  fn NULL sends a notification; else a request, whose
   whole answer goes to fn (msg NULL, n 0 if the server died first).  The
   document's edits not yet sent go first (lsp_flush), so the server
   answers about the text as it is.  0 ok, -1 no server has uri open. */
typedef void (*LspRawFn)(void *ctx, const char *msg, size_t n);
int  lsp_send(const char *uri, const char *method, const char *params, size_t n, LspRawFn fn, void *ctx);
const char *lsp_uri(const LspDoc *d);    /* d's file:// URI */
/* vim.uri_to_fname(): uri's file, percent-decoded, file:///C:/x as C:/x,
   without its #fragment; malloc'd, NULL for another scheme */
char *lsp_fname(const char *uri);
/* The answer to initialize of d's Lean server, whole (n bytes), NULL before
   it came: a bridge opened later has missed it on lsp_tap (PR 43 review). */
const char *lsp_init(const LspDoc *d, size_t *n);

/* The UTF-16 boundary (Lean 4.35 takes no UTF-8 positions): code units in
   the n bytes of s, and the byte where unit c starts (a unit inside a
   character or past the end gives that character's start, or n).  Bytes
   step as uni_len: a well-formed 4-byte sequence is 2 units, everything
   else 1 (an invalid byte is U+FFFD). */
/*@ // bytes in the character at s[i]
    logic integer u16len(unsigned char *s, integer n, integer i) =
      (0xF0 <= s[i] < 0xF8 && i + 4 <= n && 0x80 <= s[i + 1] < 0xC0 &&
       0x80 <= s[i + 2] < 0xC0 && 0x80 <= s[i + 3] < 0xC0) ? 4 :
      (0xE0 <= s[i] < 0xF0 && i + 3 <= n && 0x80 <= s[i + 1] < 0xC0 &&
       0x80 <= s[i + 2] < 0xC0) ? 3 :
      (0xC0 <= s[i] < 0xE0 && i + 2 <= n && 0x80 <= s[i + 1] < 0xC0) ? 2 : 1;
    logic integer u16w(unsigned char *s, integer n, integer i) = u16len(s, n, i) == 4 ? 2 : 1;
    // stepping by characters from byte 0 reaches byte i after u units
    inductive at{L}(unsigned char *s, integer n, integer i, integer u) {
      case start{L}: \forall unsigned char *s, integer n; at(s, n, 0, 0);
      case next{L}: \forall unsigned char *s, integer n, i, u;
        at(s, n, i, u) && i < n ==> at(s, n, i + u16len(s, n, i), u + u16w(s, n, i));
    }
*/
/*@ requires \valid_read(s + (0 .. n - 1));
    assigns \nothing;
    ensures at(s, n, n, \result);
*/
size_t lsp_u16(const unsigned char *s, size_t n);
/*@ requires \valid_read(s + (0 .. n - 1));
    assigns \nothing;
    ensures \result <= n;
    ensures \exists integer u; at(s, n, \result, u) && u <= c &&
      (\result < n ==> c < u + u16w(s, n, \result));
*/
size_t lsp_u16_byte(const unsigned char *s, size_t n, size_t c);
#endif
