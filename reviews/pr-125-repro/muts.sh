#!/bin/bash
export PATH=/home/claude/tools-env/bin:$PATH
S=/tmp/claude-0/-home-claude/6e44d575-3313-596a-a246-15417d988df5/scratchpad
cd /home/claude/p125
while IFS='~' read -r name file old new; do
  [ -z "$name" ] && continue
  git checkout -q src
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  then echo "DOES NOT APPLY  $name"; continue; fi
  if ! T=core_fold bash $S/tf.sh > $S/mut.log 2>&1; then echo "BUILD FAILS  $name: $(grep error $S/mut.log | head -1)"; continue; fi
  if ./build/san/test_core_fold > $S/mut.log 2>&1; then echo "MISSED  $name"; else echo "caught  $name: $(tail -1 $S/mut.log | cut -c1-90)"; fi
done < $S/muts.txt
git checkout -q src
T=core_fold bash $S/tf.sh
