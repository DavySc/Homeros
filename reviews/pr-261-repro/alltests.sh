#!/bin/sh
# make test's loop over tests FROM..TO (of the Makefile's TESTS, sorted), going on
# after a failure: one line per test, "ok", "FAIL" or "BUILDFAIL", with its seconds.
# usage: alltests.sh FROM TO   (in the repository's root, after `make test TESTS=str`)
ts=$(ls tests/test_*.c | sed 's|tests/test_\(.*\)\.c|\1|' | sed -n "$1,$2p" | tr '\n' ' ')
rm -rf build/state
make -n test TESTS="$ts" | grep '^for t in' | sed -e 's/|| exit 1; \\\?/|| { echo "BUILDFAIL test_$t"; continue; }; /' -e 's/|| { echo "FAIL test_$t"; exit 1; }/> build\/san\/test_$t.out 2>\&1 \&\& echo "ok test_$t $(( $(date +%s) - s )) s" || echo "FAIL test_$t $(( $(date +%s) - s )) s: $(grep -m1 -E "CHECK|differ|ERROR" build\/san\/test_$t.out | cut -c1-150)"/' -e 's/; do /; do s=$(date +%s); /' | sh
