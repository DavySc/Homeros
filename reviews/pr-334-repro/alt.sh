#!/bin/bash
# usage: alt.sh K N : N pairs of attached stress runs (old, new alternating), 200 rounds; seed K*1000+i
export WINEDEBUG=-all PATH=/home/claude/Homeros/tools-env/bin:$PATH
cd /tmp/st2
for i in $(seq 1 $2); do for x in old new; do
  timeout 60 wine ./$x.exe spin.exe 200 $(( $1 * 1000 + i )) attach > out$x$1.txt 2>/dev/null
  echo "$x $1 $i rc=$? $(grep -c rounds: out$x$1.txt)"
done; done
