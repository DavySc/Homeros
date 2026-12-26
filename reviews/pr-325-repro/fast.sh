#!/bin/bash
# fast.sh PLANTFILE : each line a plant aimed at test_sql_editor; runs in /home/claude/pl (a copy of the PR tree with its build)
export SQL_SA_PASSWORD=Homeros_Test1 SQL_PG_PASSWORD=Homeros_Test1 SQL_ORA_PASSWORD=Homeros_Test1 PATH=/usr/bin:/bin:$PATH
cd /home/claude/pl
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
  case $file in *.h) echo "SKIP (header)  $name"; cp /tmp/orig.plant "$file"; continue;; esac
  obj=build/san/o/${file%.c}.o; [ -f "$obj.pristine" ] || cp "$obj" "$obj.pristine"
  cmd=$(grep -- "-c -o build/san/o/src/sql/sql.o " /tmp/mk.txt | sed "s#build/san/o/src/sql/sql.o#$obj#; s#src/sql/sql.c#$file#")
  [ -n "$cmd" ] || { echo "NO COMPILE LINE"; exit 1; }
  link=$(grep "^for t in" /tmp/mk.txt | sed 's/^for t in sql_editor; do //; s/ || exit 1;.*//; s/\$t/sql_editor/g')
  if ! eval "$cmd" >/tmp/pl.log 2>&1 || ! eval "$link" >>/tmp/pl.log 2>&1; then echo "BUILD FAILED  $name: $(grep -m1 error /tmp/pl.log)";
  else out=$(timeout 300 ./build/san/test_sql_editor 2>&1); rc=$?
    if [ $rc = 0 ]; then echo "NOT CAUGHT  $name"; else echo "caught ($rc)  $name: $(echo "$out" | grep -m1 -E 'CHECK|ERROR|line' | cut -c1-150)"; fi
  fi
  cp /tmp/orig.plant "$file"; [ -f "$obj.pristine" ] && cp "$obj.pristine" "$obj"
done < "$1"
