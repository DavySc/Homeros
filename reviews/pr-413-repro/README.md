Repro files of the review of PR 413 (reviews/pr-413.md).

- `*.flow`: run as `build/san/flow build/san/homeros FILE` from the repository's root.
  `accept-error.flow` and `real-kinds.flow` need ClickHouse's real runner: a folder
  /tmp/chreal with `tests/clickhouse-test` (branch 26.10 of ClickHouse/ClickHouse) and
  `tests/queries/0_stateless/01_one.sql`, a `clickhouse` program on PATH (copied out of
  the server's image), and a server whose ports 9000 and $CLICKHOUSE_PORT_HTTP are open.
  They write what they found to /tmp/rv/p/.  `gtest-*.flow` need libgtest-dev and cmake.
  Some end in a `see` that fails on purpose, to print the screen.
- `own-plants.txt`, `older-plants.txt`: plant lists in the format of tests/plants/;
  `rp.sh TREE LIST OUT` runs one (paths of the review's machine inside); `*.out` the results.
