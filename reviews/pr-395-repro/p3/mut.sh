#!/bin/bash
# mut.sh TREE N OLD NEW: a driver with one change, to /tmp/rv/p3/m$N
export PATH=/usr/bin:/bin:/home/claude/Homeros/tools-env/bin:$PATH
cd $1 && cp -p src/keys/mc.c /tmp/rv/p3/mc.bak$2 && python3 -I - "$3" "$4" <<'PY' && make -s build/san/conform_drv 2>&1 | tail -3 && cp build/san/conform_drv /tmp/rv/p3/m$2; cp -p /tmp/rv/p3/mc.bak$2 src/keys/mc.c; touch src/keys/mc.c
import sys
s=open('src/keys/mc.c').read(); o=sys.argv[1].replace('¶','\n'); assert s.count(o)==1; open('src/keys/mc.c','w').write(s.replace(o,sys.argv[2].replace('¶','\n')))
PY
