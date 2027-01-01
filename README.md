# Homeros

A native text editor for one person, Davy. The design, its evidence and its build plan are in [`design/`](design/README.md); the rules every agent follows are in [`CLAUDE.md`](CLAUDE.md).

Build and run: `make && ./homeros FILE` (without FILE it opens on the start screen; `-t` runs it in the terminal).
On NixOS: `nix develop -c homeros-make && ./homeros FILE` (`flake.nix`; CI's `flake` job builds it on every pull request).

## Status on main

Requirement by requirement: [design/FEATURES.md](design/FEATURES.md#status-on-main).

<!-- status:packages -->
Made by `python3 tools/trace.py --write` from `design/status.txt`; edit that file, not this table. built: on main and tested; partial: on main, the note says what is missing; planned: nothing on main; paused: Davy paused the work, the note says what is on main; out: Davy's scope decision.

| Package | Directories | State | On main |
|---|---|---|---|
| 0. Thin editor, headers, harness | `src/str` `src/date` `src/paint` `src/kitten` `src/shada` | built | the headers, the check (make check, make planted) and CI; shared modules: strings, dates, the window painter, the save kitten, recent files |
| 1. Text rope | `src/text` | built | rope, differential fuzzing against an array, Frama-C proofs of its kernels (PR 189) |
| 2. Undo tree and its saved file | `src/undo` | partial | the tree, matched against Neovim's; undo_write and undo_read exist but nothing calls them, so undo is not kept across restarts (F1.6); no :earlier |
| 3. Unicode kernels | `src/uni` | built | graphemes, widths, UTF-16, with Frama-C result contracts |
| 4. Editor core | `src/core` | built | buffers, windows, splits, frames (SPC 5), scrolling, wrapping, folds drawn, conceal, status and command lines, completion popup, floats; traces against Neovim |
| 5. Vim keys | `src/keys` | partial | most of FEATURES.md section 2 against nvim --headless; missing are :g, :norm, :d, :y, :set, :earlier, :later, :sp, :vs, :b, a bar between commands, the ! = and gc operators (= only for Racket) and section 3 but multiple cursors (F3.7) |
| 6. Grid and terminal backend | `src/grid` `src/tty` | built | changed cells in a synchronized update |
| 7. Fonts and shaping | `src/font` | built | FreeType, HarfBuzz, fontconfig and DirectWrite fallback, ligatures |
| 8. Wayland backend | `src/wl` | built | xdg-shell window, frame callbacks, clipboard, pointer, IME, tested under weston; Hyprland gates not yet measured on Davy's machine |
| 9. Win32 backend | `src/win` | built | the window with the shared painter, frame pacing, single instance; tested under Wine, trial builds on Davy's laptop |
| 10. Loop and processes | `src/loop` | built | one poll loop, timers, child processes, Ctrl-C polling |
| 11. Files and crash journal | `src/file` | built | safe save on Linux and Windows, crash journal, external-change warning, autoread |
| 12. Syntax | `src/syntax` | built | tree-sitter colours and folds, own lexers for T-SQL, Lean, Org and Zig |
| 13. LSP and Lean | `src/lsp` | built | the LSP client (clangd, rust-analyzer, csharp-ls, slang-server, Lean, Bombus in-process) |
| 14. Infoview bridge | `src/infoview` | built | VS Code's Lean infoview in a browser, on Linux and Windows (PR 138) |
| 15. Daily tools | `src/tools` | partial | pickers (files, grep, buffers, registers, projects), file manager, dashboard, terminal (Ctrl+.), :make; no Claude Code integration, no diagnostics list |
| 16. Org | `src/org` | paused | parser checked against Org, colours, conceal, TODO keys, structure editing, link following, LaTeX previews; agenda waits in PR 203; no capture, refile, clocking or export |
| 17. Git (magit) | `src/git` | built | status as one list, stage and unstage lines and hunks, commit, log, diff, branches, fetch, pull, push, stash, gutter signs; the inbox of GitHub and Azure DevOps, a pull request to read and review, a User Story or issue to read and change, a build and its logs |
| 18. SQL formatting and checking | `src/sqlfmt` | built | Bombus built in: format on save and lint findings, T-SQL, PostgreSQL and Db2 for i |
| 19. Snippets and SQL completion | `src/snip` | built | Davy's snippet catalogue with tab stops, context-aware SQL completion, Lean's abbreviations |
| 20. Folds | `src/fold` | built | Neovim's fold.c with foldexpr, z keys |
| 21. Inline images | `src/image` | built | stb_image and nanosvg, Org LaTeX previews |
| 22. SQL client | `src/sql` | partial | SQL Server (named instances), PostgreSQL and Oracle clients, SSMS results grid, F5, :Connect, :Declare, cancel, :Compare across databases, query plans (SPC l, SPC L) on SQL Server and PostgreSQL, a guard on an open transaction, K describes an object, gd opens a definition, SPC m r and :Why count the rows after each step of a query, SPC m p shows what an UPDATE or DELETE would do, SPC m s whether a query still gives the rows its saved text gives; Db2 for i the same without plans |
| 23. Debugger | `src/debug` | partial | first slice: C on Windows with Visual Studio's keys (F5, F9, F10, F11), Call Stack, Locals and Watch, Memory and Disassembly (Zydis built in, pinned in src/debug/zydis.nix); on Linux the engine with DWARF (lines, functions, scopes: breakpoints by line, line steps; the call stack and Step Out from .eh_frame, checked at every instruction; measured on C, C++ and Zig programs; frames in shared libraries not unwound yet); variables and their types from DWARF (C by gcc and clang, Zig by both backends; Zig's slices, optionals and error unions as Zig's own debugger scripts show them); for C# on Linux, homeros-clr on the runtime's ICorDebug: breakpoints, steps (Just My Code), Call Stack, Locals, Watch 1, unhandled exceptions, Shift+F5 |
| 24. Racket | `src/racket` | paused | colours, indent, DrRacket's Run with interactions |
<!-- status:end -->

### Languages

<!-- status:languages -->
| Language | State | On main |
|---|---|---|
| SQL | partial | colours, Bombus formatting and lint, the client (P22), snippets and completion; K object info; no statement motions (F3.9) |
| C and C++ | partial | colours, folds, clangd (gd, K, C-], grr, gri, gra, grn, completion, signature help), clang-format under .clang-format, :make, SPC m a/m/g/b/r/t and :CMake, the debugger on Windows; no SPC m d or m s (F5.2) |
| SystemVerilog | paused | colours, folds, slang-server, verible on :w under a .slang |
| Lean | partial | colours, Lean's server with goals, the infoview (P14), abbreviations as VS Code types them (\alpha to α), local leader keys `\\` `\i` `\r`, pins in the goals window (`\x` `\c` `\p`, shown as VS Code's infoview shows them), Davy's `SPC m c` `SPC m m` `SPC m r` (lake exe cache get, lake build to the quickfix list, the file's main), `\Tab` to the goals window, `\S` a sorry per open goal (lean.nvim's); not yet diff pins, `\v`, `\w`, `\f`, `\l`, `\u` |
| Racket | paused | P24 |
| Zig | partial | colours, folds, zig fmt on every :w, in-process; ZLS with build-on-save; SPC m m/r/t/n (zig build, run, test, the test under the cursor); no debugger yet (F5.8) |
| Odin | partial | colours, folds, ols (gd, K, completion, diagnostics), odinfmt on gq and :Format (on :w under an odinfmt.json), odin's errors in the quickfix list, SPC m m/r/t (odin build, run, test of the buffer's folder); no debugger yet (F5.10) |
| Org | paused | P16 |
| Markdown | partial | colours, folds, rendered view; no list continuation or section keys (F3.8) |
| C# | built | colours, folds, csharp-ls, dotnet format through :Format, dotnet build/run/test on SPC m (F5.9) |
| Rust | built | colours, folds, rust-analyzer |
| Lua | built | colours, folds, lua-language-server with my-nvim's settings (gd, K, completion, diagnostics; Neovim's runtime and vim.pack's plugins known), stylua on every :w, gq and :Format (F5.11) |
| Go | partial | colours, folds, gopls (gd, K, completion, diagnostics; one server for the module and its libraries, which sees files other programs change), goimports on every :w, gq and :Format, SPC m m/r/t/T/n/a (go build, run, test of the package, the module or the subtest or table row under the cursor; a file and its test); tabs, and Go's own indenting as you type; no coverage or debugger yet (F5.12) |
| Nix, GLSL, CMake, Soufflé, JSON | partial | colours (and folds where Neovim has a query); no language servers yet (F5.5) |
<!-- status:end -->

