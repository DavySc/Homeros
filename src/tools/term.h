/* The terminal (term.c), and the float pieces it shares with the picker
   (pick.c). */
#ifndef TOOLS_TERM_H
#define TOOLS_TERM_H
#include "core.h"

typedef struct { int y, x, h, w; } Box;
void box_border(Grid *g, Box b, const char *title);   /* rounded, the title centred */

/* Ctrl+. goes from hidden to the program's pane while there is one, from
   that to the shell's, from the shell's to hidden; while open it takes
   every key but a resize.  1 taken. */
int  term_key(Editor *e, int k);
void term_draw(Editor *e, Grid *g);
/* argv started in dir on a pseudo-terminal of its own below the windows,
   shown and taking the keys (SPC m r, cmake.c); one run before it still
   going is stopped.  0 ok. */
int  term_run(Editor *e, char *const argv[], const char *dir);
#endif
