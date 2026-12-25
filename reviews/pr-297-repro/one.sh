#!/bin/bash
# one.sh TEXTFILE KEYS(printf format) [ROWS COLS]: runs both builds, prints differing steps (or "equal") and the last line
cd /tmp/rv/dd; mkdir -p o; printf "$2" > o/k.bin
for b in main pr; do rm -rf o/h; mkdir o/h; cp "$1" o/a.txt; HOME=$PWD/o/h XDG_STATE_HOME=$PWD/o/h timeout 120 ./dd-$b o/a.txt o/k.bin ${3:-12} ${4:-60} v > o/$b.out 2> o/$b.err; echo "$b exit $?"; head -n 3 o/$b.err; done
if cmp -s o/main.out o/pr.out; then echo equal; else diff o/main.out o/pr.out | head -n ${5:-12}; fi
grep "msg=" o/pr.out | tail -n 1 | cut -c1-200
