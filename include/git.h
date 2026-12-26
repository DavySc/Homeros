/* Integrated magit (DESIGN.md "Git (magit)", design/specs/Git.tla): the
   status, log and diff buffers with magit's sections and evil-collection
   keys, the commit message buffer, and git as child processes on the loop.
   Package 17 (src/git/).  A git
   buffer that changes between keys (a refresh ends) sets core_changed. */
#ifndef GIT_H
#define GIT_H
#include <stddef.h>
struct Editor;
struct Buf;

/* Every key goes here after tools_key, before keys_feed (main.c), except
   while a command is half typed (e->ks.pending, so "3x" stays x): 1 if git
   took it (a magit key that is not a Vim motion, ZZ or ZQ in the commit
   message buffer, a git prompt's input), 0 to pass it on. */
int  git_key(struct Editor *e, int key);
/* Nonzero while key must wait (main.c keeps it and those after it): in a
   git buffer whose own last command has not ended or is not shown yet, so
   s j s stages both: magit runs these commands with Emacs waiting
   (magit-call-git), so keys typed meanwhile act after them.  A commit,
   fetch, pull or push, which magit runs beside Emacs, holds only the keys
   that start another command.  The queue is one line: keys behind a held
   one wait too, whatever window they are for.  Ctrl-C is never held and
   lets the rest go, the way out when git hangs. */
int  git_hold(struct Editor *e, int key);
/* SPC g <key> (g and s status, l log, L file log, d diff, b branches,
   B open on GitHub or Azure DevOps, i their inbox) and SPC h <key> (hunks:
   s stage, r reset, S stage buffer, u unstage, p preview); prefix is 'g'
   or 'h'; keys call it.  0 ok, -1 not (msg set). */
int  git_leader(struct Editor *e, int prefix, int key);
/* After every key (main.c): the inbox's second window and its key hints
   follow the cursor.  Nothing to do unless a page of GitHub or Azure DevOps
   is open.  Not tools_moved's work: the tools never call git. */
void git_moved(struct Editor *e);
/* A file was read into b, or b got a new name (gitsigns' attach on
   BufRead): finds its repository and starts its status read.  Attaching b
   again replaces what it had. */
void git_attach(const struct Buf *b);
/* Gutter sign of line l (from 0) of buffer b, from the last refresh's
   diff: 0 none, '+' added, '~' changed, '_' lines deleted below it.  For
   the core's sign column.  No I/O, no allocation: 0 for a buffer never
   attached. */
int  git_sign(const struct Buf *b, size_t l);
/* Nonzero when b's file is in a repository, so may get gutter signs: the
   sign column is kept from the first frame, before git's diff arrives, so
   the text does not jump two cells (LazyVim's signcolumn "yes", in a
   repository only).  O(1) while b stays the buffer git_sign last looked
   up; no I/O, no allocation. */
int  git_signs(const struct Buf *b);
/* lualine's branch for the status line: the branch of b's repository
   (.git/HEAD's ref name, a short hash when detached), NULL outside one, for
   a buffer never attached, or before git has looked.  Cached by git's
   refresh: no I/O and no allocation per call, since it is asked every
   frame. */
const char *git_branch(const struct Buf *b);
void git_free(void);                     /* kills git's children, frees all */
#endif
