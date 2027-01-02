/* The editor core: buffers, windows and splits, the cursor, modes,
   scrolling and wrapping, the status and command lines, the completion
   popup, and drawing the grid.  Package 4 (src/core/); ref/core.c is the
   thin editor's version (one buffer in one window: splits and other
   buffers refused, no wrapping, no popup).  The rules copy Neovim 0.12 with
   FEATURES.md's settings (number, relativenumber, scrolloff 6, splitright,
   splitbelow) and Neovim's defaults (hidden, laststatus 2, equalalways,
   display=lastline, sidescroll 1).
   The text always ends in '\n' (every line is terminated); a file without a
   final newline is shown the same and saved without it (noeol), so a file
   survives a save byte for byte. */
#ifndef CORE_H
#define CORE_H
#include <stddef.h>
#include "text.h"
#include "undo.h"
#include "file.h"
#include "grid.h"
#include "keys.h"
#include "str.h"

enum { SCROLLOFF = 6 };   /* FEATURES.md 1; keys' :s c flag scrolls by it too */

enum { MODE_NORMAL, MODE_INSERT, MODE_CMDLINE };
/* state flags kept with undo: the buffer has no lines (Neovim's ML_EMPTY: a
   new or empty file, or after deleting every line; shown as one empty line) */
enum { CORE_EMPTY = 1 };
#define WANT_EOL ((size_t)-1)      /* curswant after $ */

struct Win;
struct Frame;                      /* the layout tree, the core's own */

/* Where a window last had its cursor in a buffer, and its 'wrap' there
   (Neovim's WinInfo): entering the buffer again goes back there, using
   this window's entry or else the most recent.  win is NULL once the
   window is closed. */
typedef struct WinInfo {
	struct Win *win;
	size_t line, col;
	int wrap, changeidx;       /* wi_changelistidx */
	struct Fold *fold;         /* the window's folds as it left (wi_folds), or NULL */
	struct WinInfo *next;      /* most recent first */
} WinInfo;

/* A position that follows the text: core_edit, core_delete_lines and
   core_undo move it as Neovim's mark_adjust() does, and core_mark_join as
   do_join()'s mark_col_adjust().  On deleted lines a-z . ^ " are unset; the
   change list, jump list, < and > go to the first deleted line.  [ ] never
   move.  Keys set and read them. */
typedef struct { size_t line, col; int set; } Mark;
/* Marks of another package that follow b's text as < and > do (one on a
   deleted line goes to the line in its place, as Neovim's extmarks under
   nvim-dap's signs): from *i on the next one on b, *i past it; NULL after
   the last.  The debugger's breakpoints and its arrow, which follow their
   statement as Visual Studio's do.  NULL: none. */
struct Buf;
extern Mark *(*core_marks)(const struct Buf *b, size_t *i);
/* a-z are mark[0..25], then the special marks */
enum { MARK_LBRACKET = 26, MARK_RBRACKET, MARK_LT, MARK_GT, MARK_DOT, MARK_CARET, MARK_QUOTE, MARK_N };
enum { JUMPLIST_SIZE = 100 };      /* Neovim's, for the jump and change lists */

/* An extra cursor: its byte offset, and an id that no other cursor had,
   by which an undo group's entry finds it again, as Neovim's extmark undo
   (kExtmarkSavePos) finds a mark: undo gives every cursor it finds the
   place it had when the group began, redo the place it had at the undo */
typedef struct { size_t at, id; } MCursor;

/* One piece of text drawn after a line's end (Neovim's virt_text chunk): s,
   without tabs or control characters, in face, which has no background of
   its own (hl_mode combine) */
typedef struct { const char *s; int face; } VirtText;

