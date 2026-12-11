#!/bin/bash
# plants.sh FILE [dir]: each plant line of FILE (name~test TESTS=x~prep~file~old~new),
# applied in dir, the one unit test run alone, the tree restored
dir=${2:-/home/claude/pr}; cd $dir
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  t=${target#test TESTS=}
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  out=$(/home/claude/rv/one.sh $t $dir 2>&1); rc=$?
  git checkout -q -- "$file"
  if [ $rc = 0 ]; then echo "NOT CAUGHT  $name"; else echo "caught($rc)  $name :: $(echo "$out" | grep -v '^$' | head -1 | cut -c1-150)"; fi
done < "$1"
make -s san-objs >/dev/null 2>&1
