#!/usr/bin/env bash
# The Windows half of src/tty/: builds tests/test_tty_win.c for Windows with
# zig cc and runs it under Wine, as src/loop/check.sh; on Windows itself
# (CI's windows job) it runs there, for what Wine does not do (a
# pseudoconsole's resize).  UBSan traps; ASan has no runtime for this target.
set -eu
cd "$(dirname "$0")/../.."
. tools/winpass.sh
run=wine; [ "${OS:-}" = Windows_NT ] && run=
for t in zig $run; do
	command -v $t >/dev/null || { echo "src/tty/check.sh: $t is not on PATH"; exit 2; }
done
mkdir -p build/win
[ -z "$run" ] || [ -n "${XDG_RUNTIME_DIR:-}" ] || { export XDG_RUNTIME_DIR=$PWD/build/win/run; mkdir -p -m 700 "$XDG_RUNTIME_DIR"; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix-tty
exe=build/win/test_tty_win.exe
zig cc -target x86_64-windows-gnu -std=c17 -Wall -Wextra -Werror -Iinclude -O1 -g \
  -fsanitize=undefined -fsanitize-trap=undefined -o "$exe" tests/test_tty_win.c src/tty/tty.c src/tools/match.c src/grid/grid.c src/uni/uni.c src/str/str.c ref/theme.c src/loop/*.c -lshell32 -lws2_32
pass 120 "$exe" $run || { echo "FAIL test_tty_win"; exit 1; }
