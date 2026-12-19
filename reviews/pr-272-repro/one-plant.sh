#!/usr/bin/env bash
# one plant line on stdin arg: copy tree (with build/san), apply, run target, judge as tools/planted.sh
src=${SRC:-$PWD}
line="$1"
IFS='~' read -r name target prep file old new <<<"$line"
tmp=$(mktemp -d ${TMPDIR:-/tmp}/p.XXXXXX)
for x in $src/* $src/.github; do case $(basename $x) in build|tools-env) ;; *) cp -a $x $tmp/;; esac; done
mkdir $tmp/build
for x in $src/build/*; do case $(basename $x) in win|gcc|clang|state) ;; *) cp -a $x $tmp/build/;; esac; done
ln -s $src/tools-env $tmp/tools-env
if ! python3 - "$tmp/$file" "$old" "$new" <<'PY'
import sys
p, old, new = sys.argv[1], sys.argv[2].replace('¶', '\n'), sys.argv[3].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit('plant does not apply: %r' % old)
open(p, 'w').write(s.replace(old, new))
PY
then echo "BROKEN PLANT  $name"; rm -rf $tmp; exit; fi
if (cd "$tmp" && eval "$prep" && eval make -s $target) </dev/null >"$tmp.log" 2>&1
then echo "NOT CAUGHT    $name   (make $target passed)"
else
  cc='^$'
  case $target in compilers*|wincc*) ;; *) cc='(\.[ch]|<stdin>):[0-9]+(:[0-9]+)?: (fatal )?(error|warning):|^cc1|undefined reference|ld returned|^[0-9]+ errors? generated\.$';; esac
  why=$(grep -P 'CHECK\(|(?<!of )\b[1-9][0-9]* differ|\b[1-9][0-9]* of [0-9]+ [^.;]*?differ|WRONG|error|ERROR|Proved goals|sorry|deadly signal|FAIL' "$tmp.log" | grep -v -E '^(gcc|clang|cc) |^make|No rule|got error|^ *error:|No space left' | grep -v -E "$cc" | head -1)
  if [ -n "$why" ]; then echo "caught        $name   (make $target): ${why:0:160}"
  else echo "FAILED OTHERWISE  $name   (make $target): $(tail -1 "$tmp.log")"; cp "$tmp.log" ${TMPDIR:-/tmp}/fail.$$.log; fi
fi
rm -rf "$tmp" "$tmp.log"
