#!/bin/bash
# control.sh TREE [CONTAINER]: the unplanted sql_editor test in the lane's network
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
. /tmp/sqlenv
cd "$1" || exit 1
NS=; [ -n "$2" ] && NS="nsenter -t $(docker inspect -f '{{.State.Pid}}' $2) -n"
L=/tmp/lane.$(basename $1); mkdir -p $L/home $L/tmp
rm -rf build/state $L/home/.local $L/tmp/*
make -s san-objs >/dev/null 2>&1
cmd=$(make -n test TESTS=${3:-sql_editor} 2>/dev/null | grep "^for t in ${3:-sql_editor};")
if HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp timeout 900 $NS bash -c "$cmd" >$L/ctl 2>&1; then echo "control passes $1"; else echo "CONTROL FAILS $1"; tail -5 $L/ctl; fi
