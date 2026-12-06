Repro files for reviews/pr-219.md.

- probe_head.c: tests/test_sql_editor.c's first 150 lines plus a small main that includes
  /tmp/probe/cases.inc; build it as tests/test_sql_zzprobe.c with the Makefile's test line
  (without -Werror), run `build/san/test_sql_zzprobe d "R1 R2 R3 R4 R7"` with both servers up.
- cases-plants.inc: the cases for the reviewer's plants R1, R2, R3, R4, R7.
- reviewer-plants.txt: 11 planted bugs (planted.sh's line format).
- plants-in-place.sh FILE: applies each plant in the checkout, rebuilds the sanitizer
  objects of src/sql, runs test_sql_editor, reverts.
