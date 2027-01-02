#!/bin/bash
# usage: rp.sh TREE LIST OUT ; one line per plant in OUT; resumable
export PATH=/home/claude/Homeros/tools-env/bin:/usr/bin:/bin:$PATH
export SQL_SA_PASSWORD=$(cat /tmp/sa.pw) SQL_PG_PASSWORD=$(cat /tmp/pg.pw) SQL_ORA_PASSWORD=$(cat /tmp/ora.pw)
cd "$1" || exit 1
export HOME=$1/.home TMPDIR=$1/.tmp; mkdir -p $HOME $TMPDIR
touch "$3"
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "	$name" "$3" && continue
  cp -p "$file" $TMPDIR/rp.bak
  python3 -I - "$file" "$old" "$new" <<'PY' || { echo "NOAPPLY	$name" >> "$3"; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  if timeout 1500 make -s $target >$TMPDIR/rp.run 2>&1; then r="NOT CAUGHT"; else r="caught"; grep -q "No space left\|Out of diskspace" $TMPDIR/rp.run && r="DISK"; fi
  echo "$r	$name	$(grep -m1 -i "fail\|error\|differ\|SUMMARY" $TMPDIR/rp.run | cut -c1-110)" >> "$3"
  cp -p $TMPDIR/rp.bak "$file"; touch "$file"
  rm -f build/san/test_* 
done < "$2"
if timeout 1500 make -s ${CTL:-san-objs} >$TMPDIR/rp.run 2>&1; then echo "CONTROL ok" >> "$3"; else echo "CONTROL FAILED" >> "$3"; fi
echo "END" >> "$3"
