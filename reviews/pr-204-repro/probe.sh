#!/usr/bin/env bash
# PR 204's review: builds probe.c (the editor below the window, real engine thread) and Kinds.c, runs under Wine.
# Run from the repository's root: bash <this> <dir of probe.c and Kinds.c> [breakpoint line]
set -u
R=$(cd "$1" && pwd); b=$PWD/build/debug-check/probe; rm -rf "$b"; mkdir -p "$b"
. tools/winpass.sh
winlink "$b/probe.exe" "$R/probe.c" || exit 2
cp "$R/Kinds.c" "$b/Kinds.c"
echo 'int _fltused;' > "$b/flt.c" && clang --target=x86_64-pc-windows-msvc -ffreestanding -c "$b/flt.c" -o "$b/flt.obj" &&
clang --target=x86_64-pc-windows-msvc -g -gcodeview -O0 -funwind-tables -ffreestanding -mno-stack-arg-probe -c "$b/Kinds.c" -o "$b/kinds.obj" &&
lld-link -nologo -debug -nodefaultlib -entry:main -subsystem:console -dynamicbase:no -stack:1048576,1048576 "$b/kinds.obj" "$b/flt.obj" -out:"$b/kinds.exe" -pdb:"$b/kinds.pdb" || exit 2
cd "$b" && timeout 300 ${WINE:-wine} ./probe.exe "${2:-17}" 2>&1 | tr -d '\r'
