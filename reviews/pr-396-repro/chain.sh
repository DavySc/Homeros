#!/bin/bash
# resumable: one "ok T" line per passed target in /home/claude/rv/chain.out
export PATH=/usr/bin:/bin:/root/tools-env/bin:$PATH
cd /home/claude/merged || exit 1
O=/home/claude/rv/chain.out; touch $O
for t in "$@"; do
  grep -qx "ok $t" $O && continue
  s=$(date +%s)
  if make -s $t FUZZ_SECONDS=30 > /home/claude/rv/log.$t 2>&1; then echo "ok $t" >> $O; else echo "FAIL $t" >> $O; fi
  echo "  ($t took $(( $(date +%s)-s )) s)" >> $O
done
echo END >> $O
