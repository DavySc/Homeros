/* Racket (package 24, src/racket/): DrRacket's Run and interactions
   (FEATURES.md §5).  One racket process (racket on PATH) runs the bridge
   (bridge.c) for the whole editor and is kept between Runs, so a Run costs
   the program's own time, not Racket's start. */
#ifndef RACKET_H
#define RACKET_H
struct Editor;
struct Buf;
/* b is a Racket file (Neovim's racket file type): keys' 'lisp' asks it too */
int racket_buf(const struct Buf *b);
/* keys calls it after sql_key.  F5 in a Racket buffer or the interactions
   writes the file and Runs it (DrRacket's Run: the last program shut down,
   a fresh namespace, the module, then its main and test submodules, in the
   file's folder), its output in the interactions buffer in a window below,
   the cursor staying.  Ctrl-C while something runs breaks it.  Enter in
   the interactions: in Insert mode the line breaks and the text after the
   last prompt goes to Racket once it is whole expressions (to the program
   as input while one runs); in Normal mode on an error's location line it
   opens that place in the window above.  1 taken. */
int racket_key(struct Editor *e, int key);
/* SPC r in a Racket buffer or the interactions: shows or hides them, as
   sql_results.  0 ok, -1 msg set, 1 neither (keys then asks sql). */
int racket_interactions(struct Editor *e);
#endif
