#!/bin/bash
# probe.sh <worktree> [name]: builds tests/test_<name>.c against the tree's sanitizer objects
n=${2:-rev354}
cd "$1" && make -s -j4 san-objs >/dev/null 2>&1
make -n test TESTS=$n 2>/dev/null | grep -m1 "^for t in $n" | sed "s/ || exit 1.*//; s/^for t in $n; do //; s/\\\$t/$n/g" > /tmp/probe-cmd.sh
bash /tmp/probe-cmd.sh 2>&1 | grep -v "^$" | head -20
