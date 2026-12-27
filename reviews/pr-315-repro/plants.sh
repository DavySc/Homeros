#!/bin/bash
# tools/planted.sh's steps on chosen plants, on a copy that keeps the built objects
cd /home/claude/probe
export PATH=/usr/bin:/bin:$PATH
while IFS='~' read -r name target prep file old new; do
	grep -qF "$name" /tmp/plants.out 2>/dev/null && continue
	tmp=$(mktemp -d)
	cp -a Makefile README.md nixpkgs.nix assets include ref src tests tools design build "$tmp"/
	python3 - "$tmp/$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name" >> /tmp/plants.out; rm -rf "$tmp"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
	if (cd "$tmp" && eval "$prep" && eval timeout 900 make -s $target) </dev/null >"$tmp.log" 2>&1
	then echo "NOT CAUGHT    $name" >> /tmp/plants.out
	else
		cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$'
		why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' "$tmp.log" | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^ *error:|No space left' | grep -v -E "$cc" | head -1)
		if [ -n "$why" ]; then echo "caught        $name: $why" >> /tmp/plants.out
		else echo "FAILED OTHERWISE  $name: $(tail -1 "$tmp.log")" >> /tmp/plants.out; fi
	fi
	rm -rf "$tmp" "$tmp.log"
done < /tmp/sel.txt
echo done >> /tmp/plants.out
