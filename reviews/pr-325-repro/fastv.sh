#!/bin/bash
# fastv.sh PLANTFILE N : as fast.sh, N runs per plant, the failing CHECK lines of each run
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1 PATH=/usr/bin:/bin:$PATH   # the test servers' only
cd /home/claude/pl
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp "$file" /tmp/orig.plant
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  obj=build/san/o/${file%.c}.o; [ -f "$obj.pristine" ] || cp "$obj" "$obj.pristine"
  cmd=$(grep -- "-c -o build/san/o/src/sql/sql.o " /tmp/mk.txt | sed "s#build/san/o/src/sql/sql.o#$obj#; s#src/sql/sql.c#$file#")
  [ -n "$cmd" ] || { echo "NO COMPILE LINE"; exit 1; }
  link=$(grep "^for t in" /tmp/mk.txt | sed 's/^for t in sql_editor; do //; s/ || exit 1;.*//; s/\$t/sql_editor/g')
  eval "$cmd" >/tmp/pl.log 2>&1 && eval "$link" >>/tmp/pl.log 2>&1 || echo "BUILD FAILED"
  echo "== $name"
  for i in $(seq 1 ${2:-1}); do out=$(timeout 300 ./build/san/test_sql_editor 2>&1); echo "  run $i rc=$?: $(echo "$out" | grep -E 'CHECK|ERROR|Sanitizer' | cut -c1-110 | tr '\n' '|')"; done
  cp /tmp/orig.plant "$file"; cp "$obj.pristine" "$obj"
done < "$1"
eval "$link" >/dev/null 2>&1
