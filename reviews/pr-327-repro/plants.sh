#!/bin/bash
# plants.sh: each plant of tests/plants/debug.txt aimed at test_debug_target, on main's test (old) and the PR's (new).
# One line per plant in /tmp/rv/plants.out; a plant already there is skipped, so the run can be taken up again.
export PATH=/usr/bin:/bin:$PATH
cd /tmp/rv/tree
cp src/debug/engine/target.c /tmp/rv/target.orig
cp /tmp/rv/old.c tests/test_pold.c; cp /tmp/rv/new.c tests/test_pnew.c
grep "TESTS=debug_target" tests/plants/debug.txt | while IFS='~' read -r name target prep file old new; do
	grep -q -F "$name" /tmp/rv/plants.out 2>/dev/null && continue
	cp /tmp/rv/target.orig src/debug/engine/target.c
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name" >> /tmp/rv/plants.out; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	make -s build/san/o/src/debug/engine/target.o > /tmp/rv/pl.build 2>&1 || { echo "NOBUILD $name" >> /tmp/rv/plants.out; continue; }
	res=""
	for t in pold pnew; do
		eval "$(cat /tmp/cc.txt)" >> /tmp/rv/pl.build 2>&1 || { res="$res $t=NOLINK"; continue; }
		timeout 300 ./build/san/test_$t > /tmp/rv/pl.$t.log 2>&1; rc=$?
		why=$(grep -m1 "CHECK(\|test_debug_target: round\|FAIL\|ERROR" /tmp/rv/pl.$t.log | cut -c1-110)
		res="$res | $t rc=$rc: $why"
	done
	echo "$name$res" >> /tmp/rv/plants.out
done
cp /tmp/rv/target.orig src/debug/engine/target.c
echo DONE >> /tmp/rv/plants.out
