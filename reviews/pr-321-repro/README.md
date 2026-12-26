# Repro files of the review of PR 321

Servers as `src/sql/README.md` says, passwords exported from `/tmp/pw.env`.
Objects: `../commit-22fa58c5-repro/setup.sql`, its `capture.sql`, then
`setup.sql` here, each through `sqlplus` as system.

- `capture.out`, `edge.out`, `names.out`, `user-other.out`: the explorer's
  keys through `../commit-22fa58c5-repro/run.sh` (the cases are named in
  each `=== object key pick` line).
- `probe-*.txt`: flows for K (k) and gd (g) in a query buffer. Each ends in
  `see ZZZSCREEN`, which fails and prints the screen:
  `./build/san/flow build/san/homeros reviews/pr-321-repro/probe-g3.txt`
  (a copy of `tests/flow.c` with `WAIT_MS` 40000 saves waiting).
- `dates.py DRIVER SEED N`: N timestamps with an offset near the ends of
  months as the client shows them and as `TO_CHAR` writes them; DRIVER is
  `build/san/test_sql`.
- `plants.txt`, `plants.py CHECKOUT OUT < plants.txt`, `plants.out` (second pass: `plants2.txt`, `plants2.out`): my
  plants, then the PR's 18 (the `+sql` lines of its diff of
  `tests/plants/sql.txt`); `t.sh CHECKOUT NAME` runs one unit test as
  `make test` does.
- The cold wait: `alter system flush shared_pool;` as system, then
  `./t.sh CHECKOUT sql_explore`, or
  `select dbms_metadata.get_ddl('MATERIALIZED_VIEW', 'MV1', 'RVX') from dual;`
  with a clock.
