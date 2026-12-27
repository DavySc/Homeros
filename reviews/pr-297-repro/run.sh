#!/bin/bash
# run.sh FROM TO [STEPS]: seeds whose runs differ between main and the PR.
# A run that hits the time limit is compared as far as both went.
cd /tmp/rv/dd; mkdir -p w3
for s in $(seq $1 $2); do
  python3 gen3.py $s w3 ${3:-120}
  R=$((8 + s % 30)); C=$((20 + s * 7 % 100))
  rm -rf w3/h$s; mkdir -p w32/h$s; cp w3/t$s.txt w3/a$s.txt
  HOME=$PWD/w3/h$s XDG_STATE_HOME=$PWD/w3/h$s XDG_DATA_HOME=$PWD/w3/h$s XDG_CACHE_HOME=$PWD/w3/h$s timeout 120 ./dd2-main w3/a$s.txt w3/k$s.bin $R $C > w3/m$s.out 2> w3/m$s.err; em=$?
  rm -rf w3/h$s; mkdir -p w32/h$s; cp w3/t$s.txt w3/a$s.txt
  HOME=$PWD/w3/h$s XDG_STATE_HOME=$PWD/w3/h$s XDG_DATA_HOME=$PWD/w3/h$s XDG_CACHE_HOME=$PWD/w3/h$s timeout 120 ./dd2-pr w3/a$s.txt w3/k$s.bin $R $C > w3/p$s.out 2> w3/p$s.err; ep=$?
  rm -rf w3/h$s w3/a$s.txt
  nm=$(grep -c 'msg=\[.*\]$' w3/m$s.out); np=$(grep -c 'msg=\[.*\]$' w3/p$s.out); n=$((nm < np ? nm : np))
  bad=0; [ $em != 0 ] && [ $em != 124 ] && bad=1; [ $ep != 0 ] && [ $ep != 124 ] && bad=1
  if cmp -s <(head -n $n w3/m$s.out) <(head -n $n w3/p$s.out) && [ $bad = 0 ]; then
    [ $em$ep != 00 ] && echo "seed $s: time limit (main $em at $nm, PR $ep at $np), equal to there"
    rm -f w3/m$s.out w3/p$s.out w3/m$s.err w3/p$s.err w3/t$s.txt w3/k$s.bin
  else echo "seed $s DIFFERS: exits $em $ep, lines $nm $np"; fi
done
echo "done $1..$2"
