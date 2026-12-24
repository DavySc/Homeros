#!/usr/bin/env bash
# tools/planted.sh's plants and judging, in an already built copy of the
# tree (seconds a plant instead of a whole build): fast.sh PLANTS-FILE [grep]
# Run it in a `cp -a` of a tree where make test has run; it restores each file.
cd "$(dirname "$0")/../.."
grep -v '^#' "$1" | grep -- "${2:-.}" | while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	cp -p "$file" /tmp/fast.keep
	if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name"; continue; fi
	if (eval "$prep" && eval timeout 900 make -s $target) </dev/null >/tmp/fast.log 2>&1
	then echo "NOT CAUGHT    $name"
	else
		cc='^$'
		case $target in compilers*|wincc*) ;; *) cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$';; esac
		why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' /tmp/fast.log | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^error: |No space left' | grep -v -E "$cc" | head -1)
		if [ -n "$why" ]; then echo "caught        $name: $why"; else echo "FAILED OTHERWISE  $name: $(grep -E "$cc" /tmp/fast.log | head -1)"; fi
	fi
	cp -p /tmp/fast.keep "$file"; touch "$file"
done