typedef struct Buf {
	Text *text;
	Undo *undo;
	char *path;                /* NULL for a buffer without a name */
	const char *status;        /* shown in place of the file name for a buffer without a path; NULL:
	                              [No Name].  Owned by whoever sets it */
	char *full;                /* Neovim's b_ffname: path through file_full() (the path
	                              as typed when that fails); buffers are found by it
	                              (buflist_findname()); set and freed with path */
	FileId id;
	Journal *journal;          /* crash journal; NULL if it could not be opened (msg said why) */
	int watch;                 /* file_watch fd for the loop, -1 if none */
	int changed;               /* changed on disk since read or written: 1, then 2 once warned */
	int jerr;                  /* during this command a journal write failed (1), or none could be opened (2; -1 once said) */
	int noeol;                 /* file had no final newline (or was empty) */
	int dos;                   /* 'fileformat' dos: saved with CR LF (file_eol) */
	unsigned flags;            /* CORE_EMPTY */
	unsigned long saved_seq;   /* undo_seq at the last load or save */
	int nr;                    /* buffer number, from 1 (:b N) */
	long lastused;             /* seconds when a window last entered it (b_last_used), for the buffers picker */
	WinInfo *wi;
	struct Syntax *syn;        /* syntax.h; NULL: no grammar for this file */
	/* one FACE_* per byte of [a, z), drawn instead of syntax_faces (the
	   goals window, lsp_faces for a buffer with a server); NULL: syntax_faces */
	void (*faces)(const struct Buf *b, size_t a, size_t z, unsigned char *face);
	/* a background a byte of [a, z): a FACE_*, or 0 for none.  The line
	   break's goes on to the window's edge.  Visual, then a search match,
	   lie over it, and it over the cursor line.  Asked only of a buffer
	   with faces or a grammar.  NULL: none (thread 0's, agreed
	   2026-12-24) */
	void (*bgs)(const struct Buf *b, size_t a, size_t z, unsigned char *bg);
	/* the pieces drawn after line l's end, *v, valid until the next call
	   (Neovim's extmark with virt_text_pos 'eol'), before the diagnostics'
	   as Neovim draws two such marks (test_core_diag.c); returns how many.
	   NULL: none.  The one way to note something beside a line (thread 0's,
	   agreed 2026-12-27) */
	int (*eol)(const struct Buf *b, size_t l, const VirtText **v);
	int nonumber;              /* setlocal nonumber norelativenumber (neogit's buffers) */
	const char *concealcursor; /* 'concealcursor': the modes (n v i c) whose cursor
	                              line is concealed too (oil's "nvic"); NULL: "" */
	int nomodifiable;          /* 'nomodifiable' (the quickfix buffer): the core's
	                              edits refuse with E21; text_insert still writes */
	int nofile;                /* 'buftype' nofile (a tool's, core_tool): never
	                              modified, so :q does not ask, as Neovim's
	                              bufIsChanged() skips bt_dontwrite() buffers; a
	                              buffer with no undo is already never modified,
	                              this one keeps undo for its output (thread 0's,
	                              agreed 2026-12-02) */
	struct LspDoc *lsp;        /* lsp.h; NULL: no language server for this file */
	Mark mark[MARK_N];
	Mark change[JUMPLIST_SIZE];   /* the change list (g; g,), oldest first */
	int nchange;
	int change_new;            /* an undo step began since the newest entry (b_new_change) */
	unsigned long tick;        /* b:changedtick: one more at every edit */
	/* multiple cursors (Neovim 0.13's multicursor, keys' mc.c): the extra
	   cursors (MCursor) in the order they were placed, and the ones CTRL-L
	   last cleared with the cursor's first, for gQ.  Every edit moves them
	   as extmarks (text_follow, right gravity; left past SIZE_MAX / 2,
	   the ids of an insert's regions), and an undo or redo puts
	   those it finds back where they were before it (MCursor); a reload or
	   a buffer's unload drops them; the core draws them in CurSearch
	   (hl-MCursor) */
	Str mc, mclast;
	struct Buf *next;          /* by number */
} Buf;

/* A tool pane: one a kind, its module's static.  size: the one it was last
   given by hand, 0 none yet.  By hand: CTRL-W's + - _ < > | while it is the
   current window, or a line beside it dragged and let go of.  What squeezes
   it from another window, CTRL-W =, a drag Esc puts back and the frame's own
   size do not count; a double click on the line at its side forgets the size */
typedef struct {
	char how;                  /* it opens below the current window ('j'), right of it ('l') or left of all ('H') */
	int usual;                 /* the size it opens with until one is set by hand; 0: half the window, for one below only (core_pane() asserts it) */
	int size;
} ToolPane;

/* A window shows a buffer.  The cursor is per window; top, left and
   skipcol say what is in view (Neovim's w_topline, w_leftcol, w_skipcol).
   y, x, h and w are its text area on the screen, without the status line
   below it or the separator to its right. */
