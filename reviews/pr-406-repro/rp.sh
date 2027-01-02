#!/bin/bash
# usage: rp.sh TREE LIST OUT : one line per plant in OUT; resumable
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH; . /tmp/rv/env.sh
export HOME=$1/home TMPDIR=$1/tmp; mkdir -p $HOME $TMPDIR
cd "$1" || exit 1
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$3" && continue
  cp -p "$file" $1/rp.bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  s=$(date +%s)
  if [ -n "$FAST" ]; then
    case $target in
      "test TESTS=") cmd="make -s san-objs build/san/conform_drv && python3 tools/conform.py build/san/conform_drv --replay tests/conform-recorded.json && python3 tools/conform.py build/san/conform_drv --replay tests/conform-mc-recorded.json";;
      test\ TESTS=*) t=${target#test TESTS=}; cmd="make -s san-objs build/san/conform_drv && $(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;")"
        case x in x) cmd="$cmd && python3 tools/conform.py build/san/conform_drv --replay tests/conform-mc-recorded.json";; esac;;
      *) cmd="make -s $target";;
    esac
  else cmd="make -s $target"; fi
  if timeout 1500 bash -c "$cmd" >$1/rp.run 2>&1; then r="NOT CAUGHT"; else r="caught: $(grep -a 'FAIL\|differ\|error' $1/rp.run | tail -1 | cut -c1-120)"; fi
  echo "$r	$name	$(( $(date +%s) - s ))s" >> "$3"
  cp -p $1/rp.bak "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros build/san/conform_drv >/dev/null 2>&1
echo "END" >> "$3"
