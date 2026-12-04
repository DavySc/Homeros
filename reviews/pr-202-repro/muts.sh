cd /home/claude/Homeros
while IFS='~' read -r name file old new; do
  cp $file /tmp/r/keep.c
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN $name"; continue; }
import sys
p,o,n=sys.argv[1:4]; s=open(p).read()
if s.count(o)!=1: sys.exit(1)
open(p,'w').write(s.replace(o,n))
PY
  obj=build/san/o/${file%.c}.o
  if make -s build/san/o/src/core/draw.o build/san/o/src/core/core.o >/tmp/r/m.log 2>&1 && bash /tmp/r/link.sh >/tmp/r/m1.log 2>&1; then r1=pass; else r1=FAIL; fi
  r2=""
  for s in 11 13; do ./build/san/test_core_conceal /tmp/r/s$s.txt >/tmp/r/m2.log 2>&1 && r2="$r2 s$s:pass" || r2="$r2 s$s:FAIL($(tail -1 /tmp/r/m2.log | cut -c1-40))"; done
  r3=""
  if [ "$file" = src/core/core.c ]; then for t in core_contract tools_oilbuf core_fold; do sed "s/core_conceal/$t/g" /tmp/r/link.sh > /tmp/r/l2.sh; XDG_STATE_HOME=$PWD/build/state bash /tmp/r/l2.sh >/tmp/r/m3.log 2>&1 && r3="$r3 $t:pass" || r3="$r3 $t:FAIL"; done; fi
  echo "$name | committed:$r1 |$r2 |$r3 $(grep -m1 'error' /tmp/r/m.log /tmp/r/m1.log | cut -c1-80)"
  cp /tmp/r/keep.c $file
done < /tmp/r/muts2.txt
make -s build/san/o/src/core/draw.o build/san/o/src/core/core.o
