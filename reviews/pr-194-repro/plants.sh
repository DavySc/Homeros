#!/usr/bin/env bash
# The reviewer's own plants for PR 194 (run in a scratch copy of the tree
# with build/stack already built; each restores its file).  Expected at
# d15337e0: A and B pass (not caught), the rest fail as they should.
t=src/loop/timer.c; cp $t /tmp/timer.orig
plant() { python3 - "$1" "$2" <<'PY'
import sys
p = 'src/loop/timer.c'; s = open(p).read()
old = '\tlong long tn = loop_now();'
assert s.count(old) == 1
i = s.rfind('\n\n', 0, s.index(old))
open(p, 'w').write((s[:i] + '\n\n' + sys.argv[1] + '\n' + s[i:]).replace(old, old + '\n\t' + sys.argv[2]))
PY
}
# A: an unbounded recursion under a name the list has for another file (text's drop, 14 deep)
plant 'static int drop(long long n) { volatile char b[4096]; b[0] = (char)n; return n ? drop(n - 1) + b[0] : 0; }' 'tn += drop(tn);'
make stack; echo "A rc=$?"; cp /tmp/timer.orig $t
# B: an unbounded recursion through a function pointer
plant 'static int (*volatile again)(long long);
static int deep(long long n) { volatile char b[4096]; b[0] = (char)n; return n ? again(n - 1) + b[0] : 0; }' 'again = deep; tn += deep(tn);'
make stack; echo "B rc=$?"; cp /tmp/timer.orig $t
# C: a size for a function that is not there
cp tests/stack-known.txt /tmp/sk.orig; echo "nosuch 16B no such function" >> tests/stack-known.txt
make stack; echo "C rc=$?"; cp /tmp/sk.orig tests/stack-known.txt
# T1..T5: trace
cp tests/trace-known.txt /tmp/tk.orig; cp design/FEATURES.md /tmp/feat.orig
echo F9.9 >> tests/trace-known.txt; make trace; echo "T1 rc=$?"; cp /tmp/tk.orig tests/trace-known.txt
sed -i '0,/<a id="F1.2"><\/a>/s//<a id="F1.1"><\/a>/' design/FEATURES.md; make trace; echo "T2 rc=$?"; cp /tmp/feat.orig design/FEATURES.md
sed -i 's/<a id="F7.2"><\/a>//' design/FEATURES.md; make trace; echo "T4 rc=$?"; cp /tmp/feat.orig design/FEATURES.md
# T5: a new requirement row without an id (passes: nothing checks that a row has one)
sed -i 's/^| <a id="F1.3"><\/a>Wrap .*$/&\n| Cursor blink | off |/' design/FEATURES.md; make trace; echo "T5 rc=$?"; cp /tmp/feat.orig design/FEATURES.md
