#!/bin/sh
# From the repository's root: sh reviews/pr-270-repro/run.sh [bad dead lto]. Needs gcc, clang, lld, python3.
set -e
R=reviews/pr-270-repro; E=src/debug/engine; T=/tmp/pr270; mkdir -p $T/bad
export ASAN_OPTIONS=detect_leaks=0
SAN="-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined"
gcc $SAN -o $T/run $R/run.c $E/dwarf.c $E/dwconv.c $E/rdimake.c $E/rdi.c
gcc -O2 -o $T/run-O2 $R/run.c $E/dwarf.c $E/dwconv.c $E/rdimake.c $E/rdi.c
gcc $SAN -o $T/q $R/q.c $E/dwarf.c $E/dwconv.c $E/rdimake.c $E/rdi.c
gcc -g -O1 -o $T/bp $R/bp.c $E/*.c -lpthread
for c in ${*:-bad dead lto}; do case $c in
bad)   # B1 to B5: files that crash or hang the converter
	python3 $R/craft.py tests/fuzz_debug_dwarf/gcc-dwarf5 $T/bad; (cd $R && python3 deep.py $T/bad)
	for f in addrsize strtab units indirect; do echo "== $f (ASan build)"; $T/run $T/bad/$f 2>&1 | grep -E "ERROR|SUMMARY|^rdi" | head -3 || true; done
	echo "== addrsize (gcc -O2, as the editor is built)"; $T/run-O2 $T/bad/addrsize 2>&1 | tail -1 || true
	echo "== fuzz-crash (what make fuzz found)"; $T/run $R/fuzz-crash 2>&1 | grep -E "ERROR|SUMMARY|^rdi" | head -3 || true
	for f in extwrap dircount; do echo "== $f (20 s limit)"; timeout 20 $T/run-O2 $T/bad/$f || echo "exit $? (124: still running)"; done;;
dead)  # D1: functions the linker dropped, in a position-independent program and not
	gcc -g -O0 -ffunction-sections -Wl,--gc-sections -o $T/dead-pie $R/src/dead.c
	gcc -g -O0 -no-pie -ffunction-sections -Wl,--gc-sections -o $T/dead-nopie $R/src/dead.c
	clang++ -g -O0 -fuse-ld=lld -o $T/cxx-lld $R/src/x.cpp $R/src/y.cpp
	for x in dead-pie dead-nopie; do echo "== $x"; $T/q $T/$x | grep -E "'(add|main|unused_one|unused_two)'"; $T/q $T/$x dead.c 14; $T/bp $T/$x dead.c 4; done
	echo "== cxx-lld"; $T/q $T/cxx-lld | grep "'get'"; $T/q $T/cxx-lld t.hpp 5;;
lto)   # D2: gcc -flto leaves procedures without names
	gcc -g -O2 -flto -o $T/lto-gcc $R/src/a.c $R/src/b.c; clang -g -O2 -flto -fuse-ld=lld -o $T/lto-clang $R/src/a.c $R/src/b.c
	for x in lto-gcc lto-clang; do echo "== $x"; $T/q $T/$x | grep -v "'_\|printf\|register_tm\|frame_dummy"; done;;
esac; done
# Second pass. Step Out on Linux (B8), needs build/san/homeros and python3 with pyte:
#   mkdir /tmp/pr270/w && cp reviews/pr-270-repro/src/stepout.c /tmp/pr270/w/main.c && (cd /tmp/pr270/w && cc -g -O0 -o prog main.c &&
#   python3 $OLDPWD/reviews/pr-270-repro/drive.py $OLDPWD/build/san/homeros '2j\x1b[20~' ':Debug ./prog\r' '\x1b[23;2~' '\x1b[20~\x1b[15~')
#   the last screen says "ended with code 42"; ./prog alone exits 0.
# A slow file (N1): (cd reviews/pr-270-repro && python3 slow.py /tmp/pr270/bad/slow 60000 1000000) && time /tmp/pr270/run-O2 /tmp/pr270/bad/slow