typedef struct Win {
	Buf *buf;
	Buf *alt;                  /* the alternate buffer (#, CTRL-^), or NULL */
	size_t line, col;          /* cursor: line, byte in line */
	size_t want;               /* wanted screen column for j and k */
	/* the cursor's cached screen column (w_virtcol with VALID_VIRTCOL):
	   kept while the cursor stays at line, col in the same mode and no
	   change invalidates it, even if the text under it changed (an undo,
	   see core_undo) */
	struct { size_t line, col, v; int mode, ok; } vc;   /* ok: 1 VALID_VIRTCOL | 2 VALID_WCOL */
	size_t top, left, skipcol;
	size_t scroll;             /* lines for CTRL-D and CTRL-U ('scroll'); 0 = half the height */
	int wrap;                  /* 'wrap': off (FEATURES.md); set through core_set_wrap */
	int lbr;                   /* 'linebreak' and 'breakindent': core_float's window only */
	int conceal;               /* 'conceallevel': 2, or 0 (SPC u p, Davy's
	                              org-toggle-pretty-entities): the core asks
	                              syntax_conceal only when it is not 0 */
	int y, x, h, w;
	int name, namew;           /* the columns of its status line with the name, as drawn last; namew 0: it cannot be moved */
	int set_want;              /* w_set_curswant left by the wheel while not current: keys takes it when it is */
	struct Frame *frame;       /* its leaf in the layout */
	ToolPane *pane;            /* set by core_pane(): the window keeps its width ('winfixwidth') or,
	                              with how 'j', its height ('winfixheight') when others are split,
	                              closed or evened out; NULL: an ordinary window */
	/* CTRL-O CTRL-I, oldest first.  :bd forgets the buffer's entries in the
	   current window only (do_buffer_ext); other windows may keep a buffer
	   :bd deleted, which stays allocated (unlisted) */
	struct { Buf *buf; Mark m; } jump[JUMPLIST_SIZE];
	int njump, jumpidx;
	Mark pcmark;                /* the '' and `` mark (w_pcmark) */
	int changeidx;             /* where g; and g, are in buf's change list (w_changelistidx) */
	/* the window's folds (fold.h): the core makes, splits (fold_dup),
	   updates and frees them; keys reads them with fold_closed() and runs
	   fold_cmd() for the z keys */
	struct Fold *fold;
	struct Win *next;          /* window order: top left to bottom right (CTRL-W w) */
} Win;

/* A tab page (Neovim's tabpage_T).  The window backends show each in its own
   OS window (Emacs's frames, SPC 5); the terminal shows the current one, with
   Neovim's tabline.  As Neovim keeps curwin and firstwin for the current tab
   page, the current one's windows are in Editor (win, prev, wins, layout); a
   tab page that is not current keeps them here (leave_tabpage(),
   enter_tabpage()). */
typedef struct Tab {
	Win *win, *prev, *wins;
	struct Frame *layout;
	int rows, cols;            /* its OS window's size in cells */
	int id;                    /* the backend's handle for its OS window, from 0, never reused */
	char key;                  /* SPC 5 {key} enters it: the first free letter but SPC 5's f, m, n
	                              and o when made (0 past 22 tab pages); SPC 5 n {letter} changes it */
	struct Tab *next;          /* tab page order (gt) */
} Tab;

/* One line of the completion popup (Neovim's complete-items); kind and
   menu may be NULL. */
typedef struct { const char *word, *kind, *menu; } PumItem;

typedef struct Editor {
	Buf *buf;                  /* the current window's buffer (curbuf) */
	Win *win;                  /* the current window (curwin) */
	Win *prev;                 /* the previous window (CTRL-W p), or NULL */
	Buf *bufs;                 /* every buffer, by number */
	Win *wins;                 /* every window, in window order */
	struct Frame *layout;
	struct Frame *drag;        /* the mouse holds the line after this frame (core_drag_start()), or NULL */
	Win *carry, *onto;         /* the window the mouse holds by its name (core_carry()) and the one it would drop on, or NULL */
	int dock;                  /* where on onto: 'H' 'J' 'K' 'L' that side, 'x' the two swap */
	Tab *tab;                  /* the current tab page (curtab) */
	Tab *tabs;                 /* every tab page, in order (first_tabpage) */
	/* the terminal: one screen for every tab page, which shows Neovim's
	   tabline ('showtabline' 1) and takes the screen's size on entering
	   (enter_tabpage()); 0 for the window backends, where each tab page is
	   its own OS window of its own size */
	int tabline;
	int rows, cols;            /* screen size: 24 x 80 (Neovim's default) until a draw sets it */
	int mode;
	KeyState ks;
	int ai;                    /* autoindent just inserted, nothing typed after it */
	int cmdtype;               /* ':', '/' or '?' */
	char cmd[256];
	size_t cmdlen, cmdpos;     /* command line bytes, the cursor in them */
	char msg[256];
	int quit;
	const PumItem *pum;        /* completion popup items (the caller's), or NULL */
	int npum, pumsel;          /* how many, which is selected (-1 none) */
	size_t pumcol;             /* byte in the cursor line where the completed word starts */
	Win *pop;                  /* the float core_float shows, or NULL */
	/* bytes [a, z) of buffer b drawn underlined: the Lean abbreviation
	   being typed (snip.h), VS Code's decoration of it; b NULL: none */
	struct { const Buf *b; size_t a, z; } under;
	unsigned char *lb;         /* scratch copy of one line */
	size_t lbcap;
	/* Neovim's mouse_dragging: while the mouse drags Visual mode on (keys
	   set it), 'scrolloff' is dragging - 1 where update_topline() looks */
	int dragging;
	/* the system clipboard, the backend's (backend.h); NULL: none, as
	   Neovim without a clipboard provider (tests, the conform driver) */
	int  (*clip_set)(const char *s, size_t n);
	long (*clip_get)(char *buf, size_t max);
} Editor;

