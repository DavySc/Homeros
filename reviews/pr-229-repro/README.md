# Repro files for the review of PR 229

Build a probe from the repository root (release flags, no sanitizer):

    gcc -std=gnu17 -D_GNU_SOURCE -w -O2 -Iinclude -o /tmp/p229 reviews/pr-229-repro/p229.c \
      src/sql/{net,pg,tds,db}.c src/uni/*.c src/str/*.c src/tools/match.c src/date/*.c src/loop/*.c -lssl -lcrypto

(`live229.c` the same way.)

- `p229 ITER COUNT`: COUNT server-first messages of ITER rounds fed to `pg_parse`; time, state, the proof sent.
- `fake_pg.py PORT ITER COUNT` then `live229 PORT`: the same through a socket and `db_open`/`db_io`.
- `inputs/many-capped`: 178 capped messages in 4095 bytes; `build/fuzz/fuzz_sql_pg -timeout=20 inputs/many-capped` times out.
- `inputs/one-huge`: the PR's own input (one message asking 2222222222 rounds).
- `plant.sh NAME OLD NEW`: one bug in `src/sql/pg.c`, `tests/test_sql.c` built alone and run (needs the two test servers and their passwords in the environment).
