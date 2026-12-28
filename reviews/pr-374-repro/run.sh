#!/bin/bash
# run.sh STATEMENT: its preview's text (kind 0), and what SQL Server does with that text
cd /home/claude/Homeros
echo "=== $1"; s=$(python3 -c "
import sys; sys.path.insert(0,'/tmp/rv'); import pv
r,s=pv.preview('0',[sys.argv[1]])[0]
print(s if r==0 else 'REFUSED %d'%r)" "$1"); echo "$s" | head -8; case "$s" in REFUSED*) ;; *) /tmp/rv/ms.sh "$s" | tail -${2:-6};; esac