/* Set by any package when what is shown changed between keys (a picker's
   list, a git refresh, a language server's reply): main.c redraws after the
   loop and clears it.  One flag for every package, defined in the core. */
extern int core_changed;
/* keys runs what was typed at the other cursors (Neovim's mc_replaying()):
   those edits leave `. and the change list (changed_common()) alone */
extern int core_mc_replay;
/* an error message (E486: ...) came: keys.c ends a macro at it, as emsg()
   does, and clears it before each key */
extern int core_error;
/* an operator of several edits runs: `. and the change list wait for its
   core_changed_lines(), which clears this */
extern int core_changing;

/* The first buffer, on path, in the first window.  0 ok, -1 error (msg set). */
int  core_open(Editor *e, const char *path);
void core_free(Editor *e);

/* The current buffer (e->buf) and the cursor of the current window (e->win). */
size_t core_lines(const Editor *e);
size_t core_line_start(const Editor *e, size_t l);
size_t core_line_len(const Editor *e, size_t l);    /* bytes, without '\n' */
/* Line l's bytes, valid until the next call. */
const unsigned char *core_line(Editor *e, size_t l, size_t *len);
/* Replace ndel bytes at pos by ins, recording it for undo.  Other windows
   on the buffer keep their cursor and top line on the same text (Neovim's
   mark_adjust()).  0 ok, -1 out of memory. */
int  core_edit(Editor *e, size_t pos, size_t ndel, const char *ins, size_t nins);
/* core_edit() of text put characterwise, as do_put() puts it, which runs no
   mark_adjust() for the line it puts into: that line's marks stay on it, also
   where whole lines go in at its start. */
int  core_put(Editor *e, size_t pos, size_t ndel, const char *ins, size_t nins);
/* Delete lines [a, z); deleting all leaves the empty buffer.  0 ok, -1 out of memory. */
int  core_delete_lines(Editor *e, size_t a, size_t z);
/* Neovim's u_save(line - 1, line): an undo step starts at line (0-based)
   even if nothing changes, saving no text.  A new group saves a-z, < and >
   as they are now, for undo to bring back (u_savecommon()).  Keys call it
   for u_save_cursor() and u_save_gap().  -1 with E21 in a 'nomodifiable'
   buffer (u_savecommon()'s undo_allowed()), else 0. */
int  core_u_save(Editor *e, size_t line);
/* MODIFIABLE(curbuf): 0 with E21 in a 'nomodifiable' buffer, which keys ask
   before Insert mode (nv_edit(), nv_Replace(), op_delete()) */
int  core_modifiable(Editor *e);
/* A join (J, gJ, Backspace or Delete over a line break, a charwise delete
   across lines) about to be made: marks at or after column mincol of line
   move by line_amount lines and col_amount columns, as Neovim's
   mark_col_adjust(), with spaces_removed as do_join() passes it.  Keys call
   it before the core_edit that joins, with the line numbers before it, as
   do_join() calls mark_col_adjust() before del_lines(), after core_u_save;
   line_amount < 0 also marks the step a join, so undo and redo count the
   joined line as changed (do_join's u_save) when placing the cursor;
   line_amount 1 after the core_edit that splits a line moves the marks past
   mincol to the new line, as open_line()'s OPENLINE_MARKFIX does (thread
   0's, agreed). */
void core_mark_join(Editor *e, size_t line, size_t mincol, long line_amount, long col_amount, int spaces_removed);
/* Neovim's setpcmark(): the cursor becomes the '' mark and the newest jump,
   the oldest falling off a full list; keys call it before a jump (G, gg,
   searches), the core before its buffer commands. */
