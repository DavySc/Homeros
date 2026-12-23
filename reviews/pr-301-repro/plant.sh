#!/usr/bin/env bash
# plant.sh name target file old new: plants in a copy of the checkout this
# runs in, runs make -s target there, says whether the check failed
name=$1 target=$2 file=$3 old=$4 new=$5
tmp=$(mktemp -d)
cp -r Makefile README.md nixpkgs.nix assets include ref src tests tools design build "$tmp"/
python3 - "$tmp/$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; exit 1; }
import sys
p, old, new = sys.argv[1:4]
s = open(p).read()
if s.count(old) != 1: sys.exit('applies %d times' % s.count(old))
open(p, 'w').write(s.replace(old, new))
PY
if (cd "$tmp" && eval make -s $target) </dev/null >"$tmp.log" 2>&1; then echo "NOT CAUGHT  $name"; else echo "caught      $name: $(grep -m1 -E 'FAIL|owned|error' "$tmp.log" | cut -c1-160)"; fi
rm -rf "$tmp"
