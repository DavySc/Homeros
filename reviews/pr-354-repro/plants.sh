#!/bin/bash
# plants.sh <tree with built objects> <plants file>: each plant in a copy of the tree, its check must fail
export PATH=/usr/bin:/bin:$PATH:/home/claude/Homeros/tools-env/bin
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	tmp=$(mktemp -d /tmp/plant.XXXXXX); cp -a "$1"/. "$tmp"/
	python3 - "$tmp/$file" "$old" "$new" <<'PY' || { echo "DOES NOT APPLY $name"; rm -rf "$tmp"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
	(cd "$tmp" && eval "$prep" && eval timeout 900 make -s $target) </dev/null >"$tmp.log" 2>&1; st=$?
	if [ $st = 0 ]; then echo "NOT CAUGHT  $name"
	elif [ $st = 124 ]; then echo "HANGS  $name"
	else echo "caught  $name: $(grep -m1 -E 'CHECK\(|differ|deadly signal|FAIL|ERROR' "$tmp.log" | cut -c1-150)"; fi
	rm -rf "$tmp" "$tmp.log"
done < <(grep -v -e '^#' -e '^$' "$2")
