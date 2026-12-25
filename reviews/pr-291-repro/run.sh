#!/bin/sh
# Review of PR 291: reproduces the findings. From the repository's root: sh reviews/pr-291-repro/run.sh
# Needs gcc, clang (libFuzzer), gdb, python3. Leaves its files in /tmp/pr-291.
set -e
R=$(cd "$(dirname "$0")" && pwd); H=$(cd "$R/../.." && pwd); E=$H/src/debug/engine; W=/tmp/pr-291
mkdir -p $W && cd $W && cp "$R"/* . && mkdir -p ../Homeros && ln -sfn "$H/src" ../Homeros/src
echo "== B1, B2, D5: crafted images through tests/fuzz_debug_unwind.c"
clang -g -O1 -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined -I"$H/include" -o fz "$H/tests/fuzz_debug_unwind.c" $E/unwind.c $E/dwarf.c
for k in ok reg zlen; do python3 craft.py $k $k.bin; echo "-- $k"; ./fz $k.bin 2>&1 | grep -E "runtime error|Executed" || true; done
echo "== B3, B4: the stack in a qsort comparison, ours and gdb's (dynamic, then gcc -static)"
gcc -g -O1 -o bt bt.c $E/unwind.c $E/target.c $E/dwarf.c
gcc -g -O0 -w -o q q.c && ./bt.sh ./q cmp 2>/dev/null
gcc -g -O0 -w -static -o qs q.c && ./bt.sh ./qs cmp 2>/dev/null
echo "== D1: a signal at a function's first instruction"
clang -g -O0 -static -o sigs sig.c && ./bt.sh ./sigs stop 2>/dev/null
echo "== beside gdb at every step (static builds with .eh_frame_hdr)"
gcc -g -O1 -o steps steps.c $E/unwind.c $E/target.c $E/dwarf.c
for b in "clang -O2 -static" "gcc -O2 -static -Wl,--eh-frame-hdr" "gcc -O0 -static -Wl,--eh-frame-hdr"; do
	$b -o st st.c; ./steps ./st "$(nm st | awk '$3 == "main" { print $1 }')" 30000 > ours.txt
	gdb -q -batch -ex "py N=30000; BASE=0x400000; OUT='gdb.txt'" -x steps.gdb.py ./st > /dev/null 2>&1
	echo "$b: $(python3 cmp.py ours.txt gdb.txt 0)"
done
echo "== the editor's Call Stack in a qsort comparison: build/san/flow build/san/homeros reviews/pr-291-repro/flow_qsort.txt (after make flows)"
