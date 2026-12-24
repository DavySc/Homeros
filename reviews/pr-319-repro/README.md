# Repro files of the review of PR 319

All of them use made-up names and the PR's own stand-in server
(`tests/forgehost.py`); nothing here talks to a real site.

- `probe.c`: one forge screen on a file of answers in `tests/fuzz_forge/`'s
  format; prints the page, the time of the rounds and of the view, and the
  peak memory. Build it as the Makefile builds `tests/test_forge.c` (take the
  command from `make -n test TESTS=forge` and put `probe.c` in the test's
  place; `-DPROBE_HAS_MARK` from 81d02c45 on). Run it in a scratch folder
  that holds `src/git/forge.h`, `src/git/build.c` and `Makefile`, since an
  error only counts when its file exists.
- `gen.py CASE OUT [N]`: the answers. `mark` (a log that holds the answer
  marker), `tree` (an error's path is a directory in the built commit),
  `tests` (40 failed tests in one Azure DevOps run), `lines` (odd line
  numbers and paths), `big N` (N MB of log), `longline N` (one line of N
  places), `slashes N` (deep paths that are no file), `biglog N` (the log
  screen on N MB). `PROBE_MARK=...` for both programs from 81d02c45 on.
- `host.py`: `tests/forgehost.py` with one thing changed, named by `$R319`
  (`nostage`, `notimeline`, `blip`).
- `flow_rerun.txt`, `flow_blip.txt`: flows for `build/san/flow`; replace
  `@HOST@` by the path of `host.py` and `@HOW@` by `nostage` or
  `notimeline`. They state what the fixed head does; the report says what
  83b7aaf5 did.
- `plants-review.txt`: the reviewer's own planted bugs, in
  `tests/plants/`'s format.
- `plants.sh COPY FILE OUT`: runs a plant file in one copy of the tree that
  keeps its `build/`, with `tools/planted.sh`'s read line and verdict.
