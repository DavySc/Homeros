# PR 407 review: how to run these again

Servers as CI starts them, their passwords in the environment (env.sh, which the scripts read
as /tmp/rv/env.sh); `make -n test TESTS=sql_editor | grep "^for t in sql_editor;" > /tmp/rv/cmd.txt`
gives the line that builds and runs the test.

- `load.sh N B`: new and old test in turn, N times, beside B busy loops (`load.txt`).
- `rp.sh TREE LIST OUT [CONTAINER]`: each plant of LIST applied in TREE (a copy of the repository
  without .git), the test alone, in CONTAINER's network when a second server set is used.
  `plants.txt`: all 461 on 6fce09f6; `pass2-plants.txt`: 27 on 0d34af95 (`pass2.sh`).
- `mine.txt`: my five planted bugs; `mine-results.txt` against the new test, the old one and
  tests/test_sql.c.  `m2.sh`, `m2.txt`: the tds.c one three times each, with controls.
- `probe.sh`: what the results' status says at the check after Ctrl-C, with and without it.
- `fix.sh`, `fix.txt`: the one more term, tried.
- `chain.sh`: the check's targets run on the first head.

A PostgreSQL reached from inside its own container trusts 127.0.0.1 and asks for no password:
set its pg_hba.conf to scram-sha-256 first, or tests/test_sql.c:707 fails.
