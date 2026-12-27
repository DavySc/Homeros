#!/bin/bash
# own-plants.sh TREE FILE: each plant put in, its tests run, taken out
cd "$1"; . /home/claude/rv/env.sh
while IFS='~' read -r name tests file old new; do
  [ -z "$name" ] && continue
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if timeout 1500 make -s test TESTS="$tests" > /tmp/own.log 2>&1; then echo "NOT CAUGHT  $name"
  else echo "caught  $name: $(grep -m1 -E 'CHECK\(|FAIL|error:' /tmp/own.log | cut -c1-150)"; fi
  git checkout -q -- "$file"
done < "$2"
