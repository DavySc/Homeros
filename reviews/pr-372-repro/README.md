Review of PR 372, repro files.

- `test_rprobe.c`: 16 cases of a change the loop has not read before a move. Copy it to `tests/`, then
  `make -s san-objs && t=rprobe && eval "$(make -n test TESTS=rprobe | grep -o 'gcc .*test_$t.c[^|]*' | head -1)" && ./build/san/test_rprobe`.
  On the head 4 lines say "THEIR TEXT LOST", on main c560a082 all 16.
- `my-plants.txt`: the review's own nine plants, in the format of `tests/plants/`.
- `plants-run.txt`: one line per plant run (the repository's 56 for `file_core` and `core_rename`, nine older ones near the changed lines, my nine).
- `rp.sh TREE LIST OUT`: applies each plant in a kept tree and runs the test's own line; `rpfull.sh` runs the plant's whole make target (for the plants that watch.py catches).
