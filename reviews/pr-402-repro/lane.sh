#!/usr/bin/env bash
# lane.sh LANE LIST OUT: each plant of LIST (lines of tests/plants/*.txt aimed at src/win/backend.c)
# applied to a copy of the tree, test_win.exe alone built and run under Wine
set -u
lane=$1 list=$2 out=$3
R=/home/claude/Homeros
T=/tmp/rv/tree$lane
export PATH=$R/tools-env/bin:/usr/bin:/bin:$PATH
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=/tmp/rv/prefix$lane
if [ ! -d $T ]; then mkdir -p $T && cp -r $R/Makefile $R/include $R/ref $R/src $R/tests $R/tools $T/ && mkdir -p $T/build && cp -r $R/build/win $R/build/font $T/build/ 2>/dev/null; rm -rf $T/build/win/prefix*; fi
cd $T
. tools/winpass.sh
. src/font/win.sh
pick() { if ls src/$1/*.c >/dev/null 2>&1; then echo src/$1/*.c; else echo ref/$1.c; fi; }
build() {
  zig cc -target x86_64-windows-gnu -std=c17 -Wall -Wextra -Werror -Iinclude -O1 -g -fsanitize=undefined -fsanitize-trap=undefined \
   -o build/win/test_win.exe tests/test_win.c src/win/*.c src/paint/*.c src/font/*.c $(pick grid) $(pick uni) $(pick theme) \
   -I/usr/include/stb -I/usr/include/nanosvg src/image/image.c src/file/*.c src/loop/*.c src/str/*.c $(pick text) build/win/stb.o $FONT_WIN -luser32 -lgdi32 -ldwmapi -lshell32 > build.log 2>&1
}
run() { pass 300 build/win/test_win.exe xvfb-run -a sh -c 'wine "$1"; s=$?; wineserver -w; exit $s' sh > run.log 2>&1; }
n=0
while IFS= read -r line; do
  n=$((n+1))
  name=${line%%~*}
  cp $R/src/win/backend.c src/win/backend.c; cp $R/tests/test_win.c tests/test_win.c
  if [ "$line" != CONTROL ]; then
  python3 - "$line" <<'PY' || { echo "NOAPPLY~$name" >> $out; continue; }
import sys
f = sys.argv[1].split('~', 5)
p, old, new = f[3], f[4].replace('¶', '\n'), f[5].replace('¶', '\n')
s = open(p).read()
if s.count(old) != 1: sys.exit(1)
open(p, 'w').write(s.replace(old, new))
PY
  fi
  if ! build; then echo "caught(build)~$name" >> $out; continue; fi
  if run; then echo "PASSED~$name" >> $out; else echo "caught~$name~$(grep -m1 -a 'tests/\|FAIL\|Trace\|Illegal' run.log | cut -c1-80)" >> $out; fi
done < $list
echo "DONE lane $lane" >> $out
