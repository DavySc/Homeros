#!/bin/bash
# runplants.sh FILE [PATTERN]: each plant of FILE applied in the checkout, its check run, the file restored
cd /home/claude/Homeros; export PATH=$PWD/tools-env/bin:$PATH
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	[ -n "$2" ] && ! [[ $name =~ $2 ]] && continue
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
	log=/tmp/plant.$(echo "$name" | cut -d' ' -f1).log
	if [[ $target == win* ]]; then rm -rf build/win/prefix-tools/drive_c/users/root/AppData/Local/Temp/homeros-pick; bash src/tools/check.sh > $log 2>&1; rc=$?; else eval make -s $target > $log 2>&1; rc=$?; fi
	if [ $rc = 0 ]; then echo "NOT CAUGHT  $name"; elif grep -qE '\.[ch]:[0-9]+(:[0-9]+)?: (fatal )?(error|warning)' $log; then echo "BUILD BROKE  $name"; else echo "caught      $name   [$(grep -m1 -E 'CHECK|FAIL|ERROR' $log | cut -c1-90)]"; fi
	git checkout -q -- "$file"
done < "$1"
