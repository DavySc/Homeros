#!/bin/bash
# PR 197 review: tools/planted.sh's rule (the check must fail, and say why) on one
# kept copy of the tree, so objects are built once.  usage: runplants.sh COPY plants.txt
cd "$1" || exit 2
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	cp "$file" /tmp/rv/plant.bak
	if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply (%d): %r' % (s.count(old), old))
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name"; continue; fi
	if (eval make -s $target) </dev/null >/tmp/rv/plant.log 2>&1
	then echo "NOT CAUGHT    $name"
	else
		why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|ERROR|deadly signal|FAIL' /tmp/rv/plant.log | grep -v -E '(\.[ch]):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):' | head -1)
		if [ -n "$why" ]; then echo "caught        $name: ${why:0:100}"; else echo "FAILED OTHERWISE  $name: $(tail -1 /tmp/rv/plant.log | cut -c1-200)"; fi
	fi
	cp /tmp/rv/plant.bak "$file"
done < "$2"
