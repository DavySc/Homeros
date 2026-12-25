#!/bin/bash
# bt.sh <worktree>: build build/san/test_racket there (objects and link), without running it
cd "$1" || exit 1
make -s -j4 san-objs >/dev/null 2>&1
line=$(make -n test TESTS=racket 2>/dev/null | grep -m1 '^for t in racket')
cmd=${line#for t in racket; do }; cmd=${cmd%% || exit 1;*}
t=racket; eval "$cmd"
