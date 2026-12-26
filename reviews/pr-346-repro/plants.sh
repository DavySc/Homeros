#!/bin/bash
# plants.sh FILE: each plant in turn in the scratch copy /home/claude/pl; one line per plant
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
cd /home/claude/pl
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp "$file" /tmp/plant.keep
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if eval timeout 1500 make -s $target >/tmp/plant.log 2>&1; then echo "NOT CAUGHT  $name"
  else echo "caught      $name: $(grep -P 'CHECK\(|[1-9][0-9]* differ|FAIL|error:' /tmp/plant.log | head -n 1 | cut -c1-150)"; fi
  cp /tmp/plant.keep "$file"; touch "$file"
done < "$1"
make -s san-objs >/dev/null 2>&1; echo PLANTS-END
