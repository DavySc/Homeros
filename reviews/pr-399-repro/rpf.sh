#!/bin/bash
# rpf.sh TREE LIST OUT: any plant, by its own make target (flows, win), one at a time
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
export HOMEROS_DBGSHIM=/home/claude/Homeros/tools-env/lib/libdbgshim.so
. /tmp/sqlenv
cd "$1" || exit 1
L=/tmp/lane.$(basename $1); mkdir -p $L/home $L/tmp
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp -p "$file" $L/bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p, encoding='utf-8', errors='surrogateescape').read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s.replace(old, new))
PY
  rm -rf build/state
  if timeout 1200 make -s $target >$L/run 2>&1; then r="NOT CAUGHT"; else r="caught"; [ $? = 124 ] && r="caught(timeout)"; fi
  echo "$r	$name	[$target] [$(grep -m1 -a "FAIL\|CHECK\|rror\|differ\|want" $L/run | head -1 | cut -c1-140)]" >> "$3"
  cp -p $L/bak "$file"; touch "$file"
done < "$2"
if true; then echo "no flows control" >> "$3"; fi
echo "END" >> "$3"
