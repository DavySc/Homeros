#!/bin/bash
# PR 319 review: the plants of FILE (tests/plants' format) in one copy of the tree that keeps its build
# folder, so each costs one object and one link, not a whole build.  The verdict as tools/planted.sh's:
# make must fail and its output must name a check's failure.  usage: plants.sh COPY FILE OUT
copy=$1; out=$3
export PATH=/usr/bin:/bin:/home/claude/tools-env/bin:$PATH
cd "$copy" || exit 1
n=0
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  n=$((n+1))
  grep -qF "  $name   (" "$out" 2>/dev/null && continue
  cp -p "$file" /tmp/plant.keep
  if ! python3 - "$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
  then echo "BROKEN PLANT  $name   (" >> "$out"; continue; fi
  # a unit test's plant: first the test alone, built as the Makefile builds it (its command from make -n,
  # in /tmp/tf.cmd for test_forge); only when that passes, the whole target, as tools/planted.sh runs it
  quick=1
  if [[ $target =~ ^test\ TESTS=([a-z_0-9]+)$ ]] && [ -z "$prep" ]; then
    t=${BASH_REMATCH[1]}
    (make -s san-objs && bash <(sed "s#test_forge#test_$t#g" /tmp/tf.cmd) && XDG_STATE_HOME=$PWD/build/state timeout 1200 ./build/san/test_$t || echo "FAIL test_$t") </dev/null >/tmp/plant.log 2>&1
    grep -q "^FAIL test_$t" /tmp/plant.log && quick=0
  fi
  if [ $quick = 1 ] && (eval "$prep" && eval timeout 1200 make -s $target) </dev/null >/tmp/plant.log 2>&1
  then echo "NOT CAUGHT    $name   (make $target passed)" >> "$out"
  else
    cc='^$'
    case $target in compilers*|wincc*) ;; *) cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$';; esac
    why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' /tmp/plant.log | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error' | grep -v -E "$cc" | head -1 | cut -c1-160)
    if [ -n "$why" ]; then echo "caught        $name   (make $target): $why" >> "$out"
    else echo "FAILED OTHERWISE  $name   (make $target): $(tail -1 /tmp/plant.log | cut -c1-160)" >> "$out"; fi
  fi
  cp -p /tmp/plant.keep "$file"; touch "$file"
done < "$2"
echo "PLANTSDONE $n" >> "$out"
