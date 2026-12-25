#!/bin/bash
# fast plant runner: one scratch tree (a worktree of the head with the built
# objects copied in), incremental builds.  usage: fast.sh PLANTS OUT
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
T=/home/claude/mut
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF "  $name  " "$2" 2>/dev/null && continue
  cp "$T/$file" /tmp/plant.bak
  if ! python3 - "$T/$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN  $name  " >> "$2"; continue; fi
  if (cd $T && eval "$prep" && eval timeout 1200 make -s $target) </dev/null > /tmp/plant.log 2>&1; then echo "NOT CAUGHT  $name  " >> "$2"
  else why=$(grep -a -P 'CHECK\(|WRONG|error|ERROR|deadly signal|FAIL|differ|Terminated' /tmp/plant.log | grep -v -E '^(gcc|clang|cc) |^make|No rule' | head -1 | cut -c1-200); echo "caught  $name  : $why" >> "$2"; fi
  cp /tmp/plant.bak "$T/$file"; touch "$T/$file"
done < "$1"
echo end >> "$2"
