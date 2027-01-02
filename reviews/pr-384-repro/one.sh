# usage: one.sh FILE OLD NEW CMD... ; applies, builds, runs, restores
f=$1 old=$2 new=$3; shift 3
cp -p "$f" /tmp/one.bak
python3 -I - "$f" "$old" "$new" <<'PY' || { echo NOAPPLY; exit 2; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
make -s san-objs build/san/homeros >/tmp/one.build 2>&1 || echo "build failed"
if timeout 1200 "$@" >/tmp/one.run 2>&1; then echo "NOT CAUGHT"; else echo "caught"; tail -4 /tmp/one.run | cut -c1-200; fi
cp -p /tmp/one.bak "$f"; touch "$f"
