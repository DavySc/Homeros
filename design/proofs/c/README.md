# The proofs down to machine code

DESIGN.md's checks show that models are right and that single functions keep their contracts. The proofs here go further, as seL4's do:
from a statement about what the user keeps, through the C in `src/` as it is, to the x86-64 assembly a verified compiler makes of it.
Lean's kernel checks every step; no `sorry`, and only Lean's own three axioms: `HomerosProof.lean` looks at everything in `HomerosProof/` and fails otherwise.
It also fails when the verified compiler refuses one of the six programs, since the theorems about assembly speak of what it makes.

| Theorem | C | What it says |
|---|---|---|
| `u16_correct` | `src/lsp/u16.c` | a column in UTF-16 units and in bytes: the one the text defines |
| `journal_correct`, `journal_kill` | `src/file/journal.c`, `src/str/str.c` | killed between any two bytes written, the journal or the file still gives a text no older than the last save or good sync |
| `save_asm` | `src/file/file.c`, `src/file/eol.c`, `file_write_all` in `load.c` | killed, or without power, after any system call of a save: the name or a copy beside it holds a whole text, the new one or one that was there. Not promised: for `:w!` (its answers are true all the same), or once another program has written the name after the save last looked at it. No other program's file is lost, but for a rename over a file the save had not looked at (a file system that cannot exchange two names) |
| `load_asm` | `src/file/load.c` | a file read while others write it: all its bytes, or a failure, or no file |
| `batch_asm`, `went_server` | `src/sql/tds_send.c`, `src/uni/uni.c`, `src/str/str.c` | a batch for SQL Server: a server that reads as [MS-TDS] says finds the text, character for character, in the open transaction, and nothing else. Or the batch is refused and the server has nothing to run; only when the connection fails after the last byte was handed over can nobody know whether it ran. The text as it was at F5, the order of batches and the right server are `sql.c`'s: see below |
| `split_asm`, `cut_right` | `sql_split` in `src/sql/run.c`, with the lexer in `src/syntax/tsql_lex.h` | a script cut at GO: its batches in order, the GO lines between them and nothing else but empty lines are the whole text, each byte once. Each GO that cuts is alone on its line and outside strings and comments; no such line is left in a batch; a GO line that sqlcmd refuses stops the cut and is named. Assumed: the text is under 2 GB, the selection ends inside it (past its end `sql_split` would not return; no caller asks that), and `text_read`, `match_num`, `strchr` and `realloc` do what their contracts in `PWorld`, `PGo`, `PLex` and `PAdd` say |
| `write_moment` | saving, then the journal | the two together; the C, not its machine code |
| `fileOpen_ok`, `fileId_ok`, `watch_ok`, `fileSame_ok` | `src/file/file.c`, `file_same` in `journal.c` | each keeps its contract; the C, not its machine code |

`Reload.lean` proves a model of the reloading in `core.c`, written by hand: `core.c` itself is not proved.

## What SQL Server gets

`../SqlRun.lean` (`make lean`) is a model of one session of `sql.c`, by hand: F5, the prompt for a missing value, edits, answers, cancels, lost connections, `:Connect`. Its theorem `right`: whatever happens in whatever
order, each F5 sends its own batches, of the text as it stood at that key press, in order, the next only once the server has answered, to the server shown at that key press; and after a cancel or a lost connection
nothing more of it, ever. `sql.c` itself is not proved: `make follow` runs it under random keys, edits and answers, and Lean compares each text it sends, byte for byte, with what the model and `split_asm`'s batches send. In front of a batch it accepts any DECLARE lines of values `:Declare` holds; that none is missing is `tests/test_sql_editor.c`'s.

On the query's own connection to SQL Server Homeros adds these, and nothing else:

* `set arithabort on`, once, after the login (`tds.c`); `net_send` also carries the login itself.
* `DECLARE @name type = value; ` in front of a batch that uses a name given by `:Declare`, one for each (a value that leaves a comment or quote open is refused, PR 399). The value is the user's own SQL: `7 return` is taken, the server gets the whole batch and then runs none of it.
* `SET SHOWPLAN_XML ON` before and `SET SHOWPLAN_XML OFF` after a run for its estimated plan; `SET STATISTICS XML ON` and `OFF` around one with its actual plan. After a cancel the `OFF` still goes, after a lost connection it does not.
* Runs of a text Homeros makes, each on its own key and only when no run is on: what K and gd ask the catalog, the row counts and the preview (`src/sql/sql.c`: `help`'s and `scr`'s texts, `flow`, `preview`). They go through
  the same `go` and `send`, but `make follow` does not try them, and that their texts change nothing is not proved.

The names for completion and the explorer's tree are asked over connections of their own (`names.c`, `xquery`). Not in the model: `:Compare`, PostgreSQL, Oracle and Db2 for i.

## What it rests on

- What the system calls, `malloc` and the C library's string functions do (`Outside`, `Fs`, `Ask`), that a synced byte stays, and that a damaged journal record is not read as a good one (a 32-bit sum).
- That TLS and the socket hand over what `net_send` was given, in order, and `Tds.lean`'s account of [MS-TDS], tried on a real SQL Server by `tests/test_sql.c`.
- The text's functions and `state.c`. That `save_asm` may use `fileSame_ok`, the same sentence in another program's numbers, is read, not proved. Nobody is told when `open_as`, `journal_open`, `file_text` or `blocks`, which no theorem speaks of, change. That a world as assumed can exist is argued, not proved.
- CompCert's front end, from C text to the syntax trees in `c/csyntax/`, its assembly printer, the assembler, the linker and the processor.
- The compiler is a verified one (CompCert's, in Lean). The build uses gcc and clang, so the binary Davy runs is **not** this assembly.

## Running it

`make proofs` (Lean 4.38 through elan, `lean-toolchain`; git and network for the first run). It is not part of `make check`; a nightly job does the three steps below
against main and files an issue when a proof no longer holds or a proved function's C changed.

When C named in `c/sources.sha256` changes, `make proofs` here stops and says so, if only for a header's new line. Then, in this directory:

1. `nix-build front.nix -o front && python3 export.py front` makes the trees again.
2. `python3 renumber.py` gives the proofs their new numbers: a struct, a function or a declaration added to a unit moves every number after it. It compares the trees with the last commit's, so run it once, before committing them (or name an older commit). `git checkout HomerosProof` undoes it. A function that got another name: `python3 renumber.py HEAD old=new`, and its name in the proofs by hand. It does not do `u16.c`'s three files.
3. `make proofs`: what is red now is a proof the change broke.

Measured: from nothing, everything fetched, 14 minutes on GitHub's runner; after that about a minute and a half to three and a half for all proofs of ours. Seven changed lines in `file.c` took 218 lines of Lean in 12 files.
Two changes of `journal.c` and `str.c` that no theorem speaks of took the script alone, about 440 numbers each; so did a function and a struct put in `eol.c` and `load.c` to try it, 1,806 numbers in 22 files.

## Licences

`setup.sh` and Lake fetch these at fixed commits; only the lines quoted in `nauty.patch` are in this repository:
[nauty-verified](https://github.com/kim-em/nauty-verified) (Apache 2.0; the patch is what is changed),
[lean-hardware-float](https://github.com/kim-em/lean-hardware-float) (Apache 2.0) and
[compcert4lean](https://github.com/fanlong/compcert4lean) (MIT, but its compiler passes are CompCert's, under INRIA's non-commercial licence: research, evaluation and personal use).
`save_asm` and the others about assembly use those passes. Homeros itself is not built with them.
