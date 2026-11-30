#!/usr/bin/env bash
# PR 183 review: builds e2e.exe (the editor below the window with the real
# engine) and takes it through a session on check/subjects/tour.c under Wine.
# Run from the repository's root with tools-env/bin on PATH.
set -eu
b=$PWD/build/e2e; rm -rf "$b"; mkdir -p "$b/Proj" "$b/Proj/Other"
. tools/winpass.sh
winlink "$b/e2e.exe" reviews/pr-183-repro/e2e.c
cp src/debug/check/subjects/tour.c "$b/Proj/Tour.c"
sed 's/twice/thrice/g' src/debug/check/subjects/tour.c > "$b/Proj/Other/Tour.c"
cd "$b/Proj"
echo 'int _fltused;' > flt.c && clang --target=x86_64-pc-windows-msvc -ffreestanding -c flt.c -o flt.obj
clang --target=x86_64-pc-windows-msvc -g -gcodeview -O0 -funwind-tables -ffreestanding -mno-stack-arg-probe -c "$b/Proj/Tour.c" -o tour.obj
lld-link -nologo -debug -nodefaultlib -entry:main -subsystem:console -dynamicbase:no tour.obj flt.obj -out:tour.exe -pdb:tour.pdb
export WINEDEBUG=-all WINEPREFIX=${WINEPREFIX:-$HOME/.cache/homeros/wine-debug}
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/tmp}
timeout 120 wine ../e2e.exe "$@" 2>/dev/null | tr -d "\r"
