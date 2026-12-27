/* The session: what is open, kept beside the texts themselves, so Homeros's
   own window brings it back (DESIGN.md, Sessions; Session.tla "ok",
   Layout.lean).  A layout (the working directory, the files, texts without a
   name by their journal's number, each SQL file's connection by name, the tab
   pages, splits and cursors; no text, no password) is a text in a journal of
   its own, under a number (JOURNAL_SESSION), marked while its editor runs. */
#ifndef SESSION_H
#define SESSION_H
struct Editor;

/* At the start of the editor's own window; never called for homeros -t (Davy,
   2026-12-26: "Homeros' own window should bring back files"; in Rex only the
   journals work).  whole: started without a file.  The layouts of editors that
   ended without a quit are then opened; with none, the one a quit left waits
   for core_session_open.  An editor started with a file leaves none at its quit. */
void core_session_start(struct Editor *e, int whole);
/* s on the start screen: that layout, and every text a crash left (core_left). */
void core_session_open(struct Editor *e);
int  core_session_waits(void);   /* there is one for s */
/* After each command: a second later the layout is written, if it changed. */
void core_session_track(struct Editor *e);
/* The editor ends, by a quit or not. */
void core_session_end(struct Editor *e, int quit);
#endif
