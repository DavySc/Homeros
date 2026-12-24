#!/bin/bash
# link.sh WORKTREE SRC OUT: links SRC as test_core_memo of WORKTREE is linked
export PATH=/usr/bin:/bin:$PATH
cd "$1" || exit 1
cmd=$(make -n test TESTS=core_memo 2>&1 | grep -m1 "for t in core_memo" | sed 's/^for t in core_memo; do //; s/ || exit 1;.*//')
cmd=${cmd//-o build\/san\/test_\$t tests\/test_\$t.c/-o $3 $2}
eval "$cmd"
