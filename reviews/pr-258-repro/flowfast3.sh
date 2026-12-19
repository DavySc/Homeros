#!/bin/bash
# flowfast3.sh FILE TREE NET: flowfast2.sh with --pid=host (in the container the chroot shows the host's /proc, and LeakSanitizer at the editor's exit reads /proc/<its pid>/task: without it the unplanted flow fails at its last line whenever the host has no such pid). each plant of FILE applied in TREE, its flow run beside the server pair of container NET, the tree restored (flowfast.sh, the tree and servers named)
. /home/claude/env.sh
NET=$3; cd "$2" || exit 1
run() { F=${1:-tests/flow_sql.txt}; timeout 900 docker run --rm --network container:$NET --privileged --pid=host -e SQL_SA_PASSWORD -e SQL_PG_PASSWORD -e PATH -v /:/host postgres:17 chroot /host bash -c "cd $PWD && make -s flows FLOWS=$F" >/tmp/flow.$NET.log 2>&1 </dev/null; }
run && echo "unplanted: ok" || { echo "unplanted: FAIL $(tail -n 2 /tmp/flow.$NET.log)"; exit 1; }
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if run "${target##*FLOWS=}"; then echo "NOT CAUGHT    $name"; else echo "caught        $name: $(grep -m1 -E 'flow_sql.txt:[0-9]+|FAIL|error' /tmp/flow.$NET.log | cut -c1-140)"; fi
  git checkout -q src tests
done < "$1"
