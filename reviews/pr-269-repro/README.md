How to run (from the repo root, objects built by `make san-objs`):

- `stale_change.c` (finding 1): `cp reviews/pr-269-repro/stale_change.c tests/test_zz_r1.c && make -s -f reviews/pr-269-repro/one.mk T=zz_r1`. It prints the fake server's log; the last line is a didChange for f0 after the didOpen that already held the change.
- `real_lean.c` (the cap on real Lean; finding 3): the same way as `test_zz_r2.c`; needs `lake` and `lean` on PATH. It prints the `lean --worker` processes after each file is shown, kills the server and restarts it. The two answers "Cannot process request to closed file" show with a `fprintf` in `tokens()` and where `d->tokid == rid` (not kept here).
- `mine.txt`: my ten plants, in the format of `tests/plants/`. `reviews/pr-269-repro/plant.sh reviews/pr-269-repro/mine.txt` runs each against the test its line names, in place (it restores the file).
