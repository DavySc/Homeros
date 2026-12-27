#!/bin/bash
# make check on the PR's head, target by target, resumable
cd /home/claude/Homeros
while ! grep -q "^nix" /tmp/rv/setup.done; do sleep 20; done
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
why3 config detect >/tmp/rv/why3.log 2>&1
O=/tmp/rv/chain.ok
FL=$(ls tests/flow_*.txt | grep -v flow_cs.txt | tr '\n' ' ')
for t in compilers test "flows FLOWS=\"$FL\"" dupes unused trace stack "conform SEED=35301" commands undo-diff "fuzz FUZZ_SECONDS=60" tsan debug-dirs org-conform lean frama cost mcdc specs; do
  n=$(echo "${t%% *}")
  grep -q "^ok $n\$" $O 2>/dev/null && continue
  s=$(date +%s)
  if eval make -s $t >/tmp/rv/chain-$n.log 2>&1; then echo "ok $n" >>$O; else echo "FAIL $n" >>$O; fi
  echo "  ($n took $(( $(date +%s) - s )) s)" >>$O
done
echo CHAIN-END >>$O
