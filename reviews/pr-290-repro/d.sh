#!/bin/bash
rm -rf /tmp/shot/state/homeros/journal /tmp/raw.log
# d.sh ROWS key wait key wait ...  (\e[19~ is F8)
rows=$1; shift
python3 - "$rows" "$@" <<'PY'
import sys,json,subprocess
a=sys.argv[2:]
ks=[[a[i].encode().decode('unicode_escape'),float(a[i+1])] for i in range(0,len(a),2)]
subprocess.run(['python3','/home/claude/rv/drive.py',json.dumps(ks),sys.argv[1]])
PY
