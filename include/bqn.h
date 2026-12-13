/* BQN (package 25, src/bqn/; FEATURES.md F5.7): its session is repl.h's;
   these are for keys. */
#ifndef BQN_H
#define BQN_H
struct Editor;
struct Buf;
/* b is a BQN file or BQN's session */
int bqn_buf(const struct Buf *b);
/* SPC i g: every glyph with its name in a picker (Beacon's glyph bar);
   Enter inserts the one chosen before the cursor and leaves Insert mode
   on, to type on.  0 ok, -1 msg set. */
int bqn_glyphs(struct Editor *e);
#endif
