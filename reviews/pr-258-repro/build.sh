#!/bin/bash
# build.sh [TREE]: links this probe.c against TREE's sanitizer objects (after `make san-objs` built them) as TREE/build/san/probe258
P=$(cd "$(dirname "$0")" && pwd)/probe.c
cd "${1:-/home/claude/rv/wt2}" || exit 1
L=$(make -n test TESTS=sql_editor 2>/dev/null | grep 'tests/test_\$t\.c' | head -1 | sed "s/^for t in [a-z_]*; do //; s/ || exit 1;.*//; s#-o build/san/test_\\\$t#-o build/san/probe258#; s#tests/test_\\\$t\.c#$P -Itests -Wno-unused-function#")
eval "$L"
