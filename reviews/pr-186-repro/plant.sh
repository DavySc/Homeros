#!/usr/bin/env bash
# plant.sh FILE: each plant of FILE applied in this tree, its check run, the tree put back
# (planted.sh's rules, without its copy of the tree: the objects are reused)
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	if eval make -s $target </dev/null >/tmp/plant.log 2>&1; then echo "NOT CAUGHT    $name"
	else echo "caught        $name: $(grep -E 'CHECK\(|FAIL|error' /tmp/plant.log | head -2 | tr '\n' ' ')"; fi
	git checkout -- "$file"
done < "$1"
