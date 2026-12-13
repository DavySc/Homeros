#!/bin/bash
# bt.sh <worktree> <test> <out> [obj=src ...]: builds tests/test_<test>.c with the sanitizer objects, replacing objects by sources
cd "$1" || exit 1
cmd=$(make -n test TESTS="$2" 2>/dev/null | grep "for t in" | head -1 | sed 's/^for t in [^;]*; do //; s/ || exit 1;.*//' | sed "s/\$t/$2/g")
out=$3; shift 3
cmd=${cmd/-o build\/san\/test_*([^ ])/}
cmd=$(echo "$cmd" | sed "s# -o build/san/test_[a-z_0-9]*# -o $out#")
for r in "$@"; do cmd=$(echo "$cmd" | sed "s#${r%%=*}#${r#*=}#"); done
eval "$cmd"