void core_setpcmark(Editor *e);
/* One undo or redo step (redo 2: g+, a step forward in time, as
   undo_time()), placing the cursor as u_undoredo() does; the caller
   recomputes the wanted column once its count is done, even on failure.
   1 if the step invalidated Neovim's cached cursor column, 0 if not, -1 if
   there was nothing to undo or redo. */
int  core_undo(Editor *e, int redo);
int  core_modified(const Buf *b);
/* Writes buffer b (:w on e->buf, or each of :wa).  0 written, -1 not (msg set). */
int  core_write(Editor *e, Buf *b, int force);
/* :wa: every buffer with changes (Davy, 2026-12-23). */
void core_write_all(Editor *e, int force);
/* A buffer's watch fd is readable: an outside change is noted, and warned
   at the buffer's next edit (W11); the file manager reads its directories
   again (tools_watch). */
void core_watch(Editor *e, int fd);
/* b's watch on path's directory (file_watch), read by core_watch; a NULL
   path gives it back.  0, or -1 with no watch. */
int  core_buf_watch(Editor *e, Buf *b, const char *path);
void core_msg(Editor *e, const char *fmt, ...);
/* Screen column where byte col of line l starts. */
size_t core_vcol(Editor *e, size_t l, size_t col);
/* Byte column in line l under screen column v (last char if past the end;
   the end of line if past_end). */
size_t core_col_at(Editor *e, size_t l, size_t v, int past_end);
size_t core_first_nonblank(Editor *e, size_t l);
void core_clamp(Editor *e);                   /* keep the cursor on a character in normal mode */
/* cursor_down_inner() and cursor_up_inner() in the current window (n < 0
   up): the line n lines from line, a closed fold counting as one line;
   going up a fold is entered at its first line, except in Insert mode for
   the last step, which opens it.  Keys' j and k use it too. */
size_t core_line_step(Editor *e, size_t line, long n);
/* want = the cursor's screen column; on a tab in normal mode the tab's last
   cell, where Vim shows the cursor */
void core_set_want(Editor *e);
/* Scroll the current window so the cursor is in view with scrolloff
   (update_topline() and curs_columns()), and outside Insert and
   Command-line mode look at its view again as win_update() does when it is
   drawn.  keys_feed calls it after every key, where Neovim's normal_check()
   and edit() call update_topline() (thread 0's, agreed). */
void core_update(Editor *e);
/* The rows [r1, r2) whose foldexpr may have changed (syntax_update's):
   fold_update on each window of b, as Neovim's foldUpdate() after
   changed_lines().  In Insert mode the rows wait until it ends (foldUpdate
   skips Insert mode for expr folds; vim.treesitter.foldexpr() catches up on
   InsertLeave), when core_update runs them. */
void core_folds(Editor *e, Buf *b, size_t r1, size_t r2);
/* syntax_update on b, then core_folds with its rows; what syntax_update says */
int  core_parse(Editor *e, Buf *b, int (*stop)(void));
/* A z fold command: fold_cmd() on the current window's folds at line,
   count times; when it changed a fold the view is redone, as Neovim's
   fold commands call changed_window_setting().  0, or -1 for "E490: No
   fold found" (also when the window has no folds).  Keys calls this, not
   fold_cmd(). */
int  core_fold(Editor *e, int op, size_t line, long count);
/* The cursor to line, byte col (0-based; past the end clamped to the last
   line and its end, as check_cursor()), the wanted column set from it, then
   core_update: the one way a picker, git, the infoview or :make jump to a
   position. */
void core_goto(Editor *e, size_t line, size_t col);
/* set_topline(): w's view starts at line top (the first line of a closed
   fold there); the next core_update checks it as Neovim's update_topline()
   does, scrolling only if the cursor is out of view. */
void core_set_top(Win *w, size_t top);

/* Buffers.  :e path, with force (:e!) dropping changes; path NULL is :e
   (load the file again) and "" is :enew.  The window's cursor goes back
   where it last was in that buffer.  0 ok, -1 not (msg set). */
int  core_edit_file(Editor *e, const char *path, int force);
int  core_buf_goto(Editor *e, int nr);        /* :b N */
/* Every text a crash left that no editor holds (journal_left()): with open
   each as a buffer, msg how many or what went wrong with one, else msg says
   how many there are, before what it says already.  Neovim's swap files, those
   of buffers without a name too: nvim -r lists them and :recover opens one.
   Here a start lists them unasked and one key opens them all.  How many. */
int  core_left(Editor *e, int open);
/* :badd: the buffer of file path, made and listed if there is none, its file
   read when a window first shows it (a network folder may be gone).  NULL
   out of memory. */
