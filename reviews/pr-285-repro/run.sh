#!/bin/bash
# usage: run.sh plants.txt  (in the worktree); builds+runs test_keys_clip per plant
cd "$(git rev-parse --show-toplevel)"; export PATH=$PWD/tools-env/bin:$PATH
while IFS= read -r line; do
  name=${line%%~*}
  python3 - "$line" <<'PY' || { echo "$name: NOT APPLIED"; continue; }
import sys
p=sys.argv[1].split('~',5); f=p[3]; old=p[4].replace('¶','\n'); new=p[5].replace('¶','\n')
s=open(f).read(); assert s.count(old)==1, s.count(old)
open(f,'w').write(s.replace(old,new))
PY
  if make -s --eval 'probe: san-objs ; $(call tests,keys_clip,$(SAN),san)' probe >/tmp/rvp/$name.log 2>&1; then echo "$name: MISSED"; else echo "$name: caught ($(grep -m1 -o 'test_keys_clip.c:[0-9]*\|error' /tmp/rvp/$name.log))"; fi
  git checkout -q src
done < "$1"
