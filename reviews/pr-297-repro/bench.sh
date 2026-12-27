#!/bin/bash
# bench.sh NAME FILE SETUP TIMED [RUNS]: alternating runs of main and the PR; median (range) of ms, and RSS
cd /tmp/rv/bench; printf "$3" > s.bin; printf "$4" > k.bin
for i in $(seq ${5:-5}); do for b in main pr; do rm -rf h; mkdir h; cp "$2" a.txt; HOME=$PWD/h XDG_STATE_HOME=$PWD/h ./bb-$b a.txt s.bin k.bin >> res.$b; done; done
python3 - "$1" <<'PY'
import sys,statistics
out=[sys.argv[1]]
for b in ("main","pr"):
    L=[l.split() for l in open("res."+b)]
    ms=[float(x[0]) for x in L]; mb=[int(x[2]) for x in L]
    out.append("%s %.1f (%.1f-%.1f) ms, %d MB, %s" % (b, statistics.median(ms), min(ms), max(ms), statistics.median(mb), " ".join(L[0][4:])))
print(" | ".join(out))
PY
rm -f res.main res.pr
