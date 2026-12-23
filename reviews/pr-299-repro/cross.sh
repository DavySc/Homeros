#!/usr/bin/env bash
# review of PR 299: journals written by main's build (old), read by the PR's
# (new): recovered whole, appended to, recovered again by both builds.
# cross.sh WRITER READER: for each size, WRITER writes base + edits and
# crashes; READER recovers and appends; READER and WRITER both recover again.
set -u
W=$1 R=$2
export XDG_STATE_HOME=/tmp/rv-state; rm -rf $XDG_STATE_HOME /tmp/rv-f; mkdir -p $XDG_STATE_HOME /tmp/rv-f
ok=0 bad=0
for n in 0 1 5 31 32 33 63 64 65 4095 4096 65535 65536 65537 131071 131072 131104 200000 1000003; do
  for ed in 0 1 17; do
    f=/tmp/rv-f/t$n-$ed; head -c $n /dev/urandom > $f.src
    ./$W write $f $f.src $ed $((n+ed)) || { echo "write failed $n $ed"; bad=$((bad+1)); continue; }
    cp -r $XDG_STATE_HOME /tmp/rv-state-copy
    # 1: READER recovers exactly what WRITER had
    ./$R read $f $f.got >/dev/null && cmp -s $f.got $f.want || { echo "LOST n=$n edits=$ed: $R does not recover $W's journal"; bad=$((bad+1)); rm -rf /tmp/rv-state-copy; continue; }
    # 2: READER appends 9 edits and crashes; READER recovers them
    ./$R more $f $f.want2 9 $n >/dev/null || { echo "more failed $n $ed"; bad=$((bad+1)); }
    ./$R read $f $f.got2 >/dev/null && cmp -s $f.got2 $f.want2 || { echo "LOST n=$n edits=$ed: appended edits not recovered by $R"; bad=$((bad+1)); }
    # 3: WRITER reads what READER appended to WRITER's journal
    ./$W read $f $f.got3 >/dev/null && cmp -s $f.got3 $f.want2 && ok=$((ok+1)) || { echo "n=$n edits=$ed: $W cannot read its journal after $R appended"; bad=$((bad+1)); }
    rm -rf /tmp/rv-state-copy $f.*
  done
done
echo "$W -> $R: $ok whole, $bad bad"
