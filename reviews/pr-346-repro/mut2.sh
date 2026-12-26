#!/bin/bash
# a conform driver for each plant that no test caught: drv-m<N>
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
cd /home/claude/pl
grep -E "^mine (8|9|11):" /home/claude/r346/plants2.txt | while IFS='~' read -r name target prep file old new; do
  n=$(echo "$name" | sed 's/mine \([0-9]*\):.*/\1/')
  cp "$file" /tmp/mut.keep
  python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1:]
s = open(p).read(); assert s.count(old) == 1
open(p, 'w').write(s.replace(old, new))
PY
  make -s build/san/conform_drv >/tmp/mut.log 2>&1 && cp build/san/conform_drv /home/claude/r346/drv-m$n && echo built $n
  cp /tmp/mut.keep "$file"; touch "$file"
done
make -s build/san/conform_drv >/dev/null 2>&1; cmp build/san/conform_drv /home/claude/r346/drv-p2 && echo restored
