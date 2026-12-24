#!/bin/bash
# gen.sh PLANTFILE: each plant applied in /home/claude/pl, its own make target run (field 2); caught if it fails
cd /home/claude/pl && . /tmp/env.sh
grep -v -e '^#' -e '^$' "$1" | while IFS='~' read -r name target prep file old new; do
	git checkout -q -- .
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
	if (eval "$prep" && timeout 900 make -s $target) </dev/null >/tmp/gen.log 2>&1; then echo "NOT CAUGHT    $name"
	else echo "caught        $name: $(grep -a -m1 -P 'CHECK\(|FAIL |runtime error|ERROR: AddressSanitizer|rror' /tmp/gen.log | cut -c1-120)"; fi
done
git checkout -q -- .
