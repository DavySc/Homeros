#!/usr/bin/env bash
# PR 193's review: what the suspend counts are when a thread's creation event
# comes during a step.  Builds stress_target with the changed check printing
# its counts instead of failing (and the count of two threads the step holds),
# on the engine as it is and with plant "debug win 603", and runs each on
# seeds 1..N, plain and attached.  Prints how often each set of counts came.
# usage (from the repository, wine and the mingw gcc on PATH):
#   bash reviews/pr-193-repro/counts.sh [N]      LOAD=12 adds that many busy loops
set -eu
cd "$(dirname "$0")/../.."
export WINEDEBUG=-all WINEPREFIX=${WINEPREFIX:-$HOME/.cache/homeros/wine-debug}
b=$PWD/build/pr-193; rm -rf "$b"; mkdir -p "$b/check" "$b/engine" "$b/out"
cp src/debug/engine/target.h "$b/engine/"
python3 - "$b" <<'PY'
import sys
b = sys.argv[1]
def swap(s, old, new):
    assert s.count(old) == 1, old
    return s.replace(old, new)
t = open('src/debug/engine/target.c').read()
open(b + '/engine/asis.c', 'w').write(t)
open(b + '/engine/planted.c', 'w').write(swap(t, 'if (t->step) SuspendThread(e.u.CreateThread.hThread);', 'if (t->step) (void)0;'))
s = open('src/debug/check/stress_target.c').read()
log = ('{ long o1 = -9, o2 = -9; for (uint32_t i = 0; i < lives; i += 1) if (live[i] != step && live[i] != e.thread) '
       '{ if (o1 == -9) o1 = held(live[i]); else if (o2 == -9) o2 = held(live[i]); } '
       'printf("COUNTS new thread %ld, stepping thread %ld, two held threads %ld %ld\\n", mine, its, o1, o2); }\n')
s = swap(s, 'in_step += 1;\n', 'in_step += 1;\n' + log)
s = swap(s, 'if (its != again || mine <= its) FAIL("a thread begun during a step is not held (count %ld, the stepping thread\'s %ld)", mine, its);', '')
open(b + '/check/counts.c', 'w').write(s)
PY
CC="${WINCC:-x86_64-w64-mingw32-gcc} -std=c17 -O1 -g -Wall -Wextra -Werror"
$CC src/debug/check/spin.c -o "$b/spin.exe"
for e in asis planted; do $CC "$b/engine/$e.c" "$b/check/counts.c" -o "$b/$e.exe" -ldbghelp; done
for i in $(seq 1 "${LOAD:-0}"); do (timeout 3600 sh -c 'while :; do :; done' &); done
cd "$b"
for e in asis planted; do for s in $(seq 1 "${1:-10}"); do for m in "" attach; do
	timeout 600 wine ./$e.exe spin.exe 2000 $s $m 2>/dev/null | tr -d '\r' | grep -E "^(COUNTS|stress_target)" > out/$e.$s.${m:-plain} || true
done; done; done
pkill -f 'while :; do :; done' || true
for e in asis planted; do
	echo "== engine $e: $(ls out/$e.* | wc -l) runs, $(grep -l 'rounds:' out/$e.* | wc -l) end without a failure, $(grep -l 'other threads ran during a step' out/$e.* | wc -l) end in 'other threads ran during a step'"
	cat out/$e.* | grep COUNTS | sort | uniq -c
done
