#!/bin/bash
# usage: keep.sh OUTDIR [extra env...]: tests/cost under Callgrind as tools/cost.py runs it, dumps kept
out=$1; shift
rm -rf $out; mkdir -p $out
python3 - $out <<'PY'
import sys,re
d=sys.argv[1]
src=open('tools/cost.py').read()
exec(src.split('with tempfile')[0])
for ext, text in ('c', C), ('sql', SQL), ('txt', C * 100): open(f'{d}/a.{ext}', 'w').write(text)
PY
env -i XDG_STATE_HOME=$out HOME=$out PATH=/nonexistent "$@" /usr/bin/valgrind -q --tool=callgrind --dump-instr=no --callgrind-out-file=$out/out build/stack/cost $out 2> $out/err
for f in $out/out.*; do n=$(grep -m1 '^desc: Trigger' $f | sed 's/.*Request: //'); [ -n "$n" ] && cp $f $out/$n.cg; done
cat $out/err | tr '\n' ' '; echo
