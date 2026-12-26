#!/bin/bash
# own-plants.sh: each line of own-plants.txt (name~file~text~replacement) planted in
# this copy of the tree in turn; rebuilds the driver, replays the recorded traces
# and runs 500 aimed cases (fixes.py); the file is put back after each
cd /home/claude/wtown; export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
while IFS='~' read -r name file old new; do
  cp $file /tmp/own.bak
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1:4]; s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if ! make -s san-objs > /tmp/own.log 2>&1 || ! make -n test TESTS= 2>/dev/null | grep "conform_drv tests/conform_drv.c" | bash >> /tmp/own.log 2>&1; then echo "DOES NOT BUILD $name: $(grep error /tmp/own.log | head -1)"; cp /tmp/own.bak $file; continue; fi
  a=$(python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json | tail -1)
  b=$(python3 /home/claude/rv/repro/fixes.py tools/conform.py 500 7101 build/san/conform_drv | tail -1 | sed 's/.*seed 7101: //')
  echo "$name | replay: $a | aimed (clean tree: 14 differ, 6 known): $b"
  cp /tmp/own.bak $file; touch $file
done < /home/claude/rv/repro/own-plants.txt
make -s san-objs > /dev/null 2>&1; echo finished
