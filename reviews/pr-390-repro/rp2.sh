#!/bin/bash
# usage: rp2.sh TREE LIST OUT ; one line per plant in OUT (result, name, last line of the failing run); resumable
. /home/claude/rv/env.sh
cd "$1" || exit 1
export HOME=/home/claude/h-$(basename $1); mkdir -p $HOME; export TMPDIR=$HOME/tmp; mkdir -p $TMPDIR
[ -e $HOME/.why3.conf ] || cp /root/.why3.conf $HOME/ 2>/dev/null
export XDG_STATE_HOME=$PWD/build/state   # as the Makefile exports it: without it test_tools_pick fails unplanted
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  case "$name" in \#*) continue;; esac
  grep -qF -- "	$name	" "$3" && continue
  cp -p "$file" $TMPDIR/rp.bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name	" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  why=""
  # a failed run can leave a journal that the next run recovers (false catches)
  case $PWD in /home/claude/t1) rm -f /home/claude/t1/build/state/homeros/journal/*;; /home/claude/tm) rm -f /home/claude/tm/build/state/homeros/journal/*;; esac
  case $target in
    dupes|unused|trace) if timeout 900 make -s $target >$TMPDIR/rp.run 2>&1; then r="NOT CAUGHT"; else r="caught"; fi;;
    *)
    if ! make -s san-objs >$TMPDIR/rp.build 2>&1; then r="caught(build)"; why=$(grep -m1 error $TMPDIR/rp.build)
    else
      case $target in
        test\ TESTS=*) t=${target#test TESTS=}; cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;");;
        flows*) make -s build/san/homeros >/dev/null 2>&1; cmd="make -s $target";;
      esac
      if timeout 900 bash -c "$cmd" >$TMPDIR/rp.run 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
    fi;;
  esac
  [ "$r" = caught ] && why=$(grep -m1 -E "FAIL|ERROR|rror:|Assert|timeout" $TMPDIR/rp.run | cut -c1-160)
  echo "$r	$name	$why" >> "$3"
  cp -p $TMPDIR/rp.bak "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros >/dev/null 2>&1
echo "END" >> "$3"
