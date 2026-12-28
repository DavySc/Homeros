#!/bin/bash
# kp.sh PLANTS OUT: each plant on the PR's head (w353), the recorded traces replayed
IN=$(realpath $1); set -- "$1" "$(realpath -m $2)"; cd /home/claude/Homeros; export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
while IFS='~' read -r name target prep file old new; do
 [ -z "$name" ] && continue; cp -a "$file" /tmp/rv/kp.bak
 python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name" >> $2; continue; }
import sys
p,o,n=sys.argv[1],sys.argv[2].replace('¶','\n'),sys.argv[3].replace('¶','\n'); s=open(p).read()
if s.count(o)!=1: sys.exit(1)
open(p,'w').write(s.replace(o,n))
PY
 if ! make -s build/san/conform_drv >/tmp/rv/kp.log 2>&1; then echo "NOBUILD $name: $(grep -a error /tmp/rv/kp.log | head -1 | cut -c1-160)" >> $2
 elif if [ "$target" = "test TESTS=" ]; then timeout 900 python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json; else eval timeout 1500 make -s $target; fi </dev/null >/tmp/rv/kp.log 2>&1; then echo "NOT CAUGHT $name" >> $2
 else echo "caught $name: $(grep -a -m1 -E 'keys=|CHECK|differ|error' /tmp/rv/kp.log | cut -c1-150)" >> $2; fi
 cp /tmp/rv/kp.bak "$file"; touch "$file"
done < "$IN"
make -s build/san/conform_drv >/dev/null 2>&1; echo finished >> $2
