#!/bin/bash
# make check on PR 353's second head f03dde15, target by target, resumable
cd /home/claude/Homeros
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
O=/tmp/rv/chain.ok
FL=$(ls tests/flow_*.txt | grep -v flow_cs.txt | tr '\n' ' ')
for t in compilers dupes unused trace stack test "flows FLOWS=\"$FL\"" "conform SEED=35302" commands undo-diff "fuzz FUZZERS=\"undo undo_read uni\" FUZZ_SECONDS=60" mcdc cost tsan debug-dirs org-conform lean frama specs; do
  n=$(echo "${t%% *}")
  grep -q "^ok $n\$" $O 2>/dev/null && continue
  s=$(date +%s)
  if eval make -s $t >/tmp/rv/chain-$n.log 2>&1; then echo "ok $n" >>$O; else echo "FAIL $n" >>$O; fi
  echo "  ($n took $(( $(date +%s) - s )) s)" >>$O
done
echo CHAIN-END >>$O
