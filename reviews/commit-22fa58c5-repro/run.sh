#!/bin/bash
# run.sh [checkout]: build the probe against the checkout's sanitizer objects and run it
R=${1:-.}; H=$(dirname "$(readlink -f "$0")")
. /tmp/pw.env
cp "$H/cases.inc" "$R/tests/cases.inc"
python3 "$H/gen.py" "$R/tests/test_sql_explore.c" "$H/probe.inc" "$R/tests/test_sql_rv.c"
cd "$R" && make -s test TESTS=sql_rv 2>&1 | grep -v '^FAIL\|^make'
rm -f "$R/tests/test_sql_rv.c" "$R/tests/cases.inc"
