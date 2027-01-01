#!/bin/bash
# usage: ctl.sh TREE TEST... ; unplanted controls in the runner's environment
. /home/claude/rv/env.sh
cd "$1" || exit 1; shift
export HOME=/home/claude/h-$(basename $PWD); export TMPDIR=$HOME/tmp; export XDG_STATE_HOME=$PWD/build/state
for t in "$@"; do cmd=$(make -n test TESTS=$t 2>/dev/null | grep "^for t in $t;"); if bash -c "$cmd" >$TMPDIR/ctl.$t 2>&1; then echo "control ok $t"; else echo "control FAIL $t"; fi; done
