#!/bin/bash
# usage: plant.sh <plants file> <grep pattern>: each matching plant in a scratch copy of the repo, its make target run
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
cd /home/claude/Homeros
grep -E "$2" "$1" | while IFS='~' read -r name target prep file old new; do
	tmp=$(mktemp -d /tmp/rev/p.XXXX)
	cp -r Makefile README.md nixpkgs.nix assets include ref src tests tools design "$tmp"/
	python3 - "$tmp/$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	if (cd "$tmp" && git init -q . 2>/dev/null; DEBUG_DATA=$HOME/.cache/homeros/debug-dc0948f97e4a92e446455b9850962063284af55f timeout 1500 make -s $target) </dev/null > "$tmp.log" 2>&1; then echo "NOT CAUGHT  $name"; else echo "caught ($(grep -E 'FAIL|rror|Terminated' $tmp.log | head -1 | cut -c1-150))  $name"; fi
	rm -rf "$tmp"
done
