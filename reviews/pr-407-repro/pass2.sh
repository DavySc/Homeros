#!/bin/bash
# usage: pass2.sh N LIST: lane N's tree (the new head's test), two unplanted runs, then LIST's plants
n=$1; . /tmp/rv/env.sh; cd /tmp/lane$n; L=/tmp/lanestate.lane$n
NS="nsenter -t $(docker inspect -f '{{.State.Pid}}' pg$n) -n"
make -s san-objs; bash -c "$(sed 's/; \.\/build\/san\/test_\$t .*$/; done/' /tmp/rv/cmd.txt)"
for i in 1 2; do s=$(date +%s); HOME=$L/home TMPDIR=$L/tmp TEMP=$L/tmp $NS ./build/san/test_sql_editor > $L/c2.$i 2>&1; echo "control run $i rc=$? $(( $(date +%s) - s ))s" >> /tmp/rv/pass2-control$n.out; done
/tmp/rv/rp.sh /tmp/lane$n $2 /tmp/rv/pass2-out$n.txt pg$n
