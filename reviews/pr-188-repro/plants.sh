#!/bin/bash
# plants.sh FILE: each plant applied in the exp tree, its test run, the tree restored
export PATH=tools-env/bin:$PATH
cd .
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp "$file" reviews/pr-188-repro/orig.c
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN  $name"; continue; fi
  if eval make -s $target > reviews/pr-188-repro/plant.log 2>&1; then echo "NOT CAUGHT  $name"
  else echo "caught  $name: $(grep -E 'CHECK\(|want |ours |FAIL|error' reviews/pr-188-repro/plant.log | head -2 | tr '\n' ' ' | cut -c1-220)"; fi
  cp reviews/pr-188-repro/orig.c "$file"
done < "$1"
