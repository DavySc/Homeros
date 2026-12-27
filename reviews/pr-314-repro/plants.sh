#!/bin/bash
# plants.sh TREE FILE: each plant of FILE (tools/planted.sh's format) in TREE
# itself, built incrementally, the tree put back after each.  For a review:
# tools/planted.sh builds a whole copy per plant.
tree=$1; file=$(realpath "$2"); cd "$tree" || exit 2
export PATH=/usr/bin:/bin:$PATH   # no wrapper git (flow_project)
grep -v -e '^#' -e '^$' "$file" | while IFS='~' read -r name target prep f old new; do
	python3 - "$f" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	if (eval "$prep" && eval timeout 900 make -s $target) </dev/null >/tmp/plant.log 2>&1; then echo "NOT CAUGHT    $name"
	else echo "caught        $name: $(grep -E 'CHECK\(|FAIL|ERROR|deadly signal|no "' /tmp/plant.log | head -1 | cut -c1-160)"; fi
	git checkout -q -- "$f"
done
make -s san-objs >/dev/null 2>&1
