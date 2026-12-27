#!/bin/bash
# pv.sh NAME : sc_NAME and lsc_NAME with plant NAME (from rv-plants.raw) in scope.c
set -e
N=$1; D=/home/claude/rv/pv/$N; mkdir -p $D
python3 - "$N" "$D" <<'PY'
import sys
n,d=sys.argv[1:]
for l in open('/home/claude/rv/rv-plants.raw'):
    a=l.rstrip('\n').split('~')
    if a[0].split()[0]==n:
        s=open('/home/claude/pr337/'+a[1]).read(); old=a[2].replace('¶','\n'); assert s.count(old)==1
        open(d+'/scope.c','w').write(s.replace(old,a[3].replace('¶','\n')))
PY
cd /home/claude/pr337
FL=$(sed 's/ -o .*//' /home/claude/rv/mksc.sh)
$FL -Isrc/snip -c -o $D/scope.o $D/scope.c
for p in sc lsc; do
  sed "s# build/san/o/src/snip/scope.o # $D/scope.o #; s#-o /home/claude/rv/$p #-o /home/claude/rv/pv/${p}_$N #" /home/claude/rv/mk$p.sh | bash
done
