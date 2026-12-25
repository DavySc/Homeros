#!/bin/bash
# resumable: one "ok <target>" line per passed target
cd /home/claude/pr337
export PATH=/usr/bin:/bin:$PWD/tools-env/bin:$PATH
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
L=/home/claude/rv/${CHAINLOG:-chain.log}
for t in "$@"; do
  grep -qx "ok $t" $L 2>/dev/null && continue
  s=$(date +%s)
  if make -s $t > /home/claude/rv/p2-$t.out 2>&1; then echo "ok $t" >> $L; else echo "FAIL $t" >> $L; fi
  echo "  $t $(( $(date +%s)-s )) s" >> $L
done
