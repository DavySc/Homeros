/* Racket (package 24, src/racket/): DrRacket's Run and interactions
   (FEATURES.md F5.6) as a session (repl.h).  One racket process (racket on
   PATH) runs the bridge (bridge.c) for the whole editor and is kept
   between Runs, so a Run costs the program's own time, not Racket's start:
   the last program shut down, a fresh namespace, the module, then its main
   and test submodules, in the file's folder.  Enter sends the input once
   it is whole expressions (to the program as input while one runs). */
#ifndef RACKET_H
#define RACKET_H
struct Buf;
/* b is a Racket file (Neovim's racket file type): keys' 'lisp' asks it too */
int racket_buf(const struct Buf *b);
#endif
