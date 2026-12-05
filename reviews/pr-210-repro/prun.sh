#!/bin/bash
# prun.sh TREE PLANTS: each plant applied in TREE (a built checkout), its make target run
# incrementally, the file restored.  Faster than tools/planted.sh's fresh copy per plant.
# SQL_SA_PASSWORD and SQL_PG_PASSWORD come from the environment
export PATH=/home/claude/tools-env/bin:$PATH
cd "$1"
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	cp "$file" /tmp/prun.keep
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	case $file in *.h) touch src/sql/*.c tests/test_sql*.c;; esac
	if eval make -s $target </dev/null >/tmp/prun.log 2>&1
	then echo "NOT CAUGHT    $name"
	else echo "caught        $name: $(grep -E 'CHECK\(|ERROR|error|FAIL' /tmp/prun.log | head -1 | cut -c1-200)"; fi
	cp /tmp/prun.keep "$file"; touch "$file"
	case $file in *.h) touch src/sql/*.c tests/test_sql*.c;; esac
done < <(grep -v -e '^#' -e '^$' "$2")