Buf *core_buf_add(Editor *e, const char *path);
/* b current without a jump (buflist_getfile() without GETF_SETMARK): CTRL-O
   and CTRL-I to another buffer's entry.  0 ok, -1 not (msg set). */
int  core_buf_enter(Editor *e, Buf *b);
Buf *core_buf_find(Editor *e, int nr);        /* listed buffer nr, NULL if none */
/* b's file is at path now (the file manager moved it): its name, journal,
   watch, language server and grammar, the text and its undo kept.  0, or -1
   b as it was: out of memory, or another buffer has that name. */
int  core_buf_rename(Editor *e, Buf *b, const char *path);
Buf *core_buf_path(Editor *e, const char *path);   /* buflist_findname(): the buffer of file path (by full name, unlisted too), NULL if none */
int  core_buf_next(Editor *e, long n);        /* :bn ]b (n > 0), :bp [b (n < 0) */
/* CTRL-^: the alternate buffer, E23 if none.  Not core_buf_goto: a buffer
   never shown in this window opens on the first non-blank (buflist_getfile,
   then do_ecmd's beginline(BL_WHITE)), where :b puts the cursor at 1,0. */
int  core_buf_alt(Editor *e);
int  core_buf_delete(Editor *e, int nr, int force);   /* :bd */
/* A buffer nobody edits (git status, Lean goals): its text becomes s[0, n)
   with no undo, and every window on it gets line (SIZE_MAX: its own line),
   clamped to the text, at column 0, with top no further down.  A buffer
   whose text came from a file on disk keeps it, and a message says so: a
   late answer never takes its place. */
void core_buf_fill(Editor *e, Buf *b, const char *s, size_t n, size_t line);
/* core_edit on b, which need not be current, as Neovim's
   nvim_buf_set_text(): a group of its own for undo, the other windows'
   cursors moved as mark_adjust() moves them, and a window on b whose cursor
   was on its last line following to the new last line, column 0 (Emacs's
   compilation-scroll-output); the current window keeps its cursor and view
   unless it shows b.  A nomodifiable b refuses with E21, as core_edit
   (thread 0's, agreed 2026-12-02).  0 ok, -1 msg set. */
int  core_buf_edit(Editor *e, Buf *b, size_t pos, size_t ndel, const char *s, size_t n);
/* s[0, n) at the end of b, as core_buf_edit; a nomodifiable b (:make's
   buffer, SQL's results) is written with no undo and no E21, its windows
   following the same way. */
void core_buf_append(Editor *e, Buf *b, const char *s, size_t n);
/* The first window showing buffer nr, as its number in window order (the
   count of core_win_goto(e, 'w', count)), 0 if none: Neovim's bufwinnr(). */
long core_buf_shown(const Editor *e, int nr);
/* The windows on b in every tab page (b_nwindows). */
int  core_buf_nwindows(const Editor *e, const Buf *b);

/* The extra cursors of b (Buf.mc, mclast) follow an edit of bytes
   [pos, pos + ndel) to nins bytes as extmarks do (extmark_splice()); every
   edit calls it, and an edit that moves them itself, as do_join() does. */
void core_mc_follow(Buf *b, size_t pos, size_t ndel, size_t nins);
/* Whether a window of another tab page shows buffer nr where it is seen:
   each tab page is a frame (an OS window of its own) unless the
   terminal's tabline shows one at a time, when none is */
int  core_buf_elsewhere(const Editor *e, int nr);
/* The Visual area's bytes [*a, *z), as Neovim's getregion(): with v from
   one end to the other, the last character whole; with V and CTRL-V the
   whole lines with the last one's break (none after the text's end). */
void core_visual(Editor *e, size_t *a, size_t *z);

/* The mouse (Neovim's mouse.c).  The window of the current tab page at
   screen cell *row, *col (mouse_find_win_inner(); the cell is on the
   screen, as handle_mouse_event() keeps it), NULL on the tabline; *row and *col become relative to its text, so a row of
   h or more is its status line or the command line below, a column of w
   the separator right of it. */
Win *core_mouse_win(Editor *e, int *row, int *col);
/* The buffer position under the current window's text cell row, col
   (jump_to_mouse()): a row above or below the window scrolls it first, as
   a drag past its edge does, and is then its first or last row; *line and
   the screen column *vcol there (mouse_comp_pos()).  1 when below the
   last line. */
int core_mouse_pos(Editor *e, int row, int col, size_t *line, size_t *vcol);
/* The mouse holds the line after window w: its separator (vertical) or its
   status line.  core_drag() moves that line by cells from where it was at
   the press; the windows' sizes come from those at the press, so by 0 puts
   every one back.  Any other change of the layout lets go (drag NULL), and
   the screen's last line, with no window after it, is never held.  even
   (a double click) instead makes the windows along the line equal. */
