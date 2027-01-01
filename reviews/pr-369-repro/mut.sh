#!/bin/bash
# mut.sh NAME 'python replace expr old' 'new': plant in /tmp/rv/wt's mc.c, run the flow and test_keys_mc
. /tmp/rv/env.sh; cd /tmp/rv/wt; git checkout -q src
python3 - "$2" "$3" <<'PY'
import sys
s=open('src/keys/mc.c').read(); o,n=sys.argv[1].replace('¶','\n'),sys.argv[2].replace('¶','\n')
assert s.count(o)==1, s.count(o); open('src/keys/mc.c','w').write(s.replace(o,n))
PY
[ $? = 0 ] || { echo "$1: BROKEN"; exit; }
make -s build/san/homeros >/tmp/rv/mut-$1.log 2>&1 || { echo "$1: no build"; tail -3 /tmp/rv/mut-$1.log; git checkout -q src; exit; }
f=ok; make -s flows FLOWS=tests/flow_multicursor.txt >>/tmp/rv/mut-$1.log 2>&1 || f=FAIL
t=ok; make -s test TESTS=keys_mc >>/tmp/rv/mut-$1.log 2>&1 || t=FAIL
echo "$1: flow $f, test_keys_mc+replays $t"; cp build/san/homeros /tmp/rv/h-$1
git checkout -q src
