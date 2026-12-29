#!/bin/bash
# rp.sh LIST OUT: each plant applied, built, its unit test run (no servers needed for sql_flow)
cd /home/claude/Homeros; export PATH=/usr/bin:/bin:$PWD/tools-env/bin:$PATH
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  cp -p "$file" /tmp/rv/bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$2"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p, encoding='utf-8', errors='surrogateescape').read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s.replace(old, new))
PY
  if timeout 600 make -s test TESTS=sql_flow >/tmp/rv/run 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
  echo "$r	$name	[$(grep -m1 -a "FAIL\|CHECK\|rror" /tmp/rv/run | cut -c1-120)]" >> "$2"
  cp -p /tmp/rv/bak "$file"; touch "$file"
done < "$1"
make -s san-objs >/dev/null 2>&1; make -s test TESTS=sql_flow >/dev/null 2>&1 && echo "CONTROL ok" >> "$2" || echo "CONTROL FAILED" >> "$2"
