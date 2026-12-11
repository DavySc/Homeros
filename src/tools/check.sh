#!/usr/bin/env bash
# The Windows half of the pickers' path rules: builds tests/test_tools_win.c
# with the editor below the window (winlink, tools/winpass.sh) and runs it
# under Wine, as src/shada/check.sh does.
set -eu
cd "$(dirname "$0")/../.."
. tools/winpass.sh
for t in zig wine; do
	command -v $t >/dev/null || { echo "src/tools/check.sh: $t is not on PATH"; exit 2; }
done
mkdir -p build/win
[ -n "${XDG_RUNTIME_DIR:-}" ] || { export XDG_RUNTIME_DIR=$PWD/build/win/run; mkdir -p -m 700 "$XDG_RUNTIME_DIR"; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix-tools
mkdir -p build/win/gitbin
zig cc -target x86_64-windows-gnu -o build/win/gitbin/git.exe tests/git_win.c   # the picker's git (test_tools_win)
zig cc -target x86_64-windows-gnu -o build/win/gitbin/g++.exe tests/gxx_win.c   # SPC m m and SPC m r's compiler
export GITBIN="Z:$(echo "$PWD/build/win/gitbin" | tr / '\\')"
exe=build/win/test_tools_win.exe
winlink "$exe" tests/test_tools_win.c
pass 600 "$exe" wine || { echo "FAIL test_tools_win"; exit 1; }
