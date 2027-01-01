# The proofs down to machine code

DESIGN.md's checks show that models are right and that single functions keep their contracts. The proofs here go further, as seL4's do:
from a statement about what the user keeps, through the C in `src/` as it is, to the x86-64 assembly a verified compiler makes of it.
Lean's kernel checks every step; no `sorry`, and only Lean's own three axioms: `HomerosProof.lean` looks at everything in `HomerosProof/` and fails otherwise.
It also fails when the verified compiler refuses one of the four programs, since the theorems about assembly speak of what it makes.

| Theorem | C | What it says |
|---|---|---|
| `u16_correct` | `src/lsp/u16.c` | a column in UTF-16 units and in bytes: the one the text defines |
| `journal_correct`, `journal_kill` | `src/file/journal.c`, `src/str/str.c` | killed between any two bytes written, the journal or the file still gives a text no older than the last save or good sync |
| `save_asm` | `src/file/file.c`, `src/file/eol.c` | killed, or without power, after any system call of a save: the name or a copy beside it holds a whole text, the new one or one that was there. Not promised: for `:w!` (its answers are true all the same), or once another program has written the name after the save last looked at it. No other program's file is lost, but for a rename over a file the save had not looked at (a file system that cannot exchange two names) |
| `load_asm` | `src/file/load.c` | a file read while others write it: all its bytes, or a failure, or no file |
| `write_moment` | saving, then the journal | the two together; the C, not its machine code |
| `fileOpen_ok`, `fileId_ok`, `watch_ok` | `src/file/file.c` | each keeps its contract; the C, not its machine code |

`Reload.lean` proves a model of the reloading in `core.c`, written by hand: `core.c` itself is not proved.

## What it rests on

- What the system calls, `malloc` and the C library's string functions do (`Outside`, `Fs`, `Ask`), that a synced byte stays, and that a damaged journal record is not read as a good one (a 32-bit sum).
- The text's functions, `state.c` and `file_same`. That a world as assumed can exist is argued, not proved.
- CompCert's front end, from C text to the syntax trees in `c/csyntax/`, its assembly printer, the assembler, the linker and the processor.
- The compiler is a verified one (CompCert's, in Lean). The build uses gcc and clang, so the binary Davy runs is **not** this assembly.

## Running it

`make proofs` (Lean 4.38 through elan, `lean-toolchain`; git and network for the first run). It is not part of `make check`; a nightly job runs it
against main, with the syntax trees made again, and files an issue when a proof no longer holds or the trees are not the ones this C makes.

When C named in `c/sources.sha256` changes, `make proofs` stops there and the nightly turns red. Then, in this directory:

1. `nix-build front.nix -o front && python3 export.py front` makes the trees again.
2. `python3 renumber.py` gives the proofs their new numbers: a struct, a function or a declaration added to a unit moves every number after it. It compares the trees with the last commit's, so run it once, before committing them (or name an older commit). `git checkout HomerosProof` undoes it. It does not do `u16.c`'s three files.
3. `make proofs`: what is red now is a proof the change broke.

Measured: from nothing, everything fetched, 14 minutes on GitHub's runner; after that about a minute and a half to three and a half for all proofs of ours. Seven changed lines in `file.c` took 218 lines of Lean in 12 files.
Two changes of `journal.c` and `str.c` that no theorem speaks of took the script alone, about 440 numbers each; so did a function and a struct put in `eol.c` and `load.c` to try it, 1,806 numbers in 22 files.

## Licences

`setup.sh` and Lake fetch these at fixed commits; only the lines quoted in `nauty.patch` are in this repository:
[nauty-verified](https://github.com/kim-em/nauty-verified) (Apache 2.0; the patch is what is changed),
[lean-hardware-float](https://github.com/kim-em/lean-hardware-float) (Apache 2.0) and
[compcert4lean](https://github.com/fanlong/compcert4lean) (MIT, but its compiler passes are CompCert's, under INRIA's non-commercial licence: research, evaluation and personal use).
`save_asm` and the others about assembly use those passes. Homeros itself is not built with them.
