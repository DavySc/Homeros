#!/usr/bin/env bash
# The Windows half of the pickers' path rules: builds tests/test_tools_win.c
# with zig cc against the modules wincc compiles (not main.c or the window,
# whose drawing is src/paint and src/font)
# and runs it under Wine, as src/shada/check.sh does, with libghostty-vt
# built for Windows (build.mk).
set -eu
cd "$(dirname "$0")/../.."
. tools/winpass.sh
for t in zig wine; do
	command -v $t >/dev/null || { echo "src/tools/check.sh: $t is not on PATH"; exit 2; }
done
. src/tools/ghostty-win.sh
. src/sql/openssl-win.sh   # keys runs SQL (sql_key): package 22's
SYN=build/syntax
srcs=$(make -s -n wincc | head -1 | tr ' ' '\n' | grep '\.c$' | grep -v -e '^src/main\.c$' -e '^src/win/' -e '^src/paint/' -e '^src/font/')
mkdir -p build/win/tools
[ -n "${XDG_RUNTIME_DIR:-}" ] || { export XDG_RUNTIME_DIR=$PWD/build/win/run; mkdir -p -m 700 "$XDG_RUNTIME_DIR"; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix-tools
# tree-sitter and the grammars outside our warnings, as src/syntax/build.mk
objs=
for g in $(sed -n '/^SYN_GRAMMARS/,/[^\\]$/p' src/syntax/build.mk | tr -d '\\' | cut -d= -f2); do
	o=build/win/tools/$(echo $g | tr / _).o
	[ -f $o ] || zig cc -target x86_64-windows-gnu -O2 -c -I$(dirname $SYN/src/$g) $SYN/src/$g.c -o $o
	objs="$objs $o"
done
inc="-I$SYN/src/tree-sitter/lib/include -I$SYN/src/tree-sitter/lib/src"
make -s $SYN/queries.c build/win/stb.o build/ghostty/windows.lib   # stb: src/image/build.mk; thread 0's, agreed
zig=$(make -s --eval 'zigwin: ; @echo $(ZIG_WIN)' zigwin)   # Zig's parsers (src/syntax/build.mk)
make -s $zig
zig cc -target x86_64-windows-gnu -O2 -c $SYN/queries.c -o build/win/tools/queries.o
[ -f build/win/tools/ts.o ] || zig cc -target x86_64-windows-gnu -O2 -c $inc $SYN/src/tree-sitter/lib/src/lib.c -o build/win/tools/ts.o
mkdir -p build/win/gitbin
zig cc -target x86_64-windows-gnu -o build/win/gitbin/git.exe tests/git_win.c   # the picker's git (test_tools_win)
export GITBIN="Z:$(echo "$PWD/build/win/gitbin" | tr / '\\')"
exe=build/win/test_tools_win.exe
zig cc -target x86_64-windows-gnu -std=c17 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -Iinclude -I/usr/include/stb -I/usr/include/nanosvg $inc -O1 -g \
  -fsanitize=undefined -fsanitize-trap=undefined -o "$exe" tests/test_tools_win.c $srcs build/win/tools/queries.o build/win/tools/ts.o $objs build/win/stb.o $GHOSTTY_WIN $SQL_WIN $zig
pass 600 "$exe" wine || { echo "FAIL test_tools_win"; exit 1; }
