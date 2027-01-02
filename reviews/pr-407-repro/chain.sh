#!/bin/bash
. /tmp/rv/env.sh; cd /home/claude/Homeros
for t in compilers dupes unused trace test flows; do
  grep -q "^ok $t$" /tmp/rv/chain.out 2>/dev/null && continue
  s=$(date +%s); if make -s $t > /tmp/rv/chain-$t.log 2>&1; then echo "ok $t" >> /tmp/rv/chain.out; else echo "FAIL $t ($(( $(date +%s) - s ))s)" >> /tmp/rv/chain.out; fi
done
s=$(date +%s); if bash src/sql/check.sh > /tmp/rv/chain-winsql.log 2>&1; then echo "ok winsql" >> /tmp/rv/chain.out; else echo "FAIL winsql" >> /tmp/rv/chain.out; fi
echo END >> /tmp/rv/chain.out
