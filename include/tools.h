/* Daily tools (package 15, src/tools/): the pickers (snacks.picker in
   Davy's Neovim config: SPC ff smart, fg grep, "," buffers, fr registers,
   the dashboard's files and recent; SPC pp projects; SPC s s the
   server's workspace symbols, live), over the
   current file's git project (projectile's root), else the cwd; the
   dashboard and the
   file manager (oil.nvim: SPC e (Davy's dired), -, SPC pv); later the
   terminal, SQL, debugger and Claude.  A picker's
   list that changes between keys (rg output arriving) sets core_changed. */
#ifndef TOOLS_H
#define TOOLS_H
#include "grid.h"
#include "lsp.h"
struct Editor;
struct Buf;

enum { PICK_SMART, PICK_GREP, PICK_BUFFERS, PICK_REGISTERS, PICK_FILES, PICK_RECENT, PICK_SNIPPETS, PICK_SQL, PICK_PROJECTS, PICK_SELECT, PICK_SYMBOLS };
int  tools_pick(struct Editor *e, int what);        /* 0 ok, -1 msg set */
/* vim.ui.select as snacks' picker takes it over (ui_select, on in Davy's
   config): the n items in order under title, matched as typed; Enter calls
   fn with the item's index, closing calls nothing.  The items are copied.
   0 ok, -1 msg set. */
int  tools_select(struct Editor *e, const char *title, const char *const *item, int n, void (*fn)(struct Editor *e, int i));
/* Every key goes here first (main.c), except while a command is half typed
   (e->ks.pending): 1 if an open picker took it (or :make's buffer, Enter),
   0 at once otherwise. */
int  tools_key(struct Editor *e, int key);
/* 1 while the terminal (Ctrl+.) is open: it takes every key, Ctrl+Z too,
   so main.c does not suspend the editor (Neovim's :terminal, Ghostty). */
int  tools_term(void);
/* 1 while a picker or the terminal is open: tools_key takes every key. */
int  tools_open(void);
/* The open picker over the windows, right after core_draw.  No allocation. */
void tools_draw(struct Editor *e, Grid *g);
/* Opens buffer "oil:///abs/dir/" (oil's name); dir NULL is the current
   file's directory.  0 ok, -1 msg set. */
int  tools_oil(struct Editor *e, const char *dir);
/* oil's buffer-local normal-mode keys (Enter C-s C-h C-t _ q C-c C-l), and
   the answer to its confirmation float: tools_key asks it first.  1 taken. */
int  tools_oil_key(struct Editor *e, int key);
/* CursorMoved, after each key: the file manager keeps the cursor on a
   name (oil's constrain_cursor "editable"). */
void tools_moved(struct Editor *e);
/* :w of an oil:// buffer applies its edits (oil's BufWriteCmd); core_write
   calls it.  0 ok, -1 msg set. */
int  tools_write(struct Editor *e, struct Buf *b);
/* The dashboard (snacks.dashboard as my-nvim sets it up): over the empty
   first window when homeros starts without a file, until that window shows
   another buffer or the buffer changes.  It takes keys through tools_key
   and draws in tools_draw.  start_ns: when main() began (TIME_UTC), for its
   "loaded in" line; 0 (:Dashboard, SPC D) keeps the time measured at
   startup (thread 0's, agreed). */
void tools_dash(struct Editor *e, long long start_ns);
/* row of its cat and frog asleep, for Git's empty inbox: 0 past the last,
   else the bytes put in text with their faces (at most 256) */
size_t tools_asleep(int row, char *text, unsigned char *face);
/* :make cmd (Neovim's :make and quickfix list; Emacs's compile buffer):
   the shell ('shell' -c, cmd.exe /s /c on Windows) runs cmd in the current
   directory, its output shown as it comes in a buffer of its own in a
   window below, the errors it names (path:line[:col], path(line[,col]), a
   C:\ path whole) the quickfix list; Enter on one of its lines opens that
   error.  cmd NULL or "" runs the last command again (SPC cC); while its
   buffer is in a window every write does too (focus's runner).  0 ok, -1
   msg set. */
