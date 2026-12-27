#!/bin/bash
# slow.sh PLANTFILE: each plant in the copy /home/claude/pl through make itself (any file)
. /tmp/env.sh
cd /home/claude/pl
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp $file /tmp/plant2.bak
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN        $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if timeout 900 make -s $target > /tmp/plant2.log 2>&1 </dev/null; then echo "NOT CAUGHT    $name"
  elif grep -Eq '\.[ch]:[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|undefined reference|ld returned' /tmp/plant2.log; then echo "BUILD BROKE   $name"
  else echo "caught        $name   ($(grep -m1 -o 'tests/test_[a-z_]*.c:[0-9]*\|AddressSanitizer[^ ]*\|runtime error\|differ' /tmp/plant2.log | head -1))"; fi
  cp /tmp/plant2.bak $file; touch $file
done < "$1"
make -s san-objs > /dev/null 2>&1
