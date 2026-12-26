#!/bin/bash
# resumable: one "ok <target>" line per passed target
cd /home/claude/Homeros
export PATH=/usr/bin:/bin:$PWD/tools-env/bin:$PATH
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1
for t in test flows dupes unused trace stack tsan debug-dirs undo-diff lean frama conform org-conform mcdc specs fuzz win; do
  grep -q "^ok $t$" /tmp/chain.ok 2>/dev/null && continue
  if make -s $t > /tmp/chain-$t.log 2>&1; then echo "ok $t" >> /tmp/chain.ok; else echo "FAIL $t" >> /tmp/chain.ok; fi
done
echo finished >> /tmp/chain.ok
