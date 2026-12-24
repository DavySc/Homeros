#!/bin/bash
# in place: apply one plant, rebuild the sanitizer objects, run test_sql_editor
cd /home/claude/Homeros
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN PLANT  $name"; continue; fi
  make -s build/san/o/src/sql/sql.o build/san/o/src/sql/tds.o >/tmp/probe/p.log 2>&1 || { echo "BUILD FAIL $name"; git checkout -q src; continue; }
  T=${TEST:-sql_editor} bash /tmp/probe/build.sh >/tmp/probe/p.log 2>&1 && echo "NOT CAUGHT    $name" || echo "caught        $name: $(grep -m1 -E 'CHECK\(|ERROR|runtime error' /tmp/probe/p.log | cut -c1-150)"
  git checkout -q src
done < "$1"
make -s build/san/o/src/sql/sql.o build/san/o/src/sql/tds.o
