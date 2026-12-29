#!/bin/bash
# pd.sh PLANT-NAME-PART SNIP KEYS [FILE] [PRE]: the final text on the head and with that plant of plants.txt in (tree /root/rv/tc)
D=$(dirname $0); T=/root/rv/tc; export PATH=/usr/bin:/bin:$PATH
line=$(grep -F -- "$1" $D/plants.txt | head -1); [ -z "$line" ] && { echo "no plant $1"; exit 1; }
IFS='~' read -r name target prep file old new <<< "$line"
echo "##### $name"; echo "--- head:"; $D/demo.sh /root/rv/head "$2" "$3" "$4" "$5" | grep -v "^$\|^== \|mode "
cp -p $T/$file /tmp/pd.bak
python3 -I - "$T/$file" "$old" "$new" <<'PY' || { echo NOAPPLY; exit 1; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
(cd $T && make -s san-objs >/dev/null 2>&1)
echo "--- planted:"; $D/demo.sh $T "$2" "$3" "$4" "$5" | grep -v "^$\|^== \|mode "
cp -p /tmp/pd.bak $T/$file; touch $T/$file
