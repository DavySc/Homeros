#!/bin/bash
# fl.sh SCRIPT: run a flow with stderr kept; prints the failure and stderr
. /tmp/rv/env.sh
export PATH=${PRE:+$PRE:}/tmp/rv/bin:$PATH
: > /tmp/rv/err.log
cd /home/claude/Homeros
/tmp/rv/flow ${HW:-/tmp/rv/hw} $1 2>&1 | grep -v '^~ *$' | grep -v '^ *$' | head -${N:-45}
echo "--- stderr:"; head -c ${E:-3000} /tmp/rv/err.log
