#!/bin/bash
# one.sh TEST [dir]: build the sanitizer objects and run one unit test alone
t=$1; cd ${2:-/home/claude/pr}
export PATH=/home/claude/Homeros/tools-env/bin:$PATH
mkdir -p build/san
make -s san-objs 2>&1 | grep -v "jobserver" | tail -5
line=$(make -n test TESTS=$t | grep '^for t in' | head -1 | sed -e 's/^for t in [^;]*; do //' -e 's/ || exit 1;.*//')
eval "$line" 2>&1 | tail -5
[ ${PIPESTATUS[0]} = 0 ] || exit 2
timeout ${TMO:-300} ./build/san/test_$t 2>&1 | tail -4; exit ${PIPESTATUS[0]}
