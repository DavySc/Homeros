#!/bin/bash
# the whole check in parts on the PR head, resumable: one "ok <target>" line per passed target
export PATH=/usr/bin:/bin:$PATH:/home/claude/Homeros/tools-env/bin
cd /home/claude/chk
for t in compilers test "fuzz FUZZ_SECONDS=60" flows conform commands undo-diff dupes unused stack cost mcdc trace lean frama specs org-conform tsan debug-dirs win; do
  grep -qx "ok $t" /home/claude/rev/chain.out 2>/dev/null && continue
  s=$(date +%s)
  if [ "$t" = flows ]; then
    fl=$(ls tests/flow_*.txt | sed 's/.*flow_//; s/\.txt//' | grep -v -e '^sql' -e '^cs$' | tr '\n' ' ')
    make -s flows FLOWS="$fl" > "/home/claude/rev/chain-$t.log" 2>&1 </dev/null
  else make -s $t > "/home/claude/rev/chain-${t%% *}.log" 2>&1 </dev/null; fi
  if [ $? = 0 ]; then echo "ok $t" >> /home/claude/rev/chain.out; echo "   ($t: $(( $(date +%s) - s )) s)" >> /home/claude/rev/chain.out
  else echo "FAIL $t" >> /home/claude/rev/chain.out; fi
done
echo end >> /home/claude/rev/chain.out