void core_drag_start(Editor *e, Win *w, int vertical, int even);
void core_drag(Editor *e, int by);
/* The mouse lets go of the line or the window it holds: a tool pane beside
   a line that moved has a size given by hand. */
void core_drag_end(Editor *e);
/* The mouse holds window e->carry by the name on its status line, now over
   cell row, col of the screen: e->onto and e->dock say where core_drop()
   puts it, and drawing shows it.  sway's tiling_drag, as Davy's mockup has
   it (Neovim's mouse moves no window): near a side of another window it
   gets that half, by Neovim's win_splitmove() (a tool pane keeps its size);
   in the middle the two change places, sway's container_swap().  Any change of the layout lets go (carry NULL). */
void core_carry(Editor *e, int row, int col);
void core_drop(Editor *e);
/* changed_lines(): the text changed from line, byte col on, with xtra
   lines more (less when negative); every window on the buffer whose
   cursor is there or after it looks at its view again.  Each edit calls
   it for its own bytes; an operator whose first changed byte may come
   later (~, g?, gu, gU) calls it for where it starts.  `. and the change
   list's newest entry go there. */
void core_changed_lines(Editor *e, size_t line, size_t col, long xtra);

/* Windows.  :sp and CTRL-W s (vertical 0), :vs and CTRL-W v (1); size 0
   leaves it to equalalways.  The new window shows the same buffer and
   becomes current.  0 ok, -1 not (E36, msg set). */
int  core_split(Editor *e, int vertical, int size);
/* :new (vertical 0) and :vnew (1): a split on a new empty buffer, in one
   step, so the new window records no position in the buffer it split from
   (do_ecmd runs with oldwin NULL). */
int  core_new(Editor *e, int vertical);
/* Tool buffer *nr in the current window, or a new one when *nr is 0 or gone;
   *nr becomes its number.  The one way a tool gets a buffer: nobody's text
   (nofile: no journal, never unsaved, never taken for a file opened in its
   window), read-only and without line numbers.  The one exception: Racket's
   interactions are typed in, so racket.c takes nomodifiable back.  0 ok,
   -1 msg set. */
int  core_tool(Editor *e, int *nr);
/* Buffer *nr in tool pane p: the window that shows it, else a split where
   p->how says that shows it (core_tool).  The split has p's size as far as
   the other window keeps room.
   go 0 comes back to the window the call started in (and a buffer already
   shown is left alone), go 1 stays in the new one; go -1 (SPC r) closes
   the window when it is shown, the cursor back where it was (above, when
   it was in it), else is go 0.  0 ok, -1 msg set. */
int  core_pane(Editor *e, int *nr, ToolPane *p, int go);
/* A new tab page after the current one, made current (win_new_tabpage()):
   path NULL copies the current window into it (SPC 5 2, Emacs's make-frame,
   Neovim's :tab split); "" is :tabnew's empty buffer; a name is SPC 5 f and
   :tabnew {file} (then do_ecmd()).  0 ok, -1 error (msg set). */
int  core_tabnew(Editor *e, const char *path);
/* SPC 5 0 and :tabclose (t NULL: the current one); the OS window's close
   button (KEY_CLOSE) names its t.  The last tab page is not closed: E784,
   as ex_tabclose() (the close button still quits, keys' doing).  0 ok, -1
   error (msg set). */
int  core_tabclose(Editor *e, Tab *t);
/* SPC 5 1 and :tabonly. */
int  core_tabonly(Editor *e);
/* Makes t current (goto_tabpage_tp()): SPC 5 o, gt, {n}gt, and the OS
   focusing another window (Emacs's handle-switch-frame). */
void core_tab_enter(Editor *e, Tab *t);
/* CTRL-W T (n 0): the current window into a new tab page (do_window() 'T').
   SPC 5 m {n}: into tab page n instead (DESIGN.md "New approaches" row, with
   the frames package).  0 ok, -1 error (msg set); a window alone in its
   tab page stays, with "Already only one window" and 0, as do_window()
   'T'. */
int  core_win_to_tab(Editor *e, int n);
/* :q, :close, CTRL-W c and q: close the current window.  Closing the last
   one quits (quit set), unless its buffer is modified and !force (E37), or
   another is (E162): that one is shown.  force drops the changes of the
   current buffer, unless another window shows it, and no other's.  0 ok,
   -1 not (msg set). */
