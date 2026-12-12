#!/bin/bash
# plants.sh FILE [TREE]: each plant of FILE applied in place in TREE, its test run, the tree restored
. "${ENV:-/home/claude/rv/env.sh}"   # PATH with tools-env/bin, SQL_SA_PASSWORD, SQL_PG_PASSWORD
cd "${2:-.}"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r (%d times)' % (old, s.count(old)))
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN PLANT  $name"; continue; fi
  if timeout 900 make $target >/tmp/plant.log 2>&1 </dev/null; then echo "NOT CAUGHT    $name"; else echo "caught        $name: $(grep -m1 -E 'CHECK\(|ERROR|runtime error|error:|FAIL|Timeout|timeout' /tmp/plant.log | cut -c1-140)"; fi
  git checkout -q src
done < "$1"
