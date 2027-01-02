#!/bin/bash
# usage: rp.sh TREE LIST OUT [CONTAINER]: each plant of LIST (the plants' format, target
# `test TESTS=sql_editor`) applied in TREE, the test built and run alone, in CONTAINER's network
# (a server set of its own) with a HOME and TMPDIR of its own; OUT gets result, seconds, name, first failure
. /tmp/rv/env.sh
cd "$1" || exit 1
NS=; [ -n "$4" ] && NS="nsenter -t $(docker inspect -f '{{.State.Pid}}' $4) -n"
L=/tmp/lanestate.$(basename $1); mkdir -p $L/home $L/tmp
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name	" "$3" && continue
  cp -p "$file" $L/bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	0	$name	" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p, encoding='utf-8', errors='surrogateescape').read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w', encoding='utf-8', errors='surrogateescape').write(s.replace(old, new))
PY
  rm -rf build/state $L/home/.local $L/tmp/*
  t="${target#test TESTS=}"; r=; s=$(date +%s)
  if ! make -s san-objs >$L/build 2>&1; then r="caught(build)"
  else cmd=$(sed "s/^for t in sql_editor;/for t in $t;/" /tmp/rv/cmd.txt)
    HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp timeout 1800 $NS bash -c "$cmd" >$L/run 2>&1; rc=$?
    if [ $rc = 0 ]; then r="NOT CAUGHT"; elif [ $rc = 124 ]; then r="HANGS"; else r="caught"; fi; fi
  echo "$r	$(( $(date +%s) - s ))	$name	[$(grep -m1 -a "CHECK(\|FAIL\|Error\|error:\|No space" $L/run $L/build 2>/dev/null | head -1 | cut -c1-160)]" >> "$3"
  cp -p $L/bak "$file"; touch "$file"
done < "$2"
make -s san-objs >/dev/null 2>&1
echo "END" >> "$3"
