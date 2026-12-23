#!/usr/bin/env bash
# probe.sh tree: builds probe.c against tree's sources and runs it under the shim
here=$(cd "$(dirname "$0")" && pwd); t=$1; out=$(mktemp -d)
( cd "$t" && gcc -std=c17 -w -D_GNU_SOURCE -Iinclude -o "$out/probe" "$here/probe.c" src/shada/*.c src/file/*.c src/git/os.c src/loop/*.c src/str/*.c src/text/*.c ) || exit 2
gcc -shared -fPIC -o "$out/shim.so" "$here/shim.c" -ldl; d=$(mktemp -d); LD_PRELOAD=$out/shim.so "$out/probe" "$d"; rc=$?; rm -rf "$d" "$out"; echo "exit $rc"
