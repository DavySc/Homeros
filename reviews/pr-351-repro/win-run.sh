#!/usr/bin/env bash
# builds probe_win.c with the instrumented backend.c as src/win/check.sh builds test_win, runs it under Wine
set -eu
cd /home/claude/pr351
export PATH=$PATH:/home/claude/pr351/tools-env/bin
pick() { if ls src/$1/*.c >/dev/null 2>&1; then echo src/$1/*.c; else echo ref/$1.c; fi; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix
. src/font/win.sh
zig cc -target x86_64-windows-gnu -std=c17 -Wall -Wextra -Iinclude -Itests -O1 -g -o /tmp/rv/win/probe.exe ${1:-/tmp/rv/win/probe_win.c} ${2:-/tmp/rv/win/backend.c} src/win/remote.c src/paint/*.c src/font/*.c $(pick grid) $(pick uni) $(pick theme) \
  -I/usr/include/stb -I/usr/include/nanosvg src/image/image.c src/file/*.c src/loop/*.c src/str/*.c $(pick text) build/win/stb.o $FONT_WIN -luser32 -lgdi32 -ldwmapi -lshell32
xvfb-run -a sh -c 'wine "$1"; s=$?; wineserver -w; exit $s' sh /tmp/rv/win/probe.exe
