#!/bin/bash
# PL=checkout plants.sh FILE: each plant line of FILE applied in place in the checkout $PL (with its build/), its make target run, the file put back
cd $PL
export PATH=/usr/bin:/bin:$PATH:$PL/tools-env/bin
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name"; continue; fi
	if (eval "$prep" && eval timeout 1500 make -s $target) </dev/null >/tmp/plant.log 2>&1
	then echo "NOT CAUGHT    $name   (make $target passed)"
	else
		cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$'
		why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' /tmp/plant.log | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^ *error:|No space left' | grep -v -E "$cc" | head -1)
		if [ -n "$why" ]; then echo "caught        $name   (make $target): ${why:0:160}"
		else echo "FAILED OTHERWISE  $name   (make $target): $(tail -1 /tmp/plant.log)"; fi
	fi
	git checkout -q -- . 
done < "$1"
echo "plants done"
