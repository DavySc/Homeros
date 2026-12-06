#!/bin/bash
# prun.sh TREE PLANTS: each plant applied in TREE (a copy of the repo with its
# build, cp -a), `make -s <target>` run, the file put back.  Needs the SQL
# test servers' passwords in the environment.
tree=$1; cd "$tree" || exit 2
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	cp "$file" /tmp/plant.keep
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	if make -s $target </dev/null > /tmp/plant.log 2>&1; then echo "NOT CAUGHT    $name"
	else echo "caught        $name: $(grep -m1 -E 'CHECK\(|error|FAIL|Sanitizer' /tmp/plant.log | cut -c1-150)"; fi
	cp /tmp/plant.keep "$file"; touch "$file"
done < <(grep -v -e '^#' -e '^$' "$2")
