#!/bin/bash
# build and run one of this directory's tests under the sanitizers, from the
# repository's root after `make test TESTS=core_drag` built the objects:
#   reviews/pr-328-repro/run.sh rv3          finding 1, keys and mouse only
#   reviews/pr-328-repro/run.sh rv1 b        finding 1's path with frames reused (no fault)
#   reviews/pr-328-repro/run.sh rv2 3        random test, seed 3 (RV_SKIP=m leaves core_win_move from the loop out)
# The test is copied into tests/ for the build and taken out again, so
# `make test` and `make trace` never see it.
t=$1; shift
cp "$(dirname "$0")/test_$t.c" tests/test_$t.c
PATH=/usr/bin:/bin:$PATH make -s -n test TESTS=$t | grep -m1 '^for t in' | sed 's#\./build/san/test_\$t ||.*#true; done#' | bash
rc=$?
rm -f tests/test_$t.c
[ $rc = 0 ] && ./build/san/test_$t "$@"
