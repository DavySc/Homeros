#!/bin/bash
# link.sh WORKTREE SRC OUT [target=test]: links SRC as a unit test of WORKTREE is linked
. /tmp/rv/env.sh
cd "$1" || exit 1
cmd=$(make -n ${4:-test} TESTS=keys_regex 2>&1 | grep -m1 "for t in keys_regex" | sed 's/^for t in keys_regex; do //; s/ || exit 1;.*//')
cmd=${cmd//-o build\/san\/test_\$t tests\/test_\$t.c/-o $3 $2}
eval "$cmd"
