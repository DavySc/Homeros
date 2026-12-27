Repro files of the review of PR 327 (reviews/pr-327.md).

- `bld.sh NAME SOURCE`: builds SOURCE as `build/san/test_NAME` with the Makefile's own command, which it reads from
  `/tmp/cc.txt` (`make -n test TESTS=XX`, the line that starts `for t in XX`, cut to the gcc command).
- `diag.patch`: main's `tests/test_debug_target.c` (3002ae5f) made to tell a miscount from a fault. The program counts
  `raising` before `raise` and `returned` after it; where the test takes its starting count, a signal on its way that
  was not swallowed is a predicted miscount (`miss`); main's check is printed when it would fail, and the test fails
  only when the count is wrong with `miss` taken off ("REAL").
- `newk.patch`: the PR's test, printing the round at which its checks start.
- The slow handler: `usleep(30000);` before `handled += 1` in the program's `on`.
- `loop.sh BINARY RUNS OUTDIR`: RUNS runs, 3 at a time, beside 6 busy loops.
- `plants.sh`: every plant of `tests/plants/debug.txt` aimed at this test, on main's test and the PR's, in a copy of
  the tree at `/tmp/rv/tree`; `plants.out` is its result.
