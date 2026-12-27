#!/bin/bash
# run the plants of a list in one built copy of the tree, as tools/planted.sh judges them
# usage: plants.sh COPY LIST OUT
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
cd "$1" || exit 1
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	grep -qF "$name" "$3" 2>/dev/null && continue
	cp -p "$file" /tmp/plant.orig.$$
	if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name" >> "$3"; continue; fi
	s=$(date +%s)
	if (eval "$prep" && eval timeout 1500 make -s $target) </dev/null > /tmp/plant.log.$$ 2>&1
	then echo "NOT CAUGHT    $name   (make $target passed)" >> "$3"
	else
		cc='^$'
		case $target in compilers*|wincc*) ;; *) cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$';; esac
		why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' /tmp/plant.log.$$ | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^ *error:|No space left' | grep -v -E "$cc" | head -1)
		if [ -n "$why" ]; then echo "caught        $name   ($(( $(date +%s) - s )) s): ${why:0:160}" >> "$3"
		else echo "FAILED OTHERWISE  $name   (make $target): $(tail -1 /tmp/plant.log.$$)" >> "$3"; fi
	fi
	cp /tmp/plant.orig.$$ "$file"   # a new mtime, so make builds it again
done < "$2"
echo "plants done" >> "$3"
