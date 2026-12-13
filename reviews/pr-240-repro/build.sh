#!/bin/bash
# build.sh [TREE]: links probe.c against TREE's sanitizer objects (after `make test` built them)
cd "${1:-/home/claude/Homeros}" || exit 1
L=$(make -n test TESTS=sql_editor 2>/dev/null | grep 'tests/test_\$t\.c' | head -1 | sed 's/^for t in [a-z_]*; do //; s/ || exit 1;.*//; s#-o build/san/test_\$t#-o build/san/probe240#; s#tests/test_\$t\.c#reviews/pr-240-repro/probe.c -Itests -Wno-unused-function#')
eval "$L"
