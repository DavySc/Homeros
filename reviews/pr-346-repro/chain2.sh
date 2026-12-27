#!/bin/bash
# second pass: the check in parts on b9dccc4a, resumable. specs, tsan, debug-dirs, org-conform, lean, wincc: no input changed since chain.sh
cd /home/claude/pr346
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
F="tests/flow_complete.txt tests/flow_edit.txt tests/flow_git.txt tests/flow_lean.txt tests/flow_lean_restart.txt tests/flow_multicursor.txt tests/flow_odin.txt tests/flow_org.txt tests/flow_project.txt tests/flow_sql.txt tests/flow_sql_compare.txt tests/flow_sql_db2.txt tests/flow_sql_ora.txt tests/flow_zig.txt"
O=/home/claude/r346/chain2.ok
for t in compilers dupes unused trace stack cost test "conform SEED=34601" "conform SEED=34602" commands undo-diff mcdc "flows FLOWS=\"$F\"" frama; do
  grep -qx "ok ${t%%\"*}" $O 2>/dev/null && continue
  if eval make -s $t >"/home/claude/r346/chain2-$(echo ${t%%\"*} | tr ' =' '--').log" 2>&1; then echo "ok ${t%%\"*}" >>$O; else echo "FAIL ${t%%\"*}" >>$O; fi
done
# every fuzzer, going on past one that fails (fuzz_sql_ora fails on main)
make -s fuzz-objs >/dev/null 2>&1
for f in $(ls tests/fuzz_*.c | sed 's#tests/fuzz_##;s#\.c##'); do
  grep -q " fuzz_$f\$" $O 2>/dev/null && continue
  if make -s fuzz FUZZERS=$f FUZZ_SECONDS=60 >/home/claude/r346/chain2-fuzz-$f.log 2>&1; then echo "ok fuzz_$f" >>$O; else echo "FAIL fuzz_$f" >>$O; fi
done
echo CHAIN-END >>$O
