# Repro files of the review of PR 361

Run from the repository's root, on 7202e534, with the three test servers of `src/sql/README.md` and their passwords in the environment.

- `wrong_counts_pg.txt`, `wrong_counts_mssql.txt`: findings 2a, 2b, 2c as flows: `./build/san/flow build/san/homeros reviews/pr-361-repro/wrong_counts_pg.txt`. They pass while the counts are wrong.
- `fl.py KIND QUERY [WHY]`: what `flow()` makes of a text, through `build/san/test_sql flow` (findings 2b's nested WITH, 3, 6).
- `own-plants.txt`: six planted bugs in the plants' format; `rp2.sh TREE LIST OUT` applies each in a built tree, builds and runs its target (finding 4; also how every plant named in the report was run).
- `bench/`: `bench.c` times `flow()`; `flow_fix.patch` is the cheaper version measured in finding 5 (a sketch, not the proposed code).
- `probes/`: the scripts typed into the editor for everything else. Lines `dump` need `dump.patch` on `tests/flow.c` (prints the screen once it is still).
- `later/`: the passes after the first. `g1.txt` (SQL Server), `g2.txt` (PostgreSQL), `g3.txt` (Oracle): the fixed findings in the editor. `rvz.c`: `flow()` on each statement of a text, or on a range cut short (finding B: `printf 'with "%600s' x | build/san/test_rvz x.sql 6`, linked like a test). `own-plants-pass4.txt`: eleven planted bugs in the fixes' code. `rp3.sh`: `rp2.sh` for several trees at once, each with a set of test servers of its own.
