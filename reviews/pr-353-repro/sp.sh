#!/bin/bash
# sp.sh PLANTS OUT: each plant on the PR's head (w353) with its own make target, the test servers up
IN=$(realpath $1); OUT=$(realpath -m $2); cd /home/claude/w353; export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1
while IFS='~' read -r name target prep file old new; do
 [ -z "$name" ] && continue; grep -qF -- "$name" $OUT 2>/dev/null && continue; cp -a "$file" /tmp/rv/sp.bak
 python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name" >> $OUT; continue; }
import sys
p,o,n=sys.argv[1],sys.argv[2].replace('¶','\n'),sys.argv[3].replace('¶','\n'); s=open(p).read()
if s.count(o)!=1: sys.exit(1)
open(p,'w').write(s.replace(o,n))
PY
 if (eval timeout 1500 make -s $target) </dev/null >/tmp/rv/sp.log 2>&1; then echo "NOT CAUGHT $name" >> $OUT
 else echo "caught $name: $(grep -a -m1 -E 'CHECK|flow .*:[0-9]|FAIL|error' /tmp/rv/sp.log | cut -c1-170)" >> $OUT; fi
 cp /tmp/rv/sp.bak "$file"; touch "$file"
done < $IN
echo finished >> $OUT
