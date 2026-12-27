# usage: git apply cases.patch in TREE (the PR head, built once with make test TESTS=debug_front), then bash run.sh TREE A B C D E F H
cd "$1" && shift && export PATH=/home/claude/tools-env/bin:/usr/bin:/bin:$PATH
make -n test TESTS=debug_front 2>&1 | grep -m1 "for t in debug_front" | sed "s/^for t in debug_front; do//; s/|| exit 1;.*//; s/\$\$t/debug_front/g" > /tmp/cc.txt; sh -c "$(cat /tmp/cc.txt)" || exit 1
for c in "$@"; do echo "== case $c"; REVIEW_CASE=$c ./build/san/test_debug_front 2>&1 | grep -v "^0x\|^ *$" | tail -${TAIL:-12}; done