## Package 0 (thin editor, headers, harness)

Package 0 gave every later package the headers it codes against, a reference implementation to replace, and a check that a merge must pass. Its acceptance rule was "the thin editor opens, edits and saves a file; every check runs and fails on a planted bug". The thin editor ran in a terminal. It had the text in one array, undo as a list, code-point Unicode, a terminal grid sent as changed cells inside a synchronized update, and these Vim keys with Davy's settings (expandtab, sw=4, sts=4, autoindent, smarttab): counts, `h j k l 0 ^ $ w b gg G x dd i a I A o O u Ctrl-R :`, Esc, Backspace, Enter and Tab in insert mode, and `:w :w! :q :q! :wq :x`. Saving follows Save.tla's "ok" variant: a temp file in the same directory, fsync, `renameat2(RENAME_EXCHANGE)`, a check of what came out, fsync of the directory; it refuses to overwrite a file changed outside since it was read (`:w!` overrides).

## The check

Tools: `nix build -f tools.nix tools -o tools-env` (design/env.nix's tools plus Wine; C libraries and fonts from the distribution, as CI's apt line), put `tools-env/bin` on PATH, run `why3 config detect` once; clang needs its compiler-rt (on Debian/Ubuntu `libclang-rt-18-dev`).

| Target | What it runs |
|---|---|
| `make compilers` | gcc and clang, C17, `-Wall -Wextra -Werror` |
| `make test` | unit tests under ASan and UBSan, and 1,000 recorded Neovim traces replayed |
| `make fuzz` | libFuzzer on the text and on random key sequences, `FUZZ_SECONDS` each (default 30) |
| `make conform` | `CONFORM_N` random key sequences (default 2,000, seed `SEED`, default 1; nightly CI takes a fresh one) against live `nvim --headless` |
| `make follow` | what the real save, reload and undo code did, step by step, is what `Save.tla`, `SaveInPlace.tla`, `FileReload.tla` and `Undo.lean` allow (`tests/follow/`) |
| `make undo-diff` | the undo tree oracle against Neovim's recorded tree (`design/ref/undo/undo_diff.py`) |
| `make lean` | `design/proofs/*.lean`, failing on any `sorry` |
| `make frama` | Frama-C WP on the UTF-8 kernels; every goal must be proved |
| `make specs` | all TLA+ configs through `design/specs/check.sh`; each must pass or fail as its first line says |
| `make check` | all of the above |
| `make planted` | `tools/planted.sh`: plants one bug per check and requires that check to fail |

