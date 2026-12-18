#!/bin/sh
# Builds and runs test_review261.c as the Makefile builds a unit test (ASan,
# UBSan), after `make test TESTS=tools_zig` made the objects.
cd "$(dirname "$0")/../.." || exit 1
# usage: run.sh [rand|b]
t=review261${1:+_$1}
cp reviews/pr-261-repro/test_$t.c tests/test_$t.c
trap 'rm -f tests/test_$t.c build/san/test_$t' EXIT
make -n test TESTS=$t | grep '^for t in' | sh