int  tools_make(struct Editor *e, const char *cmd);
/* SPC m and its key (m build, g configure, b build type, r run, d debug,
   t target, T test, n the test at the cursor (C#); F5 with no debugging
   session is SPC m d, Visual Studio's F5) in a C or C++ buffer, or :CMake
   cmd (key 0): Davy's my-nvim,
   lua/config/cmake.lua and ftplugin/cpp.lua.  cmd's first word is build
   (or none; configuring first without build/CMakeCache.txt), configure
   (cmake -S . -B build with the build type and compile_commands.json, -G
   Ninja for a new build directory when ninja is on $PATH), clean, type (a
   picker of the four build types, then configure; Debug at first, per
   project), target (the executables of CMake's File API reply: the only
   one, or a picker; kept until the next configure or another build
   directory), run (build, then the
   target, the rest of cmd its arguments, on a pseudo-terminal of its own
   below the windows, in the project's root), debug (as run, but the target
   and its arguments go to debug_start, in the editor's directory), test
   (build, then ctest --output-on-failure, the rest of cmd its arguments)
   or info,
   for the project: the topmost directory of the unbroken chain of
   CMakeLists.txt above the buffer.  Its build directory is build, or the
   one its .clangd names (CompilationDatabase, a relative path of letters,
   digits and . _ / -, quoted or not, as build-clang or ../out); any other
   value gives build without a message, and :CMake info shows it: an absolute
   path, which clangd takes, as every use here joins the directory to the
   root and gives it to the shell unquoted, and ".", which would build among
   the sources.
   They run as tools_make does, in that directory; a write or
   SPC c C builds again without running.  Outside a project SPC m m,
   m r and m d compile the file alone (gcc/clang/cl, C23 or C++23,
   warnings, -g) into stdpath("state")/cpp/<name>-<hash of its path>; m r
   and m d write it first, m r runs it in its directory, m d debugs it.
   In a C# buffer the same keys and words drive the dotnet CLI on Visual
   Studio's solution, the nearest directory above with a .slnx or .sln
   (else with a .csproj, a project alone): build, clean and test with -c
   and the configuration, test also with the rest of cmd as arguments,
   configure is dotnet restore, type picks Debug or Release, target the
   startup project (the solution's projects whose OutputType, else the
   nearest Directory.Build.props', any case, is Exe or WinExe, or with
   none whose SDK is Web or Worker; not tests), a
   root holding both a CMakeLists.txt and a solution keeping one of each,
   run builds, then dotnet run --no-build of it in its directory, debug
   says there is no C# debugger yet.  SPC m n (Visual Studio's Run Tests in
   a test): dotnet test of the method, else class, holding the cursor by
   the language server's symbols (lsp_locs' a and z), as a --filter on its
   full name.
   In a C++ buffer m n builds the target m t chose, alone, and runs its
   GoogleTest at or above the cursor.  In a file under tests/queries/ of a
   repository with tests/clickhouse-test (ClickHouse's) m n runs that test
   with it, and m a copies the .stdout it left over the .reference, as
   clickhouse-test --record writes one; a test that passed leaves none,
   and then nothing is written (thread 0's, agreed 2026-12-27).
   In a .zig buffer the keys m, r, t and n drive zig instead (FEATURES.md
   F5.8), the file written first: under the nearest build.zig zig build,
   zig build then zig build run on the pseudo-terminal, zig build test;
   a file alone zig build-exe into stdpath("state")/zig/, then that
   binary, zig test, in its directory; n zig test on the file with
   --test-filter the test the cursor is in (none: a message).
   0 ok, -1 msg set. */
int  tools_cmake(struct Editor *e, int key, const char *cmd);
/* The next place a compiler or a test names in s[0, n), from *at on: the
   path [a, z), line and column from 1, and msg, where the rest of the line
   starts.  path:line[:col] (gcc, clang, rustc's " --> ", Lean, grep -n),
   path(line[,col]) (MSVC, dotnet), path(line:col) (odin) and path:line N
   (a .NET stack trace); a drive letter (C:\x) is part of the path.  1, *at
   moved past it; 0 none left.  Whether the file exists is the caller's to
   ask: many are no place at all ("12:30:05"). */
typedef struct { size_t a, z, msg; long line, col; } Place;
int  tools_place(const char *s, size_t n, size_t *at, Place *p);
/* the command :make last ran, NULL if none: SPC cc offers it for editing,
   as Emacs's compile offers compile-command */
const char *tools_make_last(void);
/* f (n bytes) without the directory cwd (k bytes) and its separator when
   it is inside it, n updated: the picker's and :make's lists show paths
   so, and the debugger sends a breakpoint's file so */
const char *path_rel(const char *cwd, size_t k, const char *f, size_t *n);
/* ]q (n > 0), [q (n < 0): the quickfix error n entries on, as :cnext and
   :cprevious; E42 without errors, E553 past the end.  0 ok, -1 msg set. */
int  tools_qf(struct Editor *e, long n);
/* What a language server's lsp_locs gave (v, n > 0): with list 0 one
   place opens in the current window, the '' mark left behind
   (vim.lsp.buf's get_locations); else they become the quickfix list,
   shown in :make's window, which becomes current (setqflist() and
   botright copen), the names relative to the current directory; list 2:
   the quickfix list alone, no window and nothing opened, for tools_qf(e, i
   + 1) to go to entry i. */
void tools_locs(struct Editor *e, const LspLoc *v, int n, int list);
/* BufWritePost: core_write calls it after each write. */
void tools_written(struct Editor *e, struct Buf *b);
/* core_watch's fd fd was readable: the file manager's buffers on it are
   read again (oil's watch_for_changes), one with edits when u has taken
   them back (the core calls it then). */
void tools_watch(struct Editor *e, int fd);
#endif
