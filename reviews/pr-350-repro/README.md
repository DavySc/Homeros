# Repro files of the review of PR 350

Paths in the scripts are the review container's (`/home/claude/w350` the PR's
head, `/home/claude/wmain` main, `/home/claude/rv` these files); change them
to yours.

- `x.mk`, `cc1.sh`: `make -f Makefile -f x.mk rvobjs` compiles the modules
  once at -O2 into `build/rvo`; `make -f Makefile -f x.mk rv-lev rv-bench`
  links `lev.c` and `bench.c` against them.
- `lev.c`: `rv_lev a.c FILE` prints Homeros's bracket levels, one character
  per character of FILE.  `levels.el`: the same from Emacs's
  rainbow-delimiters (`emacs --batch -l levels.el FILE c-mode`).
- `cmp.py`: levels against Emacs's, bracket by bracket.  `pairs.py`: every
  pair of a file as it is, in one colour or not.  `intact.py`: the same
  after one random change (finding 1); `emlev.sh` makes Emacs its subject.
- `half1.c` to `half3.c`: half-typed C; `half2.c` is finding 1's example.
  `deep.c`, `deep1200.c`, `deep.sql`: nesting to the limits (finding 4).
- `pg_tx.sql`, `tsql_misc.sql`, `db2.sql`: SQL blocks (finding 3, note c).
- `bench.c`, `gen.py`, `alt.py`, `alt1.txt`: the timings (finding 5) and
  their output.
- `plants-mine.txt`, `plants.sh`, `plants-pass1.out`: my plants and the PR's 21,
  run in a built copy of the tree.

Second pass (61df98ce):

- `lev2.c`: levels window by window from line starts, as the editor asks;
  `lev3.c`: the raw faces.  `diff.c`: random edits and scrolls, the levels
  against a fresh parse of the same text.
- `costprof.py`: `tools/cost.py`'s run of one step under Callgrind with the
  functions listed (run it from the checkout).  `alt2.txt`: the timings.
- `once.py`: every plant applies exactly once.
- `plants-mine2.txt`: my 19 plants on the new code; `plants2-s1.out` to
  `-s3.out`: those, the PR's 37 and 397 older ones.
- `chain2.sh`, `chain3.sh`, `flows2.sh`: the check in parts (they read the
  servers' passwords from an `env.sh` that is not here).
