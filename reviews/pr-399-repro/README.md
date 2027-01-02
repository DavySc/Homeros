# PR 399 review: how to run these again

Servers as CI starts them (SQL Server 2022, PostgreSQL 17, Oracle 23), their passwords in the
environment.  All from the repository's root, after `make -s san-objs`.

- `probe.c`: the start of tests/test_sql_editor.c, then every value of `values.h` given to
  `:Declare @a`, and F5 on `select @a as first` / `select 2 as second`.  `build_pr.sh` links it with
  the tree's objects, `build_off.sh` with a sql.o whose new check is switched off
  (`if (0 && (open || ...))`), which says what SQL Server does with a value the check refuses.
  The hand-made values and their answers: `hand-checked.txt`, `hand-unchecked.txt`.
- `gen.py SEED N` (random tokens) and `gen2.py SEED N` (comments, strings and names with awkward
  contents, a third cut short) write a `values.h`; `cmp.py checked unchecked` prints BYPASS for a
  value taken whose run lost a line without an error or left a quote or comment open at the
  server, and WRONGLY REFUSED for a refused value that runs whole unchecked.
- `wait.c`: what a waiting F5 does after a refusal, through the keys and by a direct call, and
  the file's own DECLARE with a comment as the prompt's default; its output `wait.txt`.
- `mine.txt`: my planted bugs, in the plants' format; `rp.sh TREE LIST OUT [CONTAINER]` runs a list
  (a lane per server set), `control.sh` the unplanted test.
- `chain.sh`: the check's targets one by one.
