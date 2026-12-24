#!/bin/bash
# mut.sh NAME (FILE OLD NEW)...: applies the replacements (¶ a newline; each
# OLD must occur once) to the PR's tree, rebuilds test_core_memo as make
# test TESTS=core_memo does and runs it; then restores the tree.
export PATH=/usr/bin:/bin:$PATH
W=${W:-/home/claude/Homeros}; cd $W || exit 1
name=$1; shift
while [ $# -ge 3 ]; do
python3 - "$1" "$2" "$3" <<'PY' || { echo "$name: DOES NOT APPLY"; git checkout -q -- src tests; exit 1; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
shift 3; done
objs=$(make -n test TESTS=core_memo 2>/dev/null | grep -m1 "^make -s")
eval "$objs" > /tmp/mut-build.log 2>&1 || { echo "$name: BUILD FAILED"; tail -5 /tmp/mut-build.log; }
/home/claude/rv/link.sh $W tests/test_core_memo.c /home/claude/rv/mut-bin > /tmp/mut-link.log 2>&1 || { echo "$name: LINK FAILED"; tail -5 /tmp/mut-link.log; }
out=$(timeout 300 /home/claude/rv/mut-bin 2>&1); rc=$?
echo "$name: exit $rc: $(echo "$out" | grep -m1 "CHECK\|unlike\|cases" | cut -c1-160)"
git checkout -q -- src tests
