#!/usr/bin/env bash
# planted-some.sh PATTERN: tools/planted.sh's steps for the plants of tests/plants/debug.txt whose line matches PATTERN
# (grep -E), one after the other, each in its own copy: says whether its make target failed, and the log's last line.
cd "$(dirname "$0")/../.."
grep -E "$1" tests/plants/debug.txt | while IFS='~' read -r name target prep file old new; do
	tmp=$(mktemp -d)
	cp -r Makefile README.md nixpkgs.nix assets include ref src tests tools design "$tmp"/
	python3 - "$tmp/$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
	if (cd "$tmp" && eval "$prep" && eval make -s $target) </dev/null >"$tmp.log" 2>&1
	then echo "NOT CAUGHT    $name"
	else echo "failed        $name :: $(grep -E 'CHECK\(|differ|FAIL|error' "$tmp.log" | tail -1 | cut -c1-160)"
	fi
	rm -rf "$tmp"
done
