#!/bin/bash
# pl.sh PLANTFILE: each plant applied in the checkout itself, its make target run, the file put back (review of PR 336)
. /home/claude/rv/env.sh
cd /home/claude/Homeros
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp "$file" /tmp/orig.plant
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply (%d): %r' % (s.count(old), old))
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN  $name"; continue; fi
  if eval timeout 900 make -s $target >/tmp/pl.log 2>&1; then echo "NOT CAUGHT  $name"
  else echo "caught  $name: $(grep -m1 -E 'CHECK\(|ERROR|WRONG|FAIL|error' /tmp/pl.log | cut -c1-160)"; fi
  cp /tmp/orig.plant "$file"
done < "$1"
