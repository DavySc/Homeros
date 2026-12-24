#!/bin/bash
# runplants.sh FILE...: tools/planted.sh's loop on the given plant files, in a
# copy of the head that keeps its build directory (so one file recompiles)
export PATH=/home/claude/Homeros/tools-env/bin:$PATH
P=/home/claude/wt-plant
[ -d $P ] || cp -r /home/claude/wt-head $P
cat "$@" | grep -v -e '^#' -e '^$' | while IFS='~' read -r name target prep file old new; do
	(cd $P && git checkout -q -- src tests include)
	python3 - "$P/$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	if (cd $P && eval make -s $target) </dev/null >/tmp/plant.log 2>&1; then echo "NOT CAUGHT    $name"
	else echo "caught        $name: $(grep -m1 -E 'CHECK\(|FAIL|ERROR' /tmp/plant.log | cut -c1-110)"; fi
done
(cd $P && git checkout -q -- src tests include)
