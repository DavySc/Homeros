#!/bin/bash
# fast.sh FILE [PATTERN]: tools/planted.sh's plants of FILE matching PATTERN, one at a
# time in the scratch copy /home/claude/pl (which keeps its build, so a plant costs one
# object and the target's run); planted.sh's own rule for what counts as a catch
cd /home/claude/pl && . /tmp/env.sh
grep -v -e '^#' -e '^$' "$1" | grep -e "${2:-.}" | while IFS='~' read -r name target prep file old new; do
	git checkout -q -- . 
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	if (eval "$prep" && eval timeout 1500 make -s $target) </dev/null >/tmp/fast.log 2>&1; then echo "NOT CAUGHT    $name"
	else
		cc='^$'
		case $target in compilers*|wincc*) ;; *) cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$';; esac
		why=$(grep -a -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' /tmp/fast.log | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^ *error:|No space left' | grep -v -E "$cc" | head -1)
		if [ -n "$why" ]; then echo "caught        $name: ${why:0:150}"; else echo "FAILED OTHERWISE  $name: $(tail -1 /tmp/fast.log)"; fi
	fi
done
git checkout -q -- .
