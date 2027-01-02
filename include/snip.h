/* Snippets and SQL completion (package 19, src/snip/).  Snippets: Davy's
   catalogue, snippets/sql.md in Homeros' config folder (file_stdpath 2),
   expanded as Neovim 0.12's vim.snippet does: Tab and S-Tab jump between
   the tab stops, a placeholder is selected and typing replaces it, stops
   with the same number mirror each other live.  In a .sql buffer the popup
   opens at each blank with the names that fit; Enter on one takes it and
   goes on to the next blank; Backspace empties a blank and stays in it
   (Davy's choice; Neovim ends the snippet).  A repeat, ${2*JOIN:TEXT},
   writes TEXT once for each name given to 2 ("," one more, "*" the
   columns the snippet lacks, none and Tab: its lines go); a snippet put
   in a blank goes on inside it.  The catalogue is
   Markdown: each ```sql block whose first line is "-- name : description"
   is a snippet in VS Code's syntax.  Completion: one popup while typing in
   a .sql buffer, offering what fits where the cursor is in its statement
   (sqlfmt_units): after Q. the columns of Q's table, after FROM, JOIN and
   the other words scope_names (src/snip/scope.h) lists the tables, elsewhere the server's words, the columns and
   aliases the cursor's query sees (scope.h) and, where an item of a select
   list starts, window functions by what they compute ("running total of
   amount"), which expand as a snippet does, then the snippets; matched by
   word parts and ranked as nvim-cmp does; Ctrl-Space opens it with no word
   typed.  In a buffer with a language server the popup offers its
   completion items as cmp-nvim-lsp does (lsp_complete).  In a .lean buffer
   Lean's abbreviations (\alpha to α) as VS Code's Lean extension types
   them, the one being typed underlined (Editor.under). */
#ifndef SNIP_H
#define SNIP_H
#include <stddef.h>
struct Editor;
/* main.c offers each key here after tools_key and git_key: 1 taken.  While a
   snippet is active or the popup can open (Insert mode in a .sql buffer
   or one with a language server, or a .lean buffer),
   snip_key runs the key through keys_feed itself, since the mirrors and the
   popup follow the text the key made.  pending is keys_feed's: passing it on
   keeps insertchar()'s batching of typeahead for a paste.  In a snippet
   Tab and S-Tab jump even with the popup open (blink.cmp's default). */
int snip_key(struct Editor *e, int key, int pending);
/* keys_feed calls these around each key it runs, typed or stuffed (a
   repeat, a macro): before it a key that leaves Insert mode converts the
   Lean abbreviations being typed (before the cursor steps back); after it
   they are replaced where VS Code's rules say so. */
void snip_before(struct Editor *e, int key);
void snip_after(struct Editor *e);
/* \\ in a Lean file: how to type the symbol under the cursor (VS Code's
   abbreviation hover), as a message */
void snip_lookup(struct Editor *e);
struct Buf;
struct Text;
/* Every change to buffer b, from core.c's undo_seen() (Neovim's
   extmark_splice): bytes [pos, pos + ndel) of t became the nins bytes ins,
   and the active snippet's stops and the abbreviations typed move with it. */
void snip_edit(const struct Buf *b, const struct Text *t, size_t pos, size_t ndel, const char *ins, size_t nins);
/* The i-th snippet (from 0) matching the n bytes of q (n 0: all), in the
   completion popup's order: its file's group first, then the match score,
   the shorter name, the catalogue's order; task snippets only in task
   files.  Its name,
   with *desc and *body; NULL past the end.  i 0 ranks again, so SPC i s
   (tools.h PICK_SNIPPETS) asks again on every prompt change, as grep reruns
   rg; one order for the picker and the popup.  Loads the catalogue on first
   use. */
const char *snip_get(struct Editor *e, const char *q, size_t n, int i, const char **desc, const char **body);
/* Expands snippet name at the cursor; in Visual mode the selection becomes
   its $0 (surround-with).  0, or -1 with a message set. */
int snip_insert(struct Editor *e, const char *name);
/* The catalogue changed from the picker, as an edit to its buffer that :w
   keeps, as :Connect's Edit and Save items do with the connections file
   (that picker has no keys for them): how SNIP_NEW puts a snippet at its
   end with name selected (in Visual mode the selection its body), SNIP_EDIT
   goes to name's, SNIP_CUT takes it out.  A saved change is read when the
   snippets are next listed.  0, or -1 with a message set. */
enum { SNIP_NEW, SNIP_EDIT, SNIP_CUT };
int snip_manage(struct Editor *e, const char *name, int how);
/* CLion's naming in place after Extract: the n places at[] of the current
   buffer, the last first, each holding the same name of len bytes, become one blank; the
   name is selected and typing replaces it in all of them.  It ends as a
   snippet does (Esc in Normal mode, or leaving the places): mirrored
   stops, no multiple cursors. */
void snip_name(struct Editor *e, const size_t *at, int n, size_t len);
#endif
