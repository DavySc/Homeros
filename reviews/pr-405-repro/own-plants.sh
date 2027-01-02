#!/bin/bash
# own/run2.sh LIST: each plant applied in /tmp/rv; test_core_drag and flow_browse run
cd /tmp/rv; export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
while IFS='~' read -r name file old new; do
  [ -z "$name" ] && continue
  cp $file /tmp/rv/own/keep
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
  a=$(timeout 900 ./t.sh core_drag 2>&1); sa=$?
  b=$(timeout 900 make -s flows FLOWS=tests/flow_browse.txt 2>&1); sb=$?
  echo "drag test: $([ $sa = 0 ] && echo passes || echo "fails ($(echo "$a" | grep -v '^make\|^FAIL' | tail -1 | cut -c1-70))"); flow_browse: $([ $sb = 0 ] && echo passes || echo "fails ($(echo "$b" | grep -v '^make' | tail -1 | cut -c1-70))")   $name"
  cp /tmp/rv/own/keep $file; touch $file
done < $1
