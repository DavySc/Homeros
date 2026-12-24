#!/bin/bash
# plant.sh NAME FILE PYTHON-REPLACE-OLD PYTHON-REPLACE-NEW : does test_forge / flow_inbox / fuzz catch it?
cd /home/claude/exp
python3 - "$2" "$3" "$4" <<'PY' || { echo "PLANT $1: text not found"; exit 1; }
import sys
f,old,new=sys.argv[1:]
s=open(f).read()
if s.count(old)!=1: sys.exit(1)
open(f,'w').write(s.replace(old,new))
PY
make build/san/homeros >/tmp/e/pl.log 2>&1 || { echo "PLANT $1: does not compile"; tail -3 /tmp/e/pl.log; git checkout -q src; exit; }
printf 'one:\n\t$(call tests,forge,$(SAN),san)\n' > /tmp/x.mk
if make -f Makefile -f /tmp/x.mk one >/tmp/e/pl-test.log 2>&1; then t=survives; else t=caught; fi
if make flows FLOWS=tests/flow_inbox.txt >/tmp/e/pl-flow.log 2>&1; then f=survives; else f=caught; fi
echo "PLANT $1: test_forge $t, flow_inbox $f"
git checkout -q src
