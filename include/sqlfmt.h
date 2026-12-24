/* SQL formatting and checking (package 18, src/sqlfmt/): Davy's Bombus
   (github.com/DavySc/Bombus, at the commit src/sqlfmt/bombus.nix pins),
   built in, in the dialect sql_dialect gives t's buffer (T-SQL,
   PostgreSQL or Db2 for i; Oracle's text is left as it is, with no
   findings): its code style (its spec/RULES.md), or the style of the
   bombus.toml nearest to path, the file t is (NULL: none), where only
   whitespace and the case of keywords, built-ins and types change, each
   result verified by Bombus itself.  A bombus.toml with a mistake formats
   nothing (an empty edit) until it is fixed.
   The whole text t is formatted; the result is the edit for the tokens
   that start in bytes [*a, *z) (pass 0 and text_len(t) for all of it): on
   return, replace bytes [*a, *z) of t by the *n bytes at *res, which stay
   valid until the next call; the edit starts and ends at bytes that
   change.  An edit with *a == *z and *n == 0 changes
   nothing.  Returns how many statements were kept as written (one that
   does not parse, or one Bombus's check of its output failed for), or -1
   out of memory (t unchanged, no edit). */
#ifndef SQLFMT_H
#define SQLFMT_H
#include <stddef.h>
#include "lsp.h"
#include "text.h"
int sqlfmt(const char *path, const Text *t, size_t *a, size_t *z, const char **res, size_t *n);
/* The simple statements of t (Bombus's bm_statements): each as the bytes
   [u[i][0], u[i][1]) from its first token to its last, in text order,
   none inside another.  *u stays valid until the next call.  The
   completion popup (package 19) reads a statement's tables and aliases
   from them. */
size_t sqlfmt_units(const char *path, const Text *t, size_t (**u)[2]);
/* Bombus's findings on t (bm_check: parse problems, layout, lint) as
   diagnostics, sorted by a, each over the word it starts at, in the
   style's severities: *v (malloc, each msg too) holds them; a mistake in
   the bombus.toml is one error at byte 0.  Returns how many, or -1 out
   of memory.
   lsp.c's server for SQL, built in, checks a .sql buffer with it when the
   file opens, when it is saved, and 400 ms after the last change. */
int sqlfmt_check(const char *path, const Text *t, LspDiag **v);
#endif
