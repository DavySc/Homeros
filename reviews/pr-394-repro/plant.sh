#!/bin/bash
# plant.sh LIST OUT: each plant of LIST (tests/plants format) in /home/claude/x394; only the two checks the PR's plants name
. /home/claude/rv/env.sh
cd /home/claude/x394 || exit 1
touch "$2"
run() {
  case "$1" in
    *keys_regex*) make -n test TESTS=keys_regex 2>/dev/null | grep "^for t in keys_regex;" > /tmp/pl.cmd; timeout 900 bash /tmp/pl.cmd;;
    *) make -s build/san/conform_drv >/dev/null 2>&1 && timeout 900 python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json;;
  esac
}
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$2" && continue
  cp -p "$file" /tmp/pl.bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$2"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if ! make -s san-objs >/tmp/pl.build 2>&1; then r="caught(build)"
  elif run "$target" >/tmp/pl.run 2>&1; then r="NOT CAUGHT"; else r="caught: $(grep -v '^$' /tmp/pl.run | tail -1 | cut -c1-110)"; fi
  echo "$r	$name" >> "$2"
  cp -p /tmp/pl.bak "$file"; touch "$file"
done < "$1"
make -s san-objs >/dev/null 2>&1
echo "control: $(run "test TESTS=keys_regex" >/dev/null 2>&1 && echo regex-pass || echo REGEX-FAIL) $(run "test TESTS=" >/dev/null 2>&1 && echo replay-pass || echo REPLAY-FAIL)" >> "$2"
