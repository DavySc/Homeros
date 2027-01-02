# Features: what the editor must do

Derived on 2026-11-17 from Davy's two working editors, which are the source of truth:

- **my-nvim** (Neovim 0.12): its live keymaps were dumped with the config loaded (`ref/keymaps/my-nvim-keymaps.tsv`, 390 mappings: scope, mode, keys, description). Options come from `init.lua`.
- **kittymax** (Emacs + evil): `kitty-evil.el` and `kitty-vim.el` say they copy my-nvim's keys ("Neovim is the main editor and the source of truth for every key"). Where kittymax has extras on keys Neovim leaves free, they are listed as such.

Davy's rule for this list: derive it from the two configs; nothing he does not use. Each line is in scope unless marked **out** (with the reason) or **later** (a phase after the one named).

Tags: **nvim** = in my-nvim, **emacs** = in kittymax, **both**.

## Status on main

<!-- status:features -->
Made by `python3 tools/trace.py --write` from `design/status.txt`; edit that file, not this table. built: on main and tested; partial: on main, the note says what is missing; planned: nothing on main; paused: Davy paused the work, the note says what is on main; out: Davy's scope decision.

| Requirement | State | Test | On main |
|---|---|---|---|
| [F1.1](#F1.1) Leader / local leader | partial | tests/test_keys_map.c | Space maps with which-key hints, Lean's `\\` `\i` `\r` (lean.nvim) |
| [F1.2](#F1.2) Line numbers | built | tests/test_core_screens.py |  |
| [F1.3](#F1.3) Wrap | partial |  | off by default; no toggle key |
| [F1.4](#F1.4) Indent | built | tools/conform.py |  |
| [F1.5](#F1.5) Search case | built | tests/test_keys_ex.c |  |
| [F1.6](#F1.6) Undo | built | tests/test_core_undo_kept.c | the tree, 1,000 levels, kept across restarts |
| [F1.7](#F1.7) scrolloff | built | tests/test_core_screens.py |  |
| [F1.8](#F1.8) :s preview | planned |  | :s works; no inccommand preview |
| [F1.9](#F1.9) Visual block | built | tools/conform.py |  |
| [F1.10](#F1.10) Splits | built | tests/test_core_drag.c |  |
| [F1.11](#F1.11) Y | built | tools/conform.py |  |
| [F1.12](#F1.12) Ligatures | built | tests/test_font.c |  |
| [F1.13](#F1.13) After a crash | built | tests/flow_crash.txt |  |
| [F1.14](#F1.14) Bracket pairs | built | tests/test_syntax_pairs.c | every language with brackets; a CASE's END keeps the keyword's colour |
| [F1.15](#F1.15) Session | built | tests/test_core_session.c | files, frames, splits and cursors; not Windows' own restart |
| [F1.16](#F1.16) End of buffer | built | tests/test_core_screens.py |  |
| [F2.1](#F2.1) Core Vim | partial | tools/conform.py | see P5's missing commands; no digraphs (C-k), spell or :norm |
| [F2.2](#F2.2) Neovim 0.12 defaults | partial | tests/test_lsp_locs.c | [q ]q, [d ]d, [<Space>, C-w d, gO, gra gri grn grr grt, gd, K, C-]; no [b ]b, [l ]l, [a ]a, [t ]t, grx, gx, gD |
| [F2.3](#F2.3) go is gg | built | tools/conform.py |  |
| [F2.4](#F2.4) % | built | tools/conform.py |  |
| [F2.5](#F2.5) Mouse | partial | tests/test_core_drag.c | click, drag, double, triple and fourth click select in text windows, copied on release; a separator or status line drags; not yet in the terminal, floats, command line or messages |
| [F2.6](#F2.6) Bracketed paste | built | tests/test_keys_paste.c | measured under a pseudo-terminal, not yet in Rex or a Windows console |
| [F2.7](#F2.7) Copying in the terminal | built | tests/flow_rex.txt | not yet tried in Rex or a Windows console |
| [F2.8](#F2.8) Window and tab title | built | tests/flow_rex.txt |  |
| [F3.1](#F3.1) Surround | planned |  |  |
| [F3.2](#F3.2) Align | planned |  |  |
| [F3.3](#F3.3) Comment | planned |  |  |
| [F3.4](#F3.4) mini.ai text objects | planned |  |  |
| [F3.5](#F3.5) Syntax-node selection | planned |  |  |
| [F3.6](#F3.6) Jump anywhere | planned |  |  |
| [F3.7](#F3.7) Multiple cursors | partial | tests/test_keys_mc.c | C-n, SPC M, Q, ]C [C, gQ, C-l and zq{motion} (in a Visual area too) as Neovim 0.13's multicursor; a Normal or Visual edit runs again at every cursor (Visual as typed), and Insert mode at the cursors as it is typed, one undo step; no q= follow mode (so Visual Q places the cursors only), Visual mode at the cursors or registers of their own there |
| [F3.8](#F3.8) Markdown keys | planned |  |  |
| [F3.9](#F3.9) SQL motions and K | partial | tests/test_sql_editor.c | K object info; no statement motions or objects |
| [F4.1](#F4.1) SPC top keys | partial | tests/test_tools_oil.c | SPC , e pv, - and M; no SPC R |
| [F4.2](#F4.2) SPC f find | partial | tests/test_tools_pick.c | ff fg fr, terminal on Ctrl+.; no Emacs extras |
| [F4.3](#F4.3) SPC u toggles | partial |  | uk and up; no uu uz uh |
| [F4.4](#F4.4) SPC x diagnostics | planned |  |  |
| [F4.5](#F4.5) SPC c code | partial |  | ca, cc, cC; no cs cl cf cR co |
| [F4.6](#F4.6) SPC r refactor | partial |  | grn renames; SPC r is the SQL results toggle |
| [F4.7](#F4.7) SPC g git | partial | tests/test_git.c | gg gs gl gL gd gb gB gi; no gh gH |
| [F4.8](#F4.8) SPC h hunks | built | tests/test_git_signs.c |  |
| [F4.9](#F4.9) SPC d debug | partial | tests/test_debug_front.c | Visual Studio's keys instead (F5 F9 F10 F11; Ctrl+Shift+F9 Delete All Breakpoints; Ctrl-C while it runs pauses it (Break All); F9 while it runs is in force at once (during a step, from its end); breakpoints follow their statement; Ctrl+F10 Run To Cursor, Ctrl+Shift+F10 Set Next Statement); :Break if, hits, log for dB (log to an Output buffer), :Break alone lists them (quickfix); K at a stop for de (a DataTip float); :Memory (Memory 1); :Disassembly (Zydis); no SPC d keys |
| [F4.10](#F4.10) SPC a Claude | planned |  |  |
| [F4.11](#F4.11) SPC o org | paused |  | cit and ciT only |
| [F4.12](#F4.12) SPC m local | partial |  | SPC m a/m/g/b/r/t in C and C++, m/r/t/n in Zig, m/r/t in Odin, a/m/r/t/T/n in Go |
| [F4.13](#F4.13) Emacs-only groups | partial |  | SPC pp and SPC i s; no SPC b s n t q H |
| [F4.14](#F4.14) Git UI (magit) | built | tests/test_git.c | P17 |
| [F4.15](#F4.15) Debugger | partial | tests/test_debug_dwarf.c | P23 |
| [F4.16](#F4.16) Claude integration | planned |  |  |
| [F4.17](#F4.17) RSS | out |  |  |
| [F4.18](#F4.18) eshell, M-x, eval | out |  |  |
| [F4.19](#F4.19) GitHub and Azure DevOps | partial | tests/test_forge.c | P17; the inbox (SPC g i), a pull request to read and review, a story or issue to read and change, a build and its logs |
| [F5.1](#F5.1) Lean | partial | tests/test_infoview.c | see the Lean row of the languages |
| [F5.2](#F5.2) C/C++ | partial | tests/test_tools_cmake.c | SPC m a/m/g/b/r/t/T, :CMake, :make, the debugger on Windows (:Debug, F5); no SPC m d or m s |
| [F5.3](#F5.3) SQL | partial | tests/test_sql_editor.c | SSMS's F5 and grid, K object info, F8 object explorer, the rows after each step of a query (SPC m r, :Why), an UPDATE or DELETE before it happens (SPC m p); no statement objects |
| [F5.4](#F5.4) Markdown | partial | tests/test_core_markdown.c | rendered view; no list continuation, sections or code-block editing |
| [F5.6](#F5.6) Racket | paused | tests/test_racket.c | P24 |
| [F5.8](#F5.8) Zig | partial | tests/test_tools_cmake.c | see the Zig row of the languages |
| [F5.9](#F5.9) C# and .NET | partial | tests/test_tools_cmake.c | SPC m m/r/t/b/g/T/n and :CMake build the solution with the dotnet CLI (errors and failed tests in quickfix), SPC m n the test at the cursor, gd into framework code (decompiled); on Linux the debugger (homeros-clr): F5, F9, F10, F11 (Just My Code, properties stepped over), Call Stack, Locals, Watch 1, K at a stop, unhandled exceptions, Shift+F5 |
| [F5.10](#F5.10) Odin | partial | tests/flow_odin.txt | see the Odin row of the languages |
| [F5.11](#F5.11) Lua | built | tests/flow_lua.txt | see the Lua row of the languages |
| [F5.12](#F5.12) Go | partial | tests/test_tools_cmake.c | see the Go row of the languages |
| [F5.13](#F5.13) ClickHouse | built | tests/flow_sql_ch.txt | F5, plans, K, gd, completion, the explorer and cancel on a clickhouse line |
| [F5.5](#F5.5) Other languages | partial | tests/test_syntax.c | see the languages |
| [F6.1](#F6.1) Org | paused | tests/test_org.c | P16 |
| [F7.1](#F7.1) Look and UI | partial | tests/test_keys_map.c | Catppuccin Mocha, which-key hints, terminal, file manager, pickers, rendered markdown, images; no flavour toggle, diagnostics list, inlay hints or zen mode |
| [F7.2](#F7.2) Start screen | built | tests/test_tools_dash.c |  |
| [F8.1](#F8.1) Platforms | built | tests/test_win.c | Hyprland and Windows (tested under Wine and on Davy's laptop) |
<!-- status:end -->

## 1. Settings (both)

| Setting | Value |
|---|---|
| <a id="F1.1"></a>Leader / local leader | Space / backslash |
| <a id="F1.2"></a>Line numbers | absolute + relative |
| <a id="F1.3"></a>Wrap | off by default (toggle) |
| <a id="F1.4"></a>Indent | spaces, shiftwidth 4, softtabstop 4; tabs in Go (F5.12), 2 in Racket |
| <a id="F1.5"></a>Search case | ignorecase + smartcase |
| <a id="F1.6"></a>Undo | kept across restarts (undofile); tree; 1,000 levels (Neovim default, Davy 2026-11-17) |
| <a id="F1.7"></a>scrolloff | 6 |
| <a id="F1.8"></a>:s preview | live, with the affected lines in a split (inccommand=split) |
| <a id="F1.9"></a>Visual block | may go past line ends (virtualedit=block) |
| <a id="F1.10"></a>Splits | open right and below. Sizes stay (Davy, 2026-12-24, the tiling design): splits are even until a size is set by hand, with `C-w >`, `C-w _`, a drag or the like; from then on opening and closing windows in that frame touch only the window next to them (Neovim's `noequalalways`, `E36` when that window has no room), until `C-w =` or a single window is left. When the frame itself changes size every window keeps its share, and gets back what it had with the frame's old size. Tool panes (the object explorer, SQL results, Lean goals, build output, the debugger's windows, Racket's interactions) keep their width or height while other windows open, close, even out or the frame resizes (Neovim's `winfixwidth` and `winfixheight`); a size given one by hand (keys in it, or its own line dragged) is the size it opens with next time, until Homeros is closed; a double click on the line of one at the side gives back the usual size. `C-w m` or a double click on a status line zooms the window over the whole frame; again, or any other change of the windows, puts it back (LazyVim's key, tmux's behaviour). `C-w Space` is window mode: the key panel stays and every key is a `C-w` key, counts too, until Esc, Backspace or `:`; the mouse works as always |
| <a id="F1.11"></a>Y | yanks to end of line (Neovim default) |
| <a id="F1.12"></a>Ligatures | on: `->` drawn as an arrow (Davy 2026-11-17) |
| <a id="F1.13"></a>After a crash | no unsaved text is lost, with or without a name (Davy 2026-12-24): the next start says how many texts a crash left, and `s` on the start screen (`SPC D`) opens them all, also when a file's folder is gone |
| <a id="F1.14"></a>Bracket pairs | both halves of a pair in one colour by nesting level, eight colours, then the first again (Davy 2026-12-26: "I want color matching on matching pairs of brackets"), as kittymax's rainbow-delimiters with catppuccin's colours; not in Org or Markdown text. SQL's `BEGIN`/`END`, `BEGIN TRY`/`END TRY` and `BEGIN CATCH`/`END CATCH` too, counted with the parentheses (Davy 2026-12-26: "a similar thing on begin/end blocks in SQL"; no reference editor has it) |
| <a id="F1.15"></a>Session | Homeros's own window brings back files, frames, splits and cursors (Davy 2026-12-24, 2026-12-26): by itself after a crash or a restart, and with `s` on the start screen after a normal quit; not in `homeros -t`, where Rex does it |
| <a id="F1.16"></a>End of buffer | blank, no `~` below the last line (`fillchars=eob:\ `; Davy 2026-12-24: "make homeros beautiful like removing these tildes") |

## 2. Core Vim (both; checked against `nvim --headless`)

<a id="F2.1"></a>Normal, insert, visual (char, line, block), operator-pending, replace and command-line modes. Counts. Operators `d c y > < = g~ gu gU gq !` plus `gc` (comment), `ys`/`cs`/`ds`/`gs` (surround), `ga`/`gA` (align). Motions: `h j k l w W b B e E ge gE 0 ^ $ g_ f F t T ; , % { } ( ) [[ ]] gg G H M L * # n N / ?` with offsets, `gj gk` in markdown. Text objects `iw aw iW aW is as ip ap` quotes, brackets, tags. Registers (named, numbered, `"+` clipboard, `"_`, `".`, `":`, `"/`), macros (`q @ @@`), `.` repeat, marks (`m ' `` ` ``), jump list (`C-o C-i`), change list (`g; g,`), `C-a C-x` (numbers, and dates in org), `J gJ`, `r R ~`, `C-v` block insert/append, `gv`, `o` in visual, `:s` with Vim regex, `:g`, `:norm`, ranges, `:w :q :e :sp :vs :b`, `C-w` window keys, `C-u C-d C-e C-y zz zt zb`, folds (`za zc zo zR zM`, Tab in org), spell (`]s z=` via the toggle), digraphs (`C-k` in insert stays Vim's), insert keys `C-w C-u C-r C-o C-t C-d`, `C-r` on the command line (a register or the clipboard, Davy 2026-12-21: paste after `:Connect`), `C-s` (signature help), Tab/S-Tab snippet jumps.

<a id="F2.2"></a>Neovim 0.12 defaults that my-nvim keeps: `[b ]b [B ]B` buffers, `[q ]q [Q ]Q [C-q ]C-q` quickfix, `[l ]l` location list, `[a ]a` args, `[t ]t` tags, `[<Space> ]<Space>` blank lines, `[d ]d [D ]D` diagnostics, `C-w d` diagnostic float, `gx` open URL, `gO` outline, `grn gra grr gri grt grx` LSP, `gd gD K`, Insert mode `C-s` signature help, again for the next overload; with suggestions shown it gives the whole signature and documentation of the one picked, again to close it (Davy, 2026-12-29: "more information about the type signature on demand"), visual `* #`, `&`, `Q`, `@` in visual, `C-l` clears highlight.

<a id="F2.3"></a>Davy, 2026-11-17: `go` is exactly `gg` (counts too: `5go` is line 5), in Normal mode, after an operator (`dgo`) and in Visual mode, as `noremap go gg`; Neovim's `go` (byte N) is not kept. `tools/conform.py` sends Neovim `gg` where it types `go`.

<a id="F2.5"></a>The mouse (Davy, 2026-12-01: "I also want to be able to select and copy any text in homeros using the mouse"): Neovim 0.12's defaults (`mouse=nvi`): a left click moves the cursor and enters the window under it, a drag selects in Visual mode (past a window's top or bottom it scrolls), a double click selects a word or a bracketed block, a triple click a line, a fourth a block. Letting go of the button copies the selection to the clipboard and Visual mode stays (Davy, 2026-12-01: "As soon as I let go of the button"), as Vim's autoselect does; with one clipboard (`unnamedplus`) it replaces what `y` copied before, so `p` over a mouse selection puts the selection itself. The wheel scrolls the window under the pointer without entering it, 3 lines a notch and 6 columns sideways with `nowrap` (Neovim's `mousescroll` default, `ver:3,hor:6`), in every mode, in the window and in the terminal (`-t`) on Linux and Windows (Davy, 2026-12-06: the mouse for browsing matters). The line between two windows, a separator or a status line, is dragged (Davy, 2026-12-24: "Design mouse dragging of splitters"; he chose to build the design): the windows on both sides follow by whole cells, the next ones once the nearest is at its minimum, always from the sizes at the press, so going back gives every window back what it had; Esc does too; a double click on a separator makes the windows along it equal. The line held is lavender, and over a line the pointer is the system's resize arrows. The current window alone shows its cursor line. The text windows first (files, SQL results, quickfix, git); then the terminal, hover floats, the command line and messages.

<a id="F2.4"></a>`%` is Neovim's built-in one (brackets, C comments, `#if`), not the matchit plugin Neovim 0.12 loads by default, which also pairs words such as Lua's `function`/`end` and differs on some lines (`%` on `a /* x */ (b)`: matchit byte 7, built-in 12; PR 26 review, measured). `tools/conform.py` starts Neovim without matchit. A choice for Davy to overturn (2026-11-17, package 5).

<a id="F2.6"></a>A paste in the terminal (Davy, 2026-12-24: pasting into Homeros inside Rex "can destroy text"): the terminal's bracketed paste (`CSI ? 2004 h`), as Neovim's `vim.paste()`. The text goes in as it is, in one undo step, no key of it run and no indent added, after the cursor in Normal mode, over a Visual selection, where the cursor is in Insert and Replace mode; `.` and a macro repeat it. On the command line, in a picker's prompt, a Git question and a password only its first line goes in. The terminal pane passes it on to its program. Differs from Neovim: a key typed after a paste never overtakes it, and a paste that lost bytes on the way is refused with a message.

<a id="F2.7"></a>Copying in the terminal (Davy, 2026-12-24: a yank in Rex should reach the system clipboard): `clipboard=unnamedplus` through OSC 52, so every yank and delete that sets the clipboard in a window sets the terminal's too. The terminal's clipboard is not read: `p` puts the editor's last yank or delete, and other programs' text comes in as a paste (F2.6).

<a id="F2.8"></a>The title of the terminal's tab and of each window (Davy, 2026-12-24: the file's name and a mark while it is changed): Neovim's default `titlestring`, then the SPC 5 letter: `main.c + (~/app) - homeros [a]`. Unlike Neovim's, a control character in a name shows as `?`, a buffer without a name has no folder, and on Windows the folder is written out, without `~`. The terminal gets its own title back when the editor ends or stops.

## 3. Editing extras (both; mini.nvim in my-nvim, evil packages in kittymax)

- <a id="F3.1"></a>Surround: `ys{motion}{char}`, `cs{old}{new}`, `ds{char}`, visual `gs`; `*` makes `**bold**` in markdown.
- <a id="F3.2"></a>Align: `ga{motion}{char}` (`gaip=`), `gA` with preview.
- <a id="F3.3"></a>Comment: `gc{motion}`, `gcc`, `gc` text object.
- <a id="F3.4"></a>mini.ai text objects: `ia/aa` argument, `if/af` call, `iq/aq` any quote, `ib/ab` any bracket, `iN(`/`aN(` next pair, `iL(`/`aL(` last pair, `g[ g]` to the edges of an "around" object.
- <a id="F3.5"></a>Syntax-node selection: `S` (select node), visual `an`/`in` grow/shrink, `]n [n ]N [N` next/previous node and sibling.
- <a id="F3.6"></a>Jump anywhere: `s` (labels on screen), `S` (node labels), remote `r` in operator-pending, `R` search; `f F t T` enhanced with labels (flash). kittymax: avy on `s`.
- <a id="F3.7"></a>Multiple cursors: `C-n` cursor on the word and its next match, `SPC M` all matches, `Q` toggle a cursor here, `]C [C` between them, `gQ` restore, `C-l` clear (kittymax lists these; my-nvim has `multicursor.lua`).
- <a id="F3.8"></a>Markdown: `o` and Enter continue lists, `j k` move by screen line, `[[ ]]` sections, `SPC ce` edit a code block in its own buffer.
- <a id="F3.9"></a>SQL: `[[ ]]` statements, `iq/aq` statement object, `K` object info.

## 4. Leader keys (SPC; both unless marked)

| Group | Keys |
|---|---|
| <a id="F4.1"></a>top | `SPC ,` buffers, `SPC e` file explorer, `SPC pv` and `-` file manager (oil), `SPC R` reload config, `SPC X` run line or selection (Lua in nvim, elisp in emacs: **out**, configuration is C), `SPC M` cursors on all matches |
| <a id="F4.2"></a>f find | `ff` files, `fg` grep, `fr` registers, `ft` and `C-/` floating terminal; emacs extras: `fo` recent, `fp` config, `fR` rename file, `fD` delete file, `fy` copy path, `fu` sudo |
| <a id="F4.3"></a>u toggles | `uu` undo tree view, `uz` zen, `uk` kitten on save, `uh` inlay hints; emacs extras: line numbers, wrap, indent guides, theme flavour, spell, hide markup, read only, cursor line, org pretty symbols |
| <a id="F4.4"></a>x diagnostics | `xx` project, `xX` buffer, `xL` location list, `xQ` quickfix |
| <a id="F4.5"></a>c code | `ca` code action, `cs` symbols, `cl` references; emacs: `cf` format, `cc`/`cC` compile, `cR` restart server, `co` organize imports |
| <a id="F4.6"></a>r refactor | `rn` rename |
| <a id="F4.7"></a>g git | `gg` git UI (neogit / magit), `gs` status, `gl`/`gL` log, `gh`/`gH` history, `gd` diff, `gb` branches, `gB` open on GitHub or Azure DevOps, `gi` their inbox (F4.19) |
| <a id="F4.8"></a>h hunks | stage, reset, stage buffer, unstage, preview hunk; signs in the gutter |
| <a id="F4.9"></a>d debug | `db` breakpoint, `dB` conditional, `dc` continue, `ds` over, `di` into, `do` out, `du` UI, `dl` run last, `dq` stop, `de` eval |
| <a id="F4.10"></a>a AI (Claude) | `ac` toggle, `af` focus, `aC` continue session, `ab` add buffer, `aa`/`ad` accept/reject diff; visual `as` send, `ae` explain, `ar` refactor, `at` tips |
| <a id="F4.11"></a>o org | see section 6 |
| <a id="F4.12"></a>m local | per language, section 5 |
| <a id="F4.13"></a>emacs only | `SPC p` projects, `SPC b` buffers, `SPC s` search (in buffer, all buffers, symbols, outline, marks, kill ring), `SPC n` notes (find, search, link, journal, todo), `SPC t` tools (terminal, terminal here, database connect, markdown preview, file manager), `SPC i` insert (from kill ring, snippet, unicode, emoji, file name), `SPC q` quit/restart, `SPC H` help |

Scope decisions:
- <a id="F4.14"></a>Git UI: **in**, as an integrated magit (Davy, 2026-11-17: "Yes, I want integrated magit"), phase 4, package 17. magit with kittymax's evil-collection keys is the reference: status buffer with sections (its changes as one list, every changed line once with its staged mark, Davy 2026-12-11), stage/unstage/discard of lines, hunks and files, commit (message in an editor buffer), log and file log, diff, branches, fetch, pull, push, stash, plus `SPC gB` open on GitHub and gutter signs. Quick keys wait for the last command: stage, move down, stage again stages both; a change made outside still stops the action (Davy, 2026-12-23). Measurements and the timing model: `git/measured-2026-11-17.md`, `specs/Git.tla`.
- <a id="F4.15"></a>Debugger (DAP, `SPC d`): **in**, phase 4, not yet in the design's package list; add it to package 15 (daily tools). Languages: C/C++ (my-nvim's `SPC md`).
- <a id="F4.16"></a>Claude integration (`SPC a`): **in**, phase 4; my-nvim uses claudecode.nvim (the editor exposes buffers, selections and diffs to Claude Code). Add to package 15.
- <a id="F4.17"></a>RSS (`SPC t r`): **out** (Davy, 2026-11-17).
- <a id="F4.18"></a>eshell, M-x, eval: **out** (Emacs-specific).
- <a id="F4.19"></a>GitHub and Azure DevOps without a browser: **in** (Davy, 2026-12-24: "so I can open sites like github, azure devops and the like without opening chrome, saving ram"; "Review PRs, work items and check builds is what I do"; "I also interact with User Stories a lot on azure devops"), package 17. Buffers over the two sites' APIs, the site being the one `origin` names, the login Git's own. `SPC g i` the inbox: what needs you, what you work on, what waits for others, what is next and the builds of the main branch and yours, the item under the cursor in a second window; Enter opens an item, `g r` reads again, `q` closes, `SPC g B` opens the item in the browser. A pull request shows what still blocks its merge, its text, its comments and Git's own diff with each comment under its line; `s` marks a file read (`.git/homeros-read`) until a push changes it, Enter goes to the line in your own file. `c` writes a comment on the line or an answer to the comment under the cursor, a draft in `.git` until `R` sends the review (approve, ask for changes, comments only; Azure DevOps also approve with suggestions and wait for the author); `x` drops a draft or resolves a comment, or opens it again; `b` checks the branch out. A build (GitHub Actions, Azure Pipelines) opens on its cause: the commits since the last one that passed, each failed test or error with its line of code, the steps and when each ran; `Enter` opens the code (`]q` the next), a commit's changes or a step's log, `d` shows all that changed, `r` runs the failed jobs again (asks first); one that runs is read again every 10 s while a window shows it.

## 5. Per language (local leader `\` and `SPC m`)

- <a id="F5.1"></a>**Lean (nvim, lean.nvim; emacs equivalents)**: `K` hover, `\r` restart file, `\\` how to type the symbol under the cursor, `\s` accept first suggestion, `\Tab` jump to infoview, `\v` view options, `\w`/`\W` widgets on/off, pins (`\x` add, `\c` clear, `\p` pause), diff pins (`\dx \dc \dd \dt`), `\i` toggle infoview, `\S` a sorry per open goal, `\f` files in core and dependencies, `\/` grep them, `\l` Loogle, `\u` symbol picker; `SPC mc` Mathlib cache get, `SPC mm` lake build to quickfix, `SPC mr` run main. Abbreviations `\alpha` to α as in VS Code.
- <a id="F5.2"></a>**C/C++ (nvim)**: `SPC mm` build, `mr` run, `md` debug, `mg` configure, `mt` target, `mb` build type, `ma` alternate source/header, `ms` symbol info (clangd). The build directory is `build`, or the one the project's `.clangd` names (`CompilationDatabase`), so clangd and CMake use one. `F5` builds, then debugs; `SPC mT` and `:CMake test` build, then run CTest; `SPC xx` every open file's diagnostics into the quickfix list (none: no list, as `cwindow`); `grc`/`grC` incoming/outgoing calls (of several items the server names, the first: Neovim asks with `vim.ui.select`, clangd names one; hypothesis); `SPC ss` live workspace symbols (snacks).
- <a id="F5.3"></a>**SQL (both, dbbliss)**: SSMS keys (design doc, Sources of truth), statement motions and objects above, `K` object info, result grid. `SPC mr`: the rows left after each JOIN, each condition of WHERE, GROUP BY and HAVING, beside their lines, again to take them away; `SPC mw` (`:Why o.id = 3`): the same for one row, to see where it is lost (Davy, 2026-12-27, his pick of six drawn features). Completion offers window functions by what they compute (Davy, 2026-12-27, of a video: "I want to include this pattern for window functions"): where an item of a select list starts, `runn` offers "running total of amount", its note "adds up by sold_on in each region", and writes `sum(amount) over (partition by region order by sold_on rows ...) as running_amount` with the new name selected; so too moving average, previous, next, change in, total, share, rank and row number, each in its server's SQL. The groups and the order are the query's own ORDER BY; with none the order is the first blank to fill. A snippet's blanks (Davy, 2026-12-27: "something like the full boilerplate plus a logical sequence of filling in the blanks", "Snippets and Autocomplete by the way"; the design Davy chose to build the same day): the popup opens at each blank with the tables, columns, variables or procedures that fit its place, or the place of a copy of it; `C-n` and `Enter` take a name and go to the next blank, `C-y` takes it and stays; Backspace empties a blank and stays in it, where Neovim ends the snippet. A repeat, `${2*,\n    :${2:key}}` in the catalogue (after the `*` what stands between two, after the `:` the text), is written once for each name given to it, in every place that repeats it: `,` ends a name and asks for one more, `*` gives each column of the table that the snippet does not have yet and the server does not fill itself (an identity, a computed column), and a blank left empty takes its lines with it. A snippet taken in a blank goes on inside it: its own blanks, its end, then the outer one's next.
- <a id="F5.4"></a>**Markdown (both)**: list continuation, sections, outline, code-block editing, rendered view toggle (`um` hide markup).
- <a id="F5.6"></a>**Racket (Davy, 2026-12-01: "a drracket inspired racket workflow", for Advent of Code first, then language projects, games and tools)**: tree-sitter-racket colours and folds, and Neovim's Racket file type: 'lisp' indenting (Enter, `o`, `O`, `cc`, `=`), its 'iskeyword', `;` comments continued on Enter and joined by `J`. Its 'shiftwidth' and 'softtabstop' are 2, as Neovim's ftplugin sets (Davy, 2026-12-02: "make 2 the default for racket"). DrRacket's Run (src/racket/, one racket kept running for the editor): F5 in a Racket file writes it and runs it, its `main` and `test` submodules too, in its folder, the last program shut down first; output and values in the interactions below (SPC r shows or hides them), `> ` prompts in the module's namespace, Enter in Insert mode sends whole expressions (a running program's `read-line` gets the line), Ctrl-C breaks while something runs; an error prints its message, its location and errortrace's frames (Enter on one opens it) and is drawn in the file until it changes. The interactions are an ordinary buffer: output arrives as undo steps (`u` takes it back, as Neovim's `nvim_buf_set_text()`), and they never count as unsaved (Neovim's 'buftype' nofile), so `:q` asks nothing for them. Not yet: `gq` (Neovim runs `raco fmt`), images in the interactions, check-syntax, macro stepper (research/racket-workflow.md).
- <a id="F5.8"></a>**Zig (Davy, 2026-11-23: "I want the zig experience in homeros to be better than any language writing experience in any editor"; 2026-12-17: Homeros as "the best possible zig, sql + c/c++ suite possible")**: colours and folds from Zig's own parser (std.zig) of the release `zig version` names, `zig fmt` on every `:w`, in-process (DESIGN.md, New approaches); ZLS as Neovim's nvim-lspconfig starts it (root at the nearest zls.json, build.zig or .git), given that root as its workspace folder, so its build-on-save puts the compiler's errors on the lines after a `:w` (a `check` step in build.zig) beside its own as you type; the language server keys every language has (gd, K, grr, gri, grn, gra, completion, signature help, C-w d, ]d). `SPC mm` zig build, `mr` zig build then zig build run below, `mt` zig build test, `mn` the test under the cursor (zig test FILE with --test-filter: a substring, so tests whose names hold its name run too; a name with an escape zig reads as another byte, `\t` or `\x41`, is refused; a file that imports the project's modules or a file above its folder cannot be tested so), as Neovim's compiler/zig_build.vim and zig_test.vim; a file outside a project alone, as Doom's zig-mode (zig build-exe, zig run, zig test). To come: the debugger.
- <a id="F5.9"></a>**C# and .NET (Visual Studio; Davy, 2026-12-12: "Add c#/.net to the list, visual studio is again the benchmark"; .NET 8 or newer only)**: the solution is the nearest `.slnx` or `.sln` above the file, else the nearest `.csproj`. `SPC mm` builds it (Ctrl+Shift+B), `mr` builds, then runs the startup project with its launchSettings.json profile (Ctrl+F5), `mt` picks the startup project (the solution's programs, web and worker services included, not its libraries or tests; a folder with a CMakeLists.txt beside the solution keeps each its own), `mb` the configuration (Debug, Release), `mg` restores, `mT` and `:CMake test [args]` build and run the tests (Test Explorer's Run All), `mn` the test method or class at the cursor (Run Tests, Ctrl+R T), `:CMake clean`. gd on a framework symbol opens its decompiled source (Go To Definition into metadata, csharp-ls's csharp/metadata). Errors and failed tests' stack frames go to the quickfix list. On Linux, the debugger, homeros-clr, an engine program of its own on the runtime's ICorDebug: F5 builds the startup project and debugs it, with F9, F10, F11 (Just My Code), Shift+F11, Shift+F5, Call Stack, Locals, Watch 1, K at a stop, and a stop at an unhandled exception. Its limits: only the startup project's own assembly has breakpoints and steps, so a library project's code is stepped over as the framework's is; the program gets no input (Console.ReadLine gives null); no statics, nor properties that need code run (func-eval); doubles, chars, enums, decimals and nullables are not written as Visual Studio writes them; no Run To Cursor, Set Next Statement, conditions, Memory or Disassembly; not on Windows yet. Not copied: Solution Explorer, NuGet's window, designers, Hot Reload, CodeLens.
- <a id="F5.10"></a>**Odin (Davy, 2026-12-20: "Get homeros ready for me to try Odin with it")**: colours and folds from tree-sitter-odin with nvim-treesitter's queries; ols as Neovim's nvim-lspconfig starts it (root at the nearest ols.json or .git, else the file's folder), for the language server keys every language has (gd, K, grr, gri, grn, gra, completion, signature help, C-w d, ]d); odinfmt (conform.nvim's `odinfmt -stdin`, run in the file's folder so it finds its odinfmt.json) on `gq` and `:Format`, and on `:w` under an odinfmt.json, as clang-format under a .clang-format; odin's `file(line:col)` errors in the quickfix list. `SPC mm` odin build, `mr` odin build then the program below, `mt` odin test, each of the buffer's folder (an Odin package is a folder), the binary kept out of it. To come: the debugger.
- <a id="F5.11"></a>**Lua (Davy, 2026-12-24: "Add support for lua"; my-nvim's `lua/lang/lua.lua`)**: colours and folds from Neovim's own tree-sitter-lua and queries; LuaLS, its root at the nearest `.luarc.json`, `stylua.toml`, `.git` or the like (nvim-lspconfig's marks, but there a `.luarc.json` beats a nearer `stylua.toml`; a file with none above it gets no workspace, as in Neovim, so LuaLS does not read the whole folder, and checks the file from its first change on), for the language server keys every language has (gd, K, grr, gri, grn, gra, completion, signature help, C-w d, ]d), with my-nvim's settings: LuaJIT, `vim` and `Snacks` known, and as libraries the runtime of the nvim on PATH and the plugins vim.pack installed, loaded or not; a `.luarc.json` in the project overrides them. StyLua as conform.nvim runs it, on every `:w`, `gq` (the operator's lines) and `:Format`, with the `stylua.toml` and `.styluaignore` it finds. No extra keys.
- <a id="F5.12"></a>**Go (Davy, 2026-12-25: "Add support for Go", "I want go support to be elite so check out any existing ides we can take ideas from")**: colours and folds from tree-sitter-go with nvim-treesitter's queries; gopls as Neovim's nvim-lspconfig starts it (root at the nearest go.work, go.mod or .git), for the language server keys every language has (gd, K, grr, gri, grn, gra with its fill struct, missing methods, extract and modernize actions, completion with parameter names, signature help, C-w d, ]d). gd into Go's own library or a dependency stays with that gopls. It watches the files itself, so a git checkout, a go get or generated code needs no restart. goimports on every `:w`, `gq` and `:Format`, the whole file each time: gofmt's layout, missing imports added, unused ones dropped, as GoLand and VS Code do on save. `SPC mm` go build of the whole module, so what a change breaks elsewhere is in the quickfix list; `mr` go build then the program below, from a library or a test the program run last (GoLand's run configuration); `mt` the package's tests, `mT` the module's; `mn` the test, benchmark or example under the cursor: inside a `t.Run("name", ...)` that subtest alone, in a table the row the cursor is in (GoLand, Zed), a computed name's block whole; `ma` a file and its `_test.go`. A file outside a module is built and run alone, and tested with its pair (`x.go`, `x_test.go`). Tab types a tab, and the indent is tabs, as gofmt writes them; Enter, `o`, `O`, `cc`, `=` and typing `}`, `)`, `case x:`, `default:` or `else` indent as Neovim's indent/go.vim, so `:w` moves nothing under the cursor; `]]` and `[[` go to the next and previous `func` or `type`, `][` and `[]` to its `}`; `J` drops the `//` of a comment line it joins. To come: coverage beside the lines, inlay hints, the debugger.
- <a id="F5.13"></a>**ClickHouse (Davy, 2026-12-27: "Four fixes, then the three features", for his work on its core engine)**: a `clickhouse` line in the connections file is a server's HTTP interface, and F5, the grid, errors and their place, SPC l and SPC L (the server's own EXPLAIN text), K on a table or a function, gd, completion, the object explorer and its scripts, and Ctrl-C work on it as on the other servers; `:w` leaves its SQL as it is.
- <a id="F5.5"></a>Other languages with LSP and tree-sitter in my-nvim: Rust (with crates info), Nix, GLSL, Verilog, CMake, Soufflé. LSP + tree-sitter only; no extra keys.

## 6. Org (both; nvim-orgmode keys, kittymax equivalents)

<a id="F6.1"></a>`SPC oa` agenda, `SPC oc` capture (inbox, notes, journal datetree), `SPC or` refile, `SPC o$` archive subtree, `SPC oA` archive tag, `SPC ot` tags, `SPC oe` export, `SPC oo` open link, `SPC oli`/`ols` insert/store link, `SPC o'` edit block in its own buffer, `SPC obt` tangle, `SPC ois` schedule, `SPC oid` deadline, `SPC oi.`/`oi!` active/inactive timestamp, `SPC od!` toggle timestamp type, `SPC oit`/`oiT`/`oih` insert TODO/heading, `SPC o*` toggle heading, `SPC o,` priority, `SPC ona` add note, `SPC oJ`/`oK` move subtree, clock `SPC oxi` in, `oxo` out, `oxq` cancel, `oxj` goto, `oxe` effort; `cit`/`ciT` next/previous TODO state, `cir`/`ciR` priority, `cid` change date; `<< >> <s >s` promote/demote heading/subtree; `[[ ]] { } g{` heading navigation; Tab / S-Tab folding; `C-Space` checkbox; `C-a C-x S-Up S-Down` on timestamps; `SPC Enter` meta-return; `g?` help. TODO keywords TODO NEXT WAIT | DONE CANCELLED with logging into a drawer. Habits, clocking (persisted), clock table, babel (C, C#, SQL via dbbliss, shell, Python, elisp, dot) with `:session` support kept available (Davy: "haven't really used much :session but I might want to"), export HTML/PDF/docx/GFM, LaTeX previews, toc-org, org-download, org-roam (links and backlinks; graph view nice to have, **later**), org-modern / org-appear / org-bullets look, `SPC up` pretty symbols.

## 7. Look and UI (both)

<a id="F7.1"></a>Catppuccin theme (flavour toggle), which-key style hints after a prefix, floating terminal, file manager (oil-style buffer editing of a directory), fuzzy pickers (files, grep, buffers, registers, symbols), Trouble-style diagnostics list, inlay hints, zen mode, rendered markdown, images and LaTeX inline (window mode).

<a id="F7.2"></a>Start screen (nvim; Davy, 2026-11-18: started without a file, it shows a start screen): my-nvim's snacks dashboard, with the kittymax cat (`config/core/splash.lua`), the keys s last session (when there is one), f find file, n new file, g find text, r recent files, q quit (c config is **out**: configuration is C), and the "loaded in" footer; recent files are Neovim's v:oldfiles (ShaDa), kept across sessions.

## 8. Platforms (Davy, 2026-11-17)

<a id="F8.1"></a>Linux: Hyprland only (no client-side decorations needed). Windows: his work laptop, with the same fonts as Linux installed.
