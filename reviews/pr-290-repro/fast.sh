#!/bin/bash
# fast.sh PLANTFILE [PATTERN]: each plant of the file (matching PATTERN) whose target is test TESTS=sql_explore,
# applied in /home/claude/pl, sql objects rebuilt, test_sql_explore linked and run
cd /home/claude/pl && . /tmp/env.sh
make -n test TESTS=sql_explore | grep '^for t in' > /tmp/runtest.sh
grep -v -e '^#' -e '^$' "$1" | grep -e "${2:-.}" | while IFS='~' read -r name target prep file old new; do
	git checkout -q -- .
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	if (eval "$prep" && make -s san-objs && timeout 600 bash /tmp/runtest.sh) </dev/null >/tmp/fast.log 2>&1; then echo "NOT CAUGHT    $name"
	else
		why=$(grep -a -P 'CHECK\(|deadly signal|runtime error|ERROR: AddressSanitizer' /tmp/fast.log | head -1)
		if [ -n "$why" ]; then echo "caught        $name: ${why:0:140}"; else echo "FAILED OTHERWISE  $name: $(tail -2 /tmp/fast.log | tr '\n' ' ')"; fi
	fi
done
git checkout -q -- .
make -s san-objs >/dev/null 2>&1
