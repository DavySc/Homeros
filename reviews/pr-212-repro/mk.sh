#!/bin/bash
# mk.sh DIR TEST: build build/san/test_TEST in DIR with the sanitizer objects
export PATH=/home/claude/tools-env/bin:$PATH
cd "$1" && make -s san-objs 2>&1 | tail -5
make -n test TESTS=$2 2>/dev/null | grep -m1 "^for t in $2;" | sed "s/^for t in $2; do //; s/ || exit 1;.*//; s/\$t/$2/g" > /tmp/link.$$.sh
bash /tmp/link.$$.sh 2>&1 | tail -5; rm -f /tmp/link.$$.sh
ls -la --time-style=+%T build/san/test_$2 | cut -c30-
