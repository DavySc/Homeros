#!/usr/bin/env bash
# run.sh FILE-OF-PLANT-LINES : each plant in a copy of the tree with build/ kept
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  tmp=$(mktemp -d); cp -a Makefile README.md nixpkgs.nix assets include ref src tests tools design build "$tmp"/
  python3 -I - "$tmp/$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; rm -rf "$tmp"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
  if (cd "$tmp" && eval "$prep" && eval make -s $target) </dev/null >"$tmp.log" 2>&1; then echo "NOT CAUGHT  $name"; else echo "caught  $name :: $(grep -v '^make' $tmp.log | tail -1 | cut -c1-150)"; fi
  rm -rf "$tmp" "$tmp.log"
done < "$1"
