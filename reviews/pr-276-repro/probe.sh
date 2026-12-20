#!/usr/bin/env bash
# builds and runs a probe (repeat.c, held.c) as src/tty/check.sh builds its test
set -eu
cd "$(dirname "$0")/../.."
. tools/winpass.sh
run=wine; [ "${OS:-}" = Windows_NT ] && run=
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix-tty
mkdir -p build/win
exe=build/win/$(basename "$1" .c).exe
zig cc -target x86_64-windows-gnu -std=c17 -Wall -Wextra -Werror -Iinclude -Itests -O1 -g \
  -fsanitize=undefined -fsanitize-trap=undefined -o "$exe" "$1" $([ "$1" = reviews/pr-276-repro/dump.c ] || echo src/tty/tty.c src/grid/grid.c) src/uni/uni.c src/str/str.c ref/theme.c src/loop/*.c -lshell32 -lws2_32
pass 120 "$exe" $run
