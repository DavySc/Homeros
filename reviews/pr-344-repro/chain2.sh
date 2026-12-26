#!/bin/bash
# second pass: the check in parts on dbfb8169, resumable
cd /home/claude/pr344
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
F="tests/flow_complete.txt tests/flow_edit.txt tests/flow_git.txt tests/flow_lean.txt tests/flow_lean_restart.txt tests/flow_multicursor.txt tests/flow_odin.txt tests/flow_org.txt tests/flow_project.txt tests/flow_sql.txt tests/flow_sql_compare.txt tests/flow_sql_db2.txt tests/flow_sql_ora.txt tests/flow_zig.txt"
for t in compilers test "flows FLOWS=\"$F\"" dupes unused trace stack cost mcdc commands "conform SEED=34402" undo-diff lean frama "fuzz FUZZ_SECONDS=60" wincc; do
  grep -qx "ok ${t%% *}" /home/claude/r344/chain2.ok 2>/dev/null && continue
  if eval make -s $t >/home/claude/r344/chain2-${t%% *}.log 2>&1; then echo "ok ${t%% *}" >>/home/claude/r344/chain2.ok; else echo "FAIL ${t%% *}" >>/home/claude/r344/chain2.ok; fi
done
echo CHAIN-END >>/home/claude/r344/chain2.ok
