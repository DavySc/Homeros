#!/bin/bash
cd /home/claude/Homeros
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
for t in compilers dupes unused trace stack; do
  grep -qx "$t ok" /home/claude/rv353/p3/chain.ok 2>/dev/null && continue
  if make -s $t > /home/claude/rv353/p3/$t.log 2>&1; then echo "$t ok" >> /home/claude/rv353/p3/chain.ok; else echo "$t FAIL" >> /home/claude/rv353/p3/chain.ok; fi
done
echo CHAIN-END >> /home/claude/rv353/p3/chain.ok
