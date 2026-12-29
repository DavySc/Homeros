# Repro files of the review of PR 345

Servers as `src/sql/README.md` says, `SQL_ORA_PASSWORD=Homeros_Test1`.

- `mv.sql` (through `docker exec -i ora sqlplus -s system/...@FREEPDB1`):
  users RV345 (a table, a materialized view, one ON PREBUILT TABLE) and
  RV345B (only SELECT on them), then what ALL_OBJECTS and ALL_MVIEWS show
  each login and what d8a72742's condition leaves. `a.sql`: the condition
  a327df2d took, for both logins.
- `probe-grantee.txt`: a flow that logs in as RV345B, opens schema RV345 in
  the explorer and ends in `see ZZZSCREEN`, which fails and prints the
  screen: `./build/san/flow build/san/homeros probe-grantee.txt`.
- `plants.txt` (the PR's new test plants, the older Oracle ones on
  `test_sql_editor` and `test_sql_explore`, my three m1 to m3, also alone
  in `plants-mine.txt`), run by `../pr-321-repro/plants.py CHECKOUT OUT <
  plants.txt`; `plants.out` is the result on a327df2d.
