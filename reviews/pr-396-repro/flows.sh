#!/bin/bash
export PATH=/usr/bin:/bin:/root/tools-env/bin:$PATH
cd /home/claude/merged || exit 1
O=/home/claude/rv/flows.out; touch $O
for f in tests/flow_*.txt; do
  n=$(basename $f .txt); grep -q " $n\$" $O && continue
  if timeout 900 make -s flows FLOWS=$f > /home/claude/rv/f.$n.log 2>&1; then echo "ok $n" >> $O; else echo "FAIL $n" >> $O; fi
done
echo END >> $O
