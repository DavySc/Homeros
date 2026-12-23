#!/bin/sh
# Review of PR 302: rebuilds every finding. Run from the repository's root after `make test` built build/san
# (the editor under ASan) and with tools-env/bin on PATH (zig). Writes into /tmp/pr302.
set -u
R=reviews/pr-302-repro; T=/tmp/pr302; mkdir -p $T
E="src/debug/engine/conv.c src/debug/engine/dwarf.c src/debug/engine/dwconv.c src/debug/engine/engine.c src/debug/engine/eval.c src/debug/engine/msf.c src/debug/engine/pdb.c src/debug/engine/rdi.c src/debug/engine/rdimake.c src/debug/engine/target.c src/debug/engine/unwind.c src/debug/engine/view.c src/debug/engine/x64.c"
F="-std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Iinclude -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all"
gcc $F -o $T/probe $R/probe.c $E && gcc $F -o $T/selftype $R/selftype.c $E || exit 2
export ASAN_OPTIONS=detect_leaks=0
echo "== B1 Zig's own backend, a packed struct (the program set a 5, b 17, c true, d 100)"
(cd $T && zig build-exe $OLDPWD/$R/z.zig -fno-llvm -femit-bin=$T/z_self && zig build-exe $OLDPWD/$R/z.zig -fllvm -femit-bin=$T/z_llvm)
$T/probe $T/z_self /z.zig 31 pk.a pk.b pk.d | sed -n '/^pk /p;/^--/,$p'
echo "== B2 a bit field across its type's unit, B3 unnamed members (the program set pk.j 3000, an {1, {2}, {3, 4}})"
gcc -O0 -g -o $T/t $R/t.c && $T/probe $T/t /t.c 48 pk.j an.s1 an.s2 | sed -n '/^pk /p;/^an /p;/^--/,$p'
echo "== B4 types that name themselves, and a pointer 40000 deep: the type's text overflows the stack"
python3 $R/hostile.py $T/h > /dev/null
for c in self_pointer self_array; do $T/probe $T/h/$c /h.c 11 2>&1 | grep -m1 "stack-overflow\|^p = "; done
python3 -c "print('int main(void){ int x=1; int *p1=&x; void *v=p1; int '+'*'*40000+'deep = v; return deep==0; }')" > $T/deep.c && gcc -g -O0 -o $T/deep $T/deep.c && $T/probe $T/deep /deep.c 1 2>&1 | grep -m1 "stack-overflow\|^deep = "
[ -x build/san/homeros ] && python3 $R/editor.py build/san/homeros $T/h/self_pointer $R/h.c 11 | head -4 2>/dev/null
echo "== B5 arguments after F11 into a function (flow_stepin.txt wants a 1, b 2)"
[ -x build/san/homeros ] && { gcc $F -Itests -o $T/flow tests/flow.c build/san/o/src/uni/uni.o -lutil && $T/flow build/san/homeros $R/flow_stepin.txt 2>&1 | grep -a "FAIL\|^  [ab]  \|: ok"; }
echo "== B6 records that name another type node as themselves"
$T/selftype $T/t
echo "== caller frames, C++ (c.cpp: d.count is 3), Zig names that are C's type words"
gcc -O0 -g -o $T/up $R/up.c && UP=2 $T/probe $T/up /up.c 3 | head -3
clang++ -O0 -gdwarf-4 -o $T/cpp $R/c.cpp && $T/probe $T/cpp /c.cpp 13 d.count d.id | sed -n '/^--/,$p'
(cd $T && zig build-exe $OLDPWD/$R/zn.zig -fno-llvm -femit-bin=$T/zn) && $T/probe $T/zn /zn.zig 7 | head -8
echo "== every numeric local against gdb, ten lines of t.c"
for b in "gcc -O0 -g" "clang -O0 -g" "gcc -O1 -g" "clang -O1 -g"; do $b -o $T/tc $R/t.c 2>/dev/null && (cd $T && cp $OLDPWD/$R/t.c . && python3 $OLDPWD/$R/cmpgdb.py $T/probe ./tc t.c 21 22 30 40 46 47 48 50 | tail -1 | sed "s|./tc|$b|"); done
echo "== the fuzzer's reach: see reviews/pr-302.md (clang -fprofile-instr-generate, seed.c built seven ways)"
echo "== B8 (second pass) 24 unnamed members of the record's own type: memory runs out, rm_add aborts"
gcc -std=c17 -D_DEFAULT_SOURCE -Iinclude -O1 -g -o $T/probe-plain $R/probe.c $E && gcc -o $T/fan $R/fan.s && (ulimit -v 3000000; $T/probe-plain $T/fan /fan.c 5 > /dev/null 2>&1; echo "probe ended with $? (134 is the abort)")
[ -x build/gcc/homeros ] && (ulimit -v 4000000; python3 $R/editor.py build/gcc/homeros $T/fan $R/fan.c 5 | head -2)
[ -x $T/flow ] && $T/flow build/san/homeros $R/flow_oneline.txt 2>&1 | grep -a "FAIL\|: ok\|^  x  "
echo "== D8 (third pass) the same program in the editor: Locals comes, about 40 s late"
[ -x $T/flow ] && [ -x build/gcc/homeros ] && R302=$PWD/$R $T/flow build/gcc/homeros $R/flow_fan.txt 2>&1 | grep -a "FAIL\|: ok"
