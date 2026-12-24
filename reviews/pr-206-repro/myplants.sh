#!/usr/bin/env bash
# review of PR 206: each line of myplants.txt (name~tests~file~text~replacement, ¶ a newline)
# planted in the checkout, the named tests rebuilt and run under ASan+UBSan, the file put back
cd /home/claude/Homeros
while IFS='~' read -r name tests file old new; do
	[ -z "$name" ] && continue
	cp $file /tmp/plant.bak
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
	res="not caught"
	if ! make -s san-objs > /tmp/plant.log 2>&1; then res="does not build: $(grep -m1 error /tmp/plant.log)"; else
	for t in $tests; do
		make -s -f /home/claude/rv/link.mk onetest T=$t TSRC=tests/test_$t.c >> /tmp/plant.log 2>&1 || { res="does not link"; break; }
		if ! (cd /home/claude/Homeros && rm -rf /home/claude/Homeros/build/state && XDG_STATE_HOME=/home/claude/Homeros/build/state timeout 600 /home/claude/Homeros/build/san/test_$t) > /tmp/plant.run 2>&1; then res="caught by test_$t: $(grep -m1 -E 'CHECK|ERROR|runtime error' /tmp/plant.run | cut -c1-140)"; break; fi
	done; fi
	echo "$name: $res"
	cp /tmp/plant.bak $file
done < "${1:-/home/claude/rv/repro/myplants.txt}"
make -s san-objs > /dev/null 2>&1
git -C /home/claude/Homeros status --short | head
