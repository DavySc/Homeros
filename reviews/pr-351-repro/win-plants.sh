#!/usr/bin/env bash
# each plant of $1 (all in src/win/backend.c) put into a copy of backend.c; tests/test_win.c built with it as
# src/win/check.sh builds it and run under Wine: a failing run is a catch.  Results appended to $2.
cd /home/claude/pr351
export PATH=$PATH:/home/claude/pr351/tools-env/bin
pick() { if ls src/$1/*.c >/dev/null 2>&1; then echo src/$1/*.c; else echo ref/$1.c; fi; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix
. src/font/win.sh
while IFS='~' read -r name target prep file old new; do
  [ -z "$name" ] && continue
  grep -qF -- "  $name  :" "$2" 2>/dev/null && continue
  [ "$file" = src/win/backend.c ] || { echo "SKIPPED  $name  : not in backend.c" >> "$2"; continue; }
  python3 - "$old" "$new" <<'PY' || { echo "BROKEN  $name  :" >> "$2"; continue; }
import sys
old, new = sys.argv[1].replace('¶', '\n'), sys.argv[2].replace('¶', '\n')
s = open('src/win/backend.c').read()
if s.count(old) != 1: sys.exit(1)
open('/tmp/rv/win/planted/backend.c', 'w').write(s.replace(old, new))
PY
  if ! zig cc -target x86_64-windows-gnu -std=c17 -Wall -Wextra -Werror -Iinclude -O1 -g -fsanitize=undefined -fsanitize-trap=undefined \
    -o /tmp/rv/win/planted/t.exe tests/test_win.c /tmp/rv/win/planted/backend.c src/win/remote.c src/paint/*.c src/font/*.c $(pick grid) $(pick uni) $(pick theme) \
    -I/usr/include/stb -I/usr/include/nanosvg src/image/image.c src/file/*.c src/loop/*.c src/str/*.c $(pick text) build/win/stb.o $FONT_WIN -luser32 -lgdi32 -ldwmapi -lshell32 > /tmp/rv/win/planted/cc.log 2>&1; then
    echo "DOES NOT BUILD  $name  : $(tail -1 /tmp/rv/win/planted/cc.log | cut -c1-150)" >> "$2"; continue; fi
  timeout 400 xvfb-run -a sh -c 'wine "$1"; s=$?; wineserver -w; exit $s' sh /tmp/rv/win/planted/t.exe > /tmp/rv/win/planted/run.log 2>&1; st=$?
  if [ $st = 0 ]; then echo "NOT CAUGHT  $name  :" >> "$2"; else echo "caught ($st)  $name  : $(grep -a 'CHECK\|FAIL' /tmp/rv/win/planted/run.log | head -1 | cut -c1-160)" >> "$2"; fi
done < "$1"
echo end >> "$2"
