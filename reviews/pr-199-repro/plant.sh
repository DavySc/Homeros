#!/usr/bin/env bash
# plant.sh FILE...: each plant of FILE (tools/planted.sh's format) applied in
# place, its make target run, the file restored; incremental, so minutes not hours
for pf in "$@"; do while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] || [ "${name:0:1}" = "#" ] && continue
	cp "$file" /tmp/plant.bak
	if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name"; continue; fi
	if eval make -s $target </dev/null >/tmp/plant.log 2>&1; then echo "NOT CAUGHT    $name"
	else why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|ERROR|deadly signal|FAIL|never ended' /tmp/plant.log | grep -v -E '^(gcc|clang|cc) |^make' | head -1)
		[ -n "$why" ] && echo "caught        $name: ${why:0:100}" || echo "FAILED OTHERWISE  $name: $(tail -1 /tmp/plant.log | cut -c1-200)"; fi
	cp /tmp/plant.bak "$file"; touch "$file"
done < "$pf"; done
