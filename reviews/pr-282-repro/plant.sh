# plant FILE OLD NEW CMD...: apply once, run CMD, restore
f=$1 old=$2 new=$3; shift 3
cp "$f" /tmp/rv/plant.bak
python3 - "$f" "$old" "$new" <<'PY' || { echo BROKEN; exit 2; }
import sys
p, o, n = sys.argv[1:]
s = open(p).read(); assert s.count(o) == 1, 'count %d' % s.count(o); open(p, 'w').write(s.replace(o, n))
PY
if eval "$@" > /tmp/rv/plant.log 2>&1; then r="NOT CAUGHT"; else r="caught"; fi
cp /tmp/rv/plant.bak "$f"
echo "$r: $(grep -E 'differ|FAIL|CHECK|error' /tmp/rv/plant.log | head -2 | tr '\n' ' ')"
