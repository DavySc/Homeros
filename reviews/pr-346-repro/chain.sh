#!/bin/bash
# the check in parts on 274da21e, resumable: one "ok <target>" line per passed target
cd /home/claude/Homeros
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
F="tests/flow_complete.txt tests/flow_edit.txt tests/flow_git.txt tests/flow_lean.txt tests/flow_lean_restart.txt tests/flow_multicursor.txt tests/flow_odin.txt tests/flow_org.txt tests/flow_project.txt tests/flow_sql.txt tests/flow_sql_compare.txt tests/flow_sql_db2.txt tests/flow_sql_ora.txt tests/flow_zig.txt"
O=/home/claude/r346/chain.ok
for t in compilers dupes unused trace stack cost test "conform SEED=34402" "conform SEED=34601" commands undo-diff mcdc "flows FLOWS=\"$F\"" lean frama "fuzz FUZZ_SECONDS=60" org-conform tsan debug-dirs specs wincc; do
  grep -qx "ok ${t%%\"*}" $O 2>/dev/null && continue
  if eval make -s $t >"/home/claude/r346/chain-$(echo ${t%%\"*} | tr ' =' '--').log" 2>&1; then echo "ok ${t%%\"*}" >>$O; else echo "FAIL ${t%%\"*}" >>$O; fi
done
echo CHAIN-END >>$O
