/* A language's session (src/repl/): one process kept between Runs, its
   output in an interactions buffer in a window below (DrRacket's
   interactions, CBQN's REPL), where Enter in Insert mode sends what was
   typed after the last prompt.  Racket's (src/racket, F5.6) and BQN's
   (src/bqn, F5.7) are the two; each fills in the functions, the rest is
   this one mechanism's. */
#ifndef REPL_H
#define REPL_H
#include <stddef.h>
#include "str.h"
struct Editor;
struct Buf;

/* a location the interactions printed: on line at, the file's line from 1,
   byte column, byte offset in the file (-1: from the line and column) and
   span */
typedef struct { size_t at, file; long line, col, pos, span; } ReplLoc;

typedef struct Repl {
	const char *name;                                     /* the program, for messages */
	int (*is)(const struct Buf *b);                       /* the language's buffers */
	int (*start)(struct Repl *s);                         /* no process: starts one (repl_spawn), 0 ok */
	int (*run)(struct Repl *s, struct Buf *f);            /* sends the Run of f, just written; 0 ok */
	int (*eval)(struct Repl *s, const char *t, size_t n); /* sends Enter's input; 0 ok */
	int (*brk)(struct Repl *s);                           /* Ctrl-C while something runs: 1 taken */
	void (*out)(struct Repl *s, int stream, const char *t, size_t n);  /* its output: to repl_put and repl_loc */
	int (*help)(struct Editor *e);                        /* K in Normal mode (NULL: Vim's); 1 taken */
	/* the mechanism's own */
	int proc, gen;         /* the process (-1 none), its generation (an old one's output is dropped) */
	int nr, src;           /* the interactions buffer, the buffer last Run (0 none) */
	long sent, done;       /* commands sent, and done as far as the process said */
	long skip;             /* output is the last Run's until the language says otherwise */
	size_t in;             /* the interactions' input: from here, after the last prompt */
	int open;              /* the text's last line break is ours (1), or its whole last line, blanks after Enter (2) */
	size_t pr; int po;     /* where output goes before the input (SIZE_MAX: at the end), and whether the break there is ours */
	Str rec, a, txt;       /* the language's record so far; the arena of the locations' paths; repl_put's text */
	ReplLoc *loc; size_t nloc, cap;
	int hl;                /* loc[0] is in the Run's file: drawn as an error until it changes */
	unsigned long seq;     /* the file's undo_seq then */
} Repl;

/* the sessions, one per language */
extern Repl racket_repl, bqn_repl;

/* argv as s's process, its output to s->out; 0 ok, -1 msg set */
int repl_spawn(Repl *s, char *const argv[]);
/* output into the interactions, as one undo step */
void repl_put(Repl *s, const char *t, size_t n);
/* a location, before the line that shows it is put */
void repl_loc(Repl *s, const char *path, size_t n, long line, long col, long pos, long span);

/* keys calls it after sql_key.  F5 in a language's buffer or its
   interactions writes the file and Runs it, its output in the interactions
   in a window below, the cursor staying.  Ctrl-C while something runs
   breaks it.  Enter in the interactions: in Insert mode the line breaks
   and the text after the last prompt goes to the process; in Normal mode
   on an error's location line it opens that place in the window above.
   K in Normal mode: the language's help, where it has one.  1 taken. */
int repl_key(struct Editor *e, int key);
/* SPC r in a language's buffer or its interactions: shows or hides them,
   as sql_results.  0 ok, -1 msg set, 1 neither (keys then asks sql). */
int repl_interactions(struct Editor *e);
/* At the editor's exit: each session's process ends, a busy one too,
   which would never read its closed input (Neovim stops its jobs at exit). */
void repl_free(void);
#endif
