#!/bin/bash
# third pass: the two Render plants of tests/plants/flows.txt, then a control
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
cd /home/claude/sp || exit 1
grep -h "^specs: Render" tests/plants/flows.txt | while IFS='~' read -r name target prep file old new; do
  git checkout -q -- design
  [ -n "$prep" ] && bash -c "$prep"
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if make -s $target > /tmp/sp.log 2>&1; then echo "NOT CAUGHT	$name"; else echo "caught	$name"; fi
done
git checkout -q -- design
find design/specs -name '*.cfg' ! -name 'Render*.cfg' -delete
if make -s specs > /tmp/sp.log 2>&1; then echo "control (all Render configs, unplanted): pass"; else echo "control: FAIL"; fi
git checkout -q -- design
