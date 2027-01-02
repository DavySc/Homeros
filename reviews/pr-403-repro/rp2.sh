#!/bin/bash
# usage: rp2.sh TREE LIST OUT ; as rp.sh, and the test's own line is followed
# by the two recorded Neovim replays (make test runs them for every TESTS=)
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
    t=${target#test TESTS=}
    make -n test TESTS=$t 2>/dev/null | grep -E "^for t in $t;|conform_drv" > "$TMPDIR/rp.cmd"
    if timeout 1500 bash -e "$TMPDIR/rp.cmd" >"$TMPDIR/rp.run" 2>&1 </dev/null; then r="NOT CAUGHT"; else r="caught: $(grep -m1 -iE 'fail|differ|error' "$TMPDIR/rp.run" | cut -c1-90)"; fi
  fi
  echo "$r	$name" >> "$3"
  cp -p "$TMPDIR/rp.bak" "$file"; touch "$file"
done < "$2"
make -s san-objs build/san/homeros >/dev/null 2>&1
echo "END" >> "$3"