CI (`.github/workflows/check.yml`) runs `make check` and `make planted`.

## Evidence for package 0

Tags as CLAUDE.md asks.

- **measured**: 0 of 16,000 fresh random key sequences, with 2-, 3- and 4-byte characters, differ from `nvim --headless` 0.12.6 (10,000 for seed 16, 3,000 for seed 77, 2,000 in `make check`, earlier 44,000 with 2-byte characters only); the 1,014 recorded cases (1,000 from seed 101 plus the 14 that once differed) replay with 0 differences.
- **measured**: the undo oracle reports 0 of 5,000 sequences differing from Neovim's tree.
- **proved**: Frama-C WP, 77 of 77 goals, for `uni_len`, `uni_prev` and `uni_cp`, with contracts in `include/uni.h` that state each result (a body that returns 1, or steps one byte back, fails).
- **proved**: TLC passes or fails every design spec config as expected; Lean checks `Undo.lean`, `Layout.lean` and `Tiling.lean` with no `sorry`.
- **measured**: `tools/planted.sh` catches all 19 plants in `tests/plants/` (one file per module, plus the harness's) (at least one per check), each by the failure its check reports.
- **measured**: `test_uni` checks every 1 to 3 byte input exhaustively and 16.7 M random 4-byte inputs; `test_text` runs 200,000 random edits against an array model.

## Choices made in package 0 (open in the design, picked here)

- **measured**: an operator on an empty buffer (Neovim's `ML_EMPTY`) changes nothing, not even the undo history (`op_delete()` returns first); on an empty line of a non-empty buffer, `x` leaves an empty undo step. The Neovim side of `tools/conform.py` opens each text as a file, as the editor does; it once set the lines through the API, which never leaves a buffer `ML_EMPTY` and made this look like an undo rule (0 of 4,000 fresh sequences differ, seeds 5 and 1794923547).

- **hypothesis**: `inserted_space` follows Neovim's typeahead batching (queued one-byte characters are inserted as one string). The driver passes "more keys queued" the same way the main loop does.
- `uni_width` is 1 for every code point and not proved; package 3 adds East Asian Width and graphemes.
- `text.h` has no ACSL yet: package 1 asks thread 0 for the contract it is judged by.
- **hypothesis**: after `u` or `Ctrl-R`, curswant follows Neovim's cached cursor column, which a step leaves stale when the replaced lines ran to the end of the buffer (measured on the cases in the recorded traces; derived from `u_undoredo()` and `changed_lines()`).
- The crash journal lives in `$XDG_STATE_HOME/homeros/journal/` (Neovim's swap directory), not next to the file as DESIGN.md's "Crash recovery" says: no litter in work trees, and read-only directories work (package 11's choice, copying Neovim; **hypothesis** that it is better, nothing measured).
- A hard-linked file is refused on save (the exchange would split the link); package 11 decides.
- Not yet: undo size cap, undo file, crash journal (packages 2 and 11); escape sequences split across reads (package 6); a loop callback that unwatches another fd during the same pass may skip it (package 10).
