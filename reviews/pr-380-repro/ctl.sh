#!/bin/bash
# unplanted control: test_git in a lane tree, under the same load
. /tmp/env.sh
cd "$1"; lane=$(basename "$1"); export HOME=/tmp/lane-$lane/home TMPDIR=/tmp/lane-$lane/tmp
make -s san-objs >/dev/null 2>&1
cmd=$(make -n test TESTS=git 2>/dev/null | grep "^for t in git;")
if timeout 1500 bash -c "$cmd" > /tmp/ctl.$lane 2>&1; then echo "control pass $lane"; else echo "control FAIL $lane"; fi >> /home/claude/rv/ctl.txt
