#!/bin/bash
# usage: rp.sh TREE LIST OUT ; one line per plant in OUT; resumable.
# After pr-358-repro/rp.sh; a HOME and TMPDIR of its own per tree.
. /tmp/probe/env.sh
cd "$1" || exit 1
export HOME="$1/.home" TMPDIR="$1/.tmp"
mkdir -p "$HOME" "$TMPDIR"
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$3" && continue
  cp -p "$file" "$TMPDIR/rp.bak"
  python3 -I /tmp/probe/apply.py "$file" "$old" "$new" || { echo "NOAPPLY	$name" >> "$3"; continue; }
  if ! make -s san-objs >"$TMPDIR/rp.build" 2>&1; then r="caught(build)"
  else
    case $target in
      test\ TESTS=*) t=${target#test TESTS=}; cmd=$(make -n test TESTS="$t" 2>/dev/null | grep "^for t in $t;");;
      *) make -s build/san/homeros >/dev/null 2>&1; cmd="make -s $target";;
    esac
    if timeout 900 bash -c "$cmd" >"$TMPDIR/rp.run" 2>&1 </dev/null; then r="NOT CAUGHT"; else r="caught: $(grep -v '^gcc\|^for t in' "$TMPDIR/rp.run" | grep -m1 -iE 'fail|CHECK|differ|error|Sanitizer' | cut -c1-110)"; fi
  fi
  echo "$r	$name" >> "$3"
  cp -p "$TMPDIR/rp.bak" "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros >/dev/null 2>&1
echo "END" >> "$3"
