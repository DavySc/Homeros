#!/usr/bin/env bash
# second pass on PR 206: the PR's plants (the lines it adds to tests/plants against main), each planted
# in the checkout at the head, its test rebuilt and run under ASan+UBSan (the binary alone for
# "test TESTS=x"; the whole make target for the others), the file put back
export PATH=/home/claude/Homeros/tools-env/bin:$PATH
cd ${ROOT:-/home/claude/Homeros}
while IFS='~' read -r name target prep file old new; do
	[ -z "$name" ] && continue
	[ -n "$ONLY" ] && [[ "$target" != $ONLY ]] && continue
	[ -n "$SKIP" ] && [[ "$target" == $SKIP ]] && continue
	cp $file /tmp/prplant.bak
	python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN  $name"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
	t=${target#test TESTS=}
	if [ "$t" != "$target" ] && [ "$t" != shada ]; then
		if ! make -s san-objs > /tmp/prplant.log 2>&1 || ! make -s -f /home/claude/rv/link.mk onetest T=$t TSRC=tests/test_$t.c >> /tmp/prplant.log 2>&1; then echo "DOES NOT BUILD  $name: $(grep -m1 error /tmp/prplant.log | cut -c1-120)"
		elif (rm -rf build/state; XDG_STATE_HOME=$PWD/build/state timeout 900 ./build/san/test_$t) > /tmp/prplant.run 2>&1; then echo "NOT CAUGHT  $name ($target)"
		else echo "caught  $name: $(grep -m1 -E 'CHECK|ERROR|runtime error|FAIL' /tmp/prplant.run | cut -c1-110)"; fi
	elif (eval "$prep" && eval make -s $target) </dev/null > /tmp/prplant.log 2>&1; then echo "NOT CAUGHT  $name ($target)"
	else echo "caught  $name ($target): $(grep -m1 -E 'CHECK\(|FAIL|does NOT|ERROR' /tmp/prplant.log | cut -c1-110)"; fi
	cp /tmp/prplant.bak $file
done < ${LIST:-/home/claude/rv/pr-plants2.txt}
make -s san-objs > /dev/null 2>&1
git status --short | grep -v "^??"
