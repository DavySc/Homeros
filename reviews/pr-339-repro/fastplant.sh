#!/bin/bash
# planted.sh's rule in one warm copy: args: copy-dir, regex over the target field; reads plants from the repo
src=/home/claude/Homeros; tmp=$1; pat=$2; out=$3
export PATH=/usr/bin:/bin:$src/tools-env/bin:$PATH
[ -d $tmp ] || { mkdir -p $tmp; cp -r $src/Makefile $src/README.md $src/nixpkgs.nix $src/assets $src/include $src/ref $src/src $src/tests $src/tools $src/design $src/build $tmp/; }
cd $tmp
cat ${PLANTFILE:-$src/tests/plants/*.txt} | grep -v -e "^#" -e "^$" | while IFS='~' read -r name target prep file old new; do
  [[ $target =~ $pat ]] || continue
  [ -n "$FILTER" ] && [[ ! $name =~ $FILTER ]] && continue
  grep -qF "$name" $out 2>/dev/null && continue
  if [ -n "$prep" ]; then echo "SKIP(prep)    $name" >> $out; continue; fi
  cp $file /tmp/rv/keep.$$
  python3 - "$file" "$old" "$new" <<'PY' || { echo "BROKEN PLANT  $name" >> $out; continue; }
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply')
open(p, 'w').write(s.replace(old, new))
PY
  if (eval make -s $target) </dev/null > /tmp/rv/log.$$ 2>&1; then echo "NOT CAUGHT    $name   (make $target)" >> $out
  else
    cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$'
    why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' /tmp/rv/log.$$ | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^ *error:|No space left' | grep -v -E "$cc" | head -1)
    if [ -n "$why" ]; then echo "caught        $name   : ${why:0:150}" >> $out; else echo "FAILED OTHERWISE  $name : $(tail -1 /tmp/rv/log.$$)" >> $out; fi
  fi
  cp /tmp/rv/keep.$$ $file; touch $file
done
echo finished >> $out
