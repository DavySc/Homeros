#!/usr/bin/env bash
# Runs the plants given on stdin (lines of tests/plants/*.txt) the way
# tools/planted.sh does, but in one scratch copy that keeps build/, so only
# the planted file is compiled again.  usage: plants.sh <repo> < lines
set -u
repo=$1; tmp=${SCRATCH:-/tmp/rv292}
rm -rf "$tmp"; mkdir -p "$tmp"; cp -r "$repo"/{Makefile,README.md,nixpkgs.nix,assets,include,ref,src,tests,tools,design,build} "$tmp"/
cd "$tmp"
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	cp "$file" $tmp.keep
	if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
	then echo "BROKEN PLANT  $name"; continue; fi
	if (eval "$prep" && eval make -s $target) </dev/null >$tmp.log 2>&1
	then echo "NOT CAUGHT    $name"
	else why=$(grep -P 'CHECK\(|FAIL|deadly signal|ERROR' $tmp.log | grep -v -E '(\.[ch]):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|ld returned' | head -2 | tr '\n' ' ' | cut -c1-160)
		if [ -n "$why" ]; then echo "caught        $name: $why"; else echo "FAILED OTHERWISE  $name: $(tail -1 $tmp.log | cut -c1-200)"; fi
	fi
	cp $tmp.keep "$file"; touch "$file"
done
echo DONE
