#!/bin/bash
# flowfast.sh FILE [TREE]: each plant of FILE applied in TREE, `make -s flows FLOWS=tests/flow_sql.txt` run beside the second pair of servers, the tree restored.  An empty FILE line set runs the flow unplanted first.
. /home/claude/env.sh
cd "${2:-/home/claude/rv/wt3}" || exit 1
run() { F=${1:-tests/flow_sql.txt}; timeout 900 docker run --rm --network container:mssql2 --privileged -e SQL_SA_PASSWORD -e SQL_PG_PASSWORD -e PATH -v /:/host postgres:17 chroot /host bash -c "cd $PWD && make -s flows FLOWS=$F" >/tmp/flow.log 2>&1 </dev/null; }
run && echo "unplanted: ok" || { echo "unplanted: FAIL $(tail -n 2 /tmp/flow.log)"; exit 1; }
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if run "${target##*FLOWS=}"; then echo "NOT CAUGHT    $name"; else echo "caught        $name: $(grep -m1 -E 'flow_sql.txt:[0-9]+|FAIL|error' /tmp/flow.log | cut -c1-140)"; fi
  git checkout -q src tests
done < "$1"