int  core_close(Editor *e, int force);
int  core_only(Editor *e);                    /* :only, CTRL-W o */
/* CTRL-W h j k l (count windows away), w W (count: to window count),
   t b p.  0 ok, -1 no such window. */
int  core_win_goto(Editor *e, int how, long count);
/* CTRL-W x (count: with window count), r R (rotate count times),
   H J K L (to the far edge, full size).  0 ok, -1 not (msg set). */
int  core_win_move(Editor *e, int how, long count);
/* CTRL-W + - (vertical 0) and > < (1) by n; with set, CTRL-W _ and | to
   size n (0 = as large as possible). */
void core_resize(Editor *e, int vertical, long n, int set);
void core_equal(Editor *e);                   /* CTRL-W = */
/* CTRL-W m: the current window over the whole frame, or back in its place,
   as tmux's zoom: every other window keeps its size, and any change of the
   layout or the current window, or a look for a neighbour (CTRL-W h j k l),
   puts it back first.  Nothing with one window. */
void core_zoom(Editor *e);
/* the zoom over, if there is one: for a command whose output goes to a tool
   pane that may be open and hidden */
void core_unzoom(Editor *e);
/* :set wrap (1), :set nowrap (0): even an unchanged value redoes the view
   (changed_window_setting()) and curswant, unless the cursor is after $. */
void core_set_wrap(Editor *e, int on);

/* Scrolling the current window, as Neovim's move.c; the cursor stays in
   view.  CTRL-E (n > 0) and CTRL-Y (n < 0): n lines; CTRL-D (dir 1) and
   CTRL-U (-1): a count sets win->scroll; CTRL-F (1) and CTRL-B (-1): count
   pages; zt zz zb: how 't' 'z' 'b'.  The half and page scrolls return 0,
   or -1 when they could not move (Neovim beeps, which ends a macro or
   mapping); CTRL-E and CTRL-Y never beep (measured, PR 11's review). */
void core_scroll(Editor *e, long n);
int  core_scroll_half(Editor *e, int dir, long count);
int  core_scroll_page(Editor *e, int dir, long count);
void core_scroll_cursor(Editor *e, int how);
/* The wheel over window w, which stays as current as it was
   (nv_mousescroll()): n lines as CTRL-E (n > 0) and CTRL-Y do, or with
   horiz its leftcol to n (do_mousescroll_horiz(), set_leftcol(); none with
   'wrap'): a cursor line shorter than that first gives the cursor to the
   longest line in view, then the cursor moves into view.  1 when it moved
   there (w_set_curswant). */
int  core_wheel(Editor *e, Win *w, int horiz, long n);
/* The line H, M or L goes to (how 'H' 'M' 'L'; count lines from the top or
   bottom).  so: apply scrolloff (cursor_correct()); nv_scroll() passes 0
   while an operator is pending, so d L reaches the last line shown. */
size_t core_screen_line(Editor *e, int how, long count, int so);
/* gj and gk: n screen lines down (n < 0 up), keeping the wanted column.
   0 ok, -1 at the first or last screen line. */
int  core_screen_move(Editor *e, long n);

/* The completion popup (pum_display()): n items, item sel selected (-1
   none), the completed word starting at byte col of the cursor line.  The
   items stay the caller's until the next call; n 0 hides the popup. */
void core_pum(Editor *e, const PumItem *items, int n, int sel, size_t col);

/* Neovim's LSP float (vim.lsp.util.open_floating_preview(), focusable
   false): the lines of s[0, n), Markdown when md (drawn as a Markdown
   buffer is) or plain text, in a window next to the cursor, replacing the
   last one; on the other side of the cursor than the completion popup, or
   beyond the popup, at that side's far end, where more rows are left, and
   over its far half only where neither has five.  It
   closes when the cursor moves or leaves its window (close_events
   CursorMoved, CursorMovedI, BufLeave) or s is NULL.
   face: NULL, or one FACE_* per byte of s, 0 keeping the float's own
   (NormalFloat or Markdown's): the one way to colour a float. */
void core_float(Editor *e, const char *s, size_t n, int md, const unsigned char *face);

/* Tab page t's window title into b[0, max), max at least 64: Neovim's default
   'titlestring', then the page's SPC 5 letter, "main.c + (~/app) - homeros [a]".
   UTF-8 without control characters, whatever the file's name holds. */
void core_title(const Editor *e, const Tab *t, char *b, size_t max);
/* Draw tab page t's windows (NULL: the current one's) with their status
   lines, the command line and the popup into g; the layout takes g's size.
   Allocates nothing. */
void core_draw(Editor *e, Tab *t, Grid *g);
#endif
