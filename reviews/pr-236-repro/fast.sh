#!/bin/bash
# fast.sh FILE [TREE]: each plant of FILE applied in TREE, the objects rebuilt, tests/test_sql_editor.c linked and run alone, the tree restored
. /home/claude/env.sh
cd "${2:-/home/claude/wt2}"
L=$(sed 's#-o build/san/test_\$t#-o build/san/test_sql_editor#; s#tests/test_\$t\.c#tests/test_sql_editor.c#' /tmp/gccline.txt)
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
  if ! (make -s -j4 san-objs && eval "$L") >/tmp/plant.log 2>&1; then echo "COMPILE FAIL  $name: $(grep -m1 'error' /tmp/plant.log | cut -c1-120)";
  elif timeout 600 ./build/san/test_sql_editor >/tmp/plant.log 2>&1 </dev/null; then echo "NOT CAUGHT    $name"; else echo "caught        $name: $(grep -m1 -E 'CHECK\(|ERROR|runtime error|Timeout' /tmp/plant.log | cut -c1-110)"; fi
  git checkout -q src tests
done < "$1"
