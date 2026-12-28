/* Vim keys: the grammar from keys to core calls, ported from Neovim 0.12 in
   src/keys/ (package 5) and checked against nvim --headless
   (tools/conform.py); src/keys/README lists what is not built yet. */
#ifndef KEYS_H
#define KEYS_H
#include <stddef.h>
#include "grid.h"

/* A key is a Unicode code point (control keys as their ASCII code, so Esc is
   27, CTRL-R is 18) or one of these. */
enum {
	KEY_UP = 0x110000, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
	KEY_RESIZE,
	KEY_MOUSE_LEFT, KEY_WHEEL_UP, KEY_WHEEL_DOWN,   /* what a mouse key is (key_mouse) */
	KEY_CLOSE,           /* a window was asked to close (its X button, Alt-F4): :tabclose for its tab page, :qa for the last */
	KEY_DEL,             /* x in normal mode; in insert mode ins_del() */
	KEY_S_TAB,           /* Shift-Tab: a snippet's previous stop, else a Tab in insert mode */
	KEY_CTRL_DOT,        /* Ctrl+.: opens and closes the terminal (tools_key) */
	KEY_F5,              /* runs the SQL buffer or its selection (sql_key; SSMS), else the debugger's */
	KEY_F8,              /* opens and closes the SQL object explorer (sql_key; SSMS) */
	KEY_F9, KEY_F10, KEY_F11, KEY_S_F5, KEY_S_F11, KEY_C_F10, KEY_CS_F10, KEY_CS_F9,   /* the debugger's (debug_key; Visual Studio) */
	KEY_HOME, KEY_END, KEY_PGUP, KEY_PGDN,
	/* the Pause/Break key, alone or with Alt (SSMS's Alt+Break): cancels the
	   SQL run (sql_key), as Ctrl-C does while one runs.  Ctrl+Break is
	   Windows' Ctrl-C, and a terminal sends no key for it */
	KEY_BREAK,
	/* the system focused another OS window: keys ends insert mode, Visual
	   mode and a half-typed command, as Esc would without the beep
	   (leave_tabpage() resets Visual; insert state belongs to the window
	   left); main.c then calls core_tab_enter for that window's tab page */
	KEY_FOCUS,
	/* from window -1: the system answered the oldest raise still asked
	   (Wayland's sync done after the activate; on Windows right after
	   SetForegroundWindow); main.c then knows a KEY_FOCUS left is the user's
	   (Focus.tla) */
	KEY_RAISED,
	KEY_MOUSE_DRAG, KEY_MOUSE_RELEASE,   /* the left button moved while held, let go */
	KEY_WHEEL_LEFT, KEY_WHEEL_RIGHT,     /* the wheel sideways: Neovim's <ScrollWheelLeft> and <ScrollWheelRight> */
	/* (key_mouse() keeps 32 values for what a mouse key is, counted from
	   KEY_MOUSE_LEFT: the last mouse kind must stay within them) */
	/* the first mouse key: each carries its cell, as Neovim's input
	   carries <LeftMouse><col,row>, since keys queued before a draw would
	   otherwise all find the last one */
	KEY_MOUSE = 0x200000,
	/* A paste (the terminal's bracketed paste): KEY_PASTE_START, KEY_PASTE
	   + each byte of its text (line breaks as '\n'), KEY_PASTE_END + how
	   many they were.  As keys, so one cannot overtake what was typed
	   before it, and "." and macros hold it as Neovim's do
	   (K_PASTE_START); the length, so one that lost bytes to a full queue
	   is dropped whole.  Every other reader of keys sees only the end,
	   once the text is all there. */
	KEY_PASTE = 0x40000000, KEY_PASTE_START = KEY_PASTE + 256, KEY_PASTE_END,
	KEY_CTRL_C = 3, KEY_TAB = 9, KEY_ENTER = 13, KEY_CTRL_R = 18,
	KEY_CTRL_Z = 26, KEY_ESC = 27, KEY_BS = 127
};

/* The mouse key of what (KEY_MOUSE_LEFT, KEY_MOUSE_DRAG, KEY_MOUSE_RELEASE,
   KEY_WHEEL_UP, _DOWN, _LEFT, _RIGHT) at cell row, col of the window
   input names, each kept to 0 to 4095 (a drag goes on outside the window;
   the core keeps it to the screen), and its parts */
static inline int mouse_cell(int v) { return v < 0 ? 0 : v > 4095 ? 4095 : v; }
static inline int key_mouse(int what, int row, int col) { return KEY_MOUSE + ((mouse_cell(row) * 4096 + mouse_cell(col)) * 32 + what - KEY_MOUSE_LEFT); }
static inline int mouse_what(int k) { return KEY_MOUSE_LEFT + (k - KEY_MOUSE) % 32; }
static inline int mouse_row(int k) { return (k - KEY_MOUSE) / 32 / 4096; }
static inline int mouse_col(int k) { return (k - KEY_MOUSE) / 32 % 4096; }

