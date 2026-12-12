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
  r=""
  for f in tests/test_core_fold.txt $S/s9001.txt $S/s9002.txt; do r="$r | $(./build/san/test_core_fold $f 2>&1 | tail -1 | grep -o '[0-9]* differ\|CHECK.*\|Sanitizer.*' | head -1)"; done
  echo "$name $r"
done < $S/muts2.txt
git checkout -q src
T=core_fold bash $S/tf.sh
