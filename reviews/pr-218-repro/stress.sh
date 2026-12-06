# usage: stress.sh WORKERS ROUNDS TAG
cd /home/claude/exp; . /home/claude/rv/env.sh
for w in $(seq $1); do ( for r in $(seq $2); do for f in tests/flow_*.txt; do
  s=$(date +%s.%N); ./build/san/flow build/san/homeros $f > /home/claude/rv/stress/$3-$w-$r-$(basename $f).log 2>&1; rc=$?
  echo "$f $rc $(echo "$(date +%s.%N) - $s" | bc)" >> /home/claude/rv/stress/$3.txt; done; done ) & done; wait
