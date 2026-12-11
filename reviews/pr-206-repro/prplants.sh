#!/usr/bin/env bash
# review of PR 206: the PR's new and re-aimed plants, each planted in the worktree where make check
# ran (objects there, so only what changed is rebuilt), its own make target run, the file put back
export PATH=/home/claude/Homeros/tools-env/bin:$PATH
. /home/claude/rv/sqlenv
cd /home/claude/wt
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	cp $file /tmp/prplant.bak
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
	if (eval "$prep" && eval make -s $target) </dev/null > /tmp/prplant.log 2>&1; then echo "NOT CAUGHT  $name ($target)"
	else echo "caught  $name ($target): $(grep -m1 -E 'CHECK\(|FAIL|does NOT|ERROR|error' /tmp/prplant.log | cut -c1-150)"; fi
	cp /tmp/prplant.bak $file
done < /home/claude/rv/pr-plants.txt
git status --short