/* The key state the core draws (one per editor: Neovim has one typeahead).  Visual mode is
   MODE_NORMAL with a selection and replace mode is MODE_INSERT that
   overtypes, so the core's modes and clamping stay as they are.  The pending
   command, count, registers, dot repeat and macros are global in Neovim (one
   typeahead, one register set), so they stay inside keys.c. */
/* An area of the buffer the core draws over its text: type 0 none, 'v'
   (l1,c1 to l2,c2 inclusive, byte columns on a character's first byte),
   'V' (lines l1 to l2) or 22 (a block: c1 to c2 are screen columns). */
typedef struct { int type; size_t l1, c1, l2, c2; } KeyArea;
typedef struct {
	int visual;          /* 0, 'v', 'V' or 22 (CTRL-V); the cursor is one end */
	size_t vline, vcol;  /* the selection's other end */
	int replace;         /* insert mode overtypes (R) */
	int recording;       /* the register a macro is recorded into (reg_recording()), 0 none */
	int executing;       /* a macro register is being replayed (reg_executing()) */
	int space;           /* Neovim's inserted_space: a space typed on its own */
	int batch;           /* inserting typeahead as one string (Neovim's insertchar()) */
	KeyArea yank;        /* the area just yanked, '[ to '] (a block's columns
	                        as getregionpos() gives them: the marks' leftmost
	                        virtcol and the register's width), flashed for
	                        150 ms (vim.hl.on_yank) in IncSearch */
	KeyArea inc;         /* the match :s with the c flag asks about (later
	                        'incsearch' while / or ? is typed), IncSearch;
	                        type 'v' while on */
	int pending;         /* a command is half typed: a count, register, operator or its
	                        character (what showcmd shows); the conform driver ends it
	                        with Esc, as feedkeys(..., 'x') does */
} KeyState;

struct Editor;
struct Win;
/* pending: more keys are already waiting (typeahead), which changes how
   Neovim inserts plain characters */
void keys_feed(struct Editor *e, int key, int pending);
/* A typed key, for main.c: an open picker (tools_key), git (git_key), then
   Davy's Normal-mode maps (FEATURES.md 4: Space as leader, - for oil), then
   keys_feed.  While a command or a map is half typed (ks.pending) the key
   goes to the map, if one is incomplete, or straight to keys_feed */
void keys_input(struct Editor *e, int key, int pending);
/* A hidden answer on the message line: prompt, then a dot for each
   character typed, never the characters, which go to no history and no
   register; Enter calls fn with the text (zeroed after), Esc or Ctrl-C
   drop it.  Every key goes to it until then (the connections file's
   missing password, package 22's: SSMS's Connect dialog). */
void keys_secret(struct Editor *e, const char *prompt, void (*fn)(struct Editor *e, const char *text));
/* A prompt's answer to a KEY_PASTE_END: the paste's first line put after
   b[0..n), as much as fits in max bytes and whole characters; the new n */
size_t keys_pasted(char *b, size_t n, size_t max);
/* which-key's panel: the maps that complete what keys_input holds, drawn
   200 ms after it began waiting (core_changed then says so).  main.c,
   after tools_draw (over the start screen).  No allocation. */
void keys_draw(struct Editor *e, Grid *g);
/* BufWritePre, Davy's after/ftplugin/sql.lua: every .sql buffer is
   formatted (Bombus; Davy, 2026-12-04), a SystemVerilog or Verilog buffer
   (Verible) when a .slang is in its directory or one above.  core_write calls
   it first with b current, so every write formats, whoever writes. */
void keys_write_pre(struct Editor *e);
/* 'hlsearch' (FEATURES.md 1): the next match of the last search pattern
   that covers line `line` of window w at or after byte col there: 1 and
   its bytes [*s, *z) on this line, 2 when the whole match (on any of its
   lines) holds w's cursor, Neovim's CurSearch (a match from an earlier line starts at
   0; one that takes the line break ends at the line's length + 1, its cell
   after the last character; an empty match draws one character, the line
   break's cell at the end), or 0 for none and while :noh or CTRL-L hides
   them until the next search.  The core calls it for each line of w it
   draws, from col 0 and then from *z (one character on after an empty
   match), and draws Search for 1, CurSearch for 2.  It
   runs in the redraw path: after the pattern's compile, only the keys'
   line copies grow, to the longest line drawn, then stay
   (tests/test_keys_ex.c). */
int  keys_hl(struct Editor *e, const struct Win *w, size_t line, size_t col, size_t *s, size_t *z);
/* 1 if a keys_hl() since the last call gave up at 'redrawtime' (its
   window's frame ran out of time, so later lines lose their matches, but
   a short one, matched before the clock is read, keeps its own), then
   0 until one gives up again: the line memo's check (draw.c) compares
   no frame whose two draws ran out at different lines. */
int  keys_hl_late(void);
/* Visual mode set from outside keys (git's views, magit's region): mode 0
   ends it as Esc does (end_visual_mode), with no key recorded; 'v', 'V'
   or 22 keeps or starts that mode with its other end at line `line`,
   column 0, the cursor where it is.  e->ks is updated.  Not e->ks.visual
   directly: keys rewrites it from its own state after every key. */
void keys_visual(struct Editor *e, int mode, size_t line);
#endif
